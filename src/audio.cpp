#include "audio.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>

#include <sndcore2/core.h>
#include <sndcore2/device.h>

#include <SDL_mixer.h>

#include "config.h"
#include "net.h"
#include "util.h"

namespace
{

constexpr size_t kRingBytes       = 2 * 1024 * 1024;
constexpr size_t kStreamHighWater = 160 * 1024;
constexpr uint16_t kFullVolume    = 0x8000; // AX device volume full scale

// Single producer / single consumer byte ring with blocking read/write.
struct Ring
{
   std::vector<uint8_t> data;
   size_t head = 0;
   size_t size = 0;
   std::mutex mutex;
   std::condition_variable canRead;
   std::condition_variable canWrite;
   bool closed = false;
   std::atomic<bool> *abortFlag = nullptr;

   void init(size_t capacity)
   {
      std::lock_guard<std::mutex> lock(mutex);
      data.assign(capacity, 0);
      head   = 0;
      size   = 0;
      closed = false;
   }

   size_t write(const uint8_t *src, size_t len)
   {
      size_t written = 0;
      std::unique_lock<std::mutex> lock(mutex);
      const size_t cap = data.size();

      while (written < len)
      {
         if (abortFlag && abortFlag->load())
            break;

         const size_t space = cap - size;
         if (space == 0)
         {
            canWrite.wait_for(lock, std::chrono::milliseconds(200));
            continue;
         }

         const size_t n     = std::min(space, len - written);
         const size_t tail  = (head + size) % cap;
         const size_t first = std::min(n, cap - tail);

         memcpy(data.data() + tail, src + written, first);
         if (n > first)
            memcpy(data.data(), src + written + first, n - first);

         size += n;
         written += n;
         canRead.notify_one();
      }
      return written;
   }

   size_t read(uint8_t *dst, size_t len)
   {
      std::unique_lock<std::mutex> lock(mutex);
      const size_t cap = data.size();

      while (size == 0)
      {
         if (closed || (abortFlag && abortFlag->load()))
            return 0;
         canRead.wait_for(lock, std::chrono::milliseconds(100));
      }

      const size_t n     = std::min(size, len);
      const size_t first = std::min(n, cap - head);

      memcpy(dst, data.data() + head, first);
      if (n > first)
         memcpy(dst + first, data.data(), n - first);

      head = (head + n) % cap;
      size -= n;
      canWrite.notify_one();
      return n;
   }

   void close()
   {
      std::lock_guard<std::mutex> lock(mutex);
      closed = true;
      canRead.notify_all();
      canWrite.notify_all();
   }
};

} // namespace

struct Audio::Impl
{
   mpg123_handle *mh    = nullptr;
   SDL_AudioStream *stream = nullptr;
   std::mutex streamMutex;

   Ring ring;
   std::thread fetchThread;
   std::thread decodeThread;

   std::atomic<bool> abort{false};
   std::atomic<bool> inputClosed{false};
   std::atomic<bool> decodeDone{false};
   std::atomic<int> srcRate{44100};
   std::atomic<int> srcChannels{2};
   int outRate = 44100;

   std::string url;
   bool audioOpen = false;
   int routingCountdown = 0;
};

// ---------------------------------------------------------------------------
// SDL2_mixer music hook - our decoded PCM replaces the internal music channel
// ---------------------------------------------------------------------------

void Audio::musicHook(void *udata, Uint8 *stream, int len)
{
   auto *self = static_cast<Audio *>(udata);
   memset(stream, 0, static_cast<size_t>(len));

   if (!self || !self->impl_)
      return;
   if (self->paused_.load() || !self->active_.load())
      return;

   int got = 0;
   {
      std::lock_guard<std::mutex> lock(self->impl_->streamMutex);
      if (self->impl_->stream)
         got = SDL_AudioStreamGet(self->impl_->stream, stream, len);
   }

   if (got <= 0)
      return;

   const int vol = self->volume_.load();
   if (vol < 100)
   {
      auto *samples = reinterpret_cast<int16_t *>(stream);
      const int count = got / static_cast<int>(sizeof(int16_t));
      for (int i = 0; i < count; ++i)
         samples[i] = static_cast<int16_t>((samples[i] * vol) / 100);
   }

   self->playedFrames_ += got / (2 * static_cast<int>(sizeof(int16_t)));
}

size_t Audio::streamSink(void *user, const char *data, size_t len)
{
   auto *self = static_cast<Audio *>(user);
   if (!self || !self->impl_)
      return 0;
   return self->impl_->ring.write(reinterpret_cast<const uint8_t *>(data), len);
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool Audio::init(AudioOutput output)
{
   impl_ = new Impl();

   if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
   {
      util::log("audio: SDL_InitSubSystem(audio) failed: %s", SDL_GetError());
      return false;
   }

   if (mpg123_init() != MPG123_OK)
   {
      util::log("audio: mpg123_init failed");
      return false;
   }

   int err = 0;
   impl_->mh = mpg123_new(nullptr, &err);
   if (!impl_->mh)
   {
      util::log("audio: mpg123_new failed (%s)", mpg123_plain_strerror(err));
      return false;
   }

   if (Mix_OpenAudio(cfg::kAudioRate, AUDIO_S16SYS, cfg::kAudioChannels, 1024) < 0)
   {
      util::log("audio: Mix_OpenAudio failed: %s", Mix_GetError());
      return false;
   }

   int freq = 0, channels = 0;
   Uint16 format = 0;
   if (Mix_QuerySpec(&freq, &format, &channels) != 0 && freq > 0)
      impl_->outRate = freq;
   else
      impl_->outRate = cfg::kAudioRate;

   impl_->ring.init(kRingBytes);
   impl_->ring.abortFlag = &impl_->abort;

   impl_->audioOpen = true;
   Mix_HookMusic(&Audio::musicHook, this);
   Mix_VolumeMusic(MIX_MAX_VOLUME);

   output_ = output;
   applyRouting();

   util::log("audio: ready (%d Hz, %d channels, %s)", impl_->outRate, channels,
             formatsAvailable().c_str());
   return true;
}

void Audio::shutdown()
{
   if (!impl_)
      return;

   stop();

   if (impl_->audioOpen)
   {
      Mix_HookMusic(nullptr, nullptr);
      Mix_CloseAudio();
      impl_->audioOpen = false;
   }

   if (impl_->mh)
   {
      mpg123_close(impl_->mh);
      mpg123_delete(impl_->mh);
      impl_->mh = nullptr;
   }
   mpg123_exit();

   SDL_QuitSubSystem(SDL_INIT_AUDIO);

   delete impl_;
   impl_ = nullptr;
}

// ---------------------------------------------------------------------------
// Playback control
// ---------------------------------------------------------------------------

bool Audio::play(const Track &track, const std::string &streamUrl)
{
   if (!impl_ || !impl_->audioOpen || streamUrl.empty())
      return false;

   stop();

   impl_->abort  = false;
   impl_->url    = streamUrl;
   impl_->decodeDone  = false;
   impl_->inputClosed = false;
   impl_->ring.init(kRingBytes);
   impl_->ring.abortFlag = &impl_->abort;

   track_          = track;
   durationMs_     = track.durationMs;
   startOffsetMs_  = 0;
   skipFrames_     = 0;
   playedFrames_   = 0;
   ended_          = false;
   paused_         = false;
   active_         = true;
   buffering_      = true;
   {
      std::lock_guard<std::mutex> lock(textMutex_);
      error_.clear();
   }

   // fresh decoder
   if (!impl_->mh)
      impl_->mh = mpg123_new(nullptr, nullptr);
   mpg123_close(impl_->mh);
   if (mpg123_open_feed(impl_->mh) != MPG123_OK)
   {
      setError("mpg123_open_feed failed");
      active_ = false;
      return false;
   }

   static const long kRates[] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000};
   mpg123_format_none(impl_->mh);
   for (long rate : kRates)
      mpg123_format(impl_->mh, rate, MPG123_MONO | MPG123_STEREO, MPG123_ENC_SIGNED_16);

   {
      std::lock_guard<std::mutex> lock(impl_->streamMutex);
      if (impl_->stream)
      {
         SDL_FreeAudioStream(impl_->stream);
         impl_->stream = nullptr;
      }
      impl_->stream = SDL_NewAudioStream(AUDIO_S16SYS, 2, 44100, AUDIO_S16SYS, 2, impl_->outRate);
   }

   util::log("audio: playing '%s' (%s)", track_.title.c_str(), streamUrl.c_str());

   impl_->fetchThread  = std::thread(&Audio::fetchLoop, this);
   impl_->decodeThread = std::thread(&Audio::decodeLoop, this);
   return true;
}

void Audio::stop()
{
   if (!impl_)
      return;

   impl_->abort = true;
   impl_->ring.close();

   if (impl_->decodeThread.joinable())
      impl_->decodeThread.join();
   if (impl_->fetchThread.joinable())
      impl_->fetchThread.join();

   impl_->abort = false;

   {
      std::lock_guard<std::mutex> lock(impl_->streamMutex);
      if (impl_->stream)
      {
         SDL_AudioStreamClear(impl_->stream);
         SDL_FreeAudioStream(impl_->stream);
         impl_->stream = nullptr;
      }
   }

   active_    = false;
   paused_    = false;
   buffering_ = false;
   playedFrames_ = 0;
   skipFrames_   = 0;
}

void Audio::togglePause()
{
   if (!active_.load())
      return;
   paused_ = !paused_;
}

void Audio::setPaused(bool paused)
{
   if (active_.load())
      paused_ = paused;
}

void Audio::seek(int64_t ms)
{
   if (!impl_ || track_.id == 0)
      return;

   if (ms < 0)
      ms = 0;
   if (durationMs_ > 0 && ms > durationMs_)
      ms = durationMs_;

   const Track track   = track_;
   const std::string url = impl_->url;
   const bool wasPaused  = paused_.load();

   if (!play(track, url))
      return;

   startOffsetMs_ = ms;
   playedFrames_  = 0;
   skipFrames_    = ms * impl_->srcRate.load() / 1000;
   paused_        = wasPaused;

   util::log("audio: seek to %lld ms", static_cast<long long>(ms));
}

void Audio::setVolume(int percent)
{
   if (percent < 0)
      percent = 0;
   if (percent > 100)
      percent = 100;
   volume_ = percent;
}

void Audio::nudgeVolume(int delta)
{
   setVolume(volume_.load() + delta);
}

void Audio::setOutput(AudioOutput output)
{
   output_ = output;
   applyRouting();
}

void Audio::applyRouting()
{
   if (!impl_ || !impl_->audioOpen)
      return;

   const bool toTV = (output_ == AudioOutput::TV);
   AXSetDeviceVolume(AX_DEVICE_TYPE_TV, 0, toTV ? kFullVolume : 0);
   AXSetDeviceVolume(AX_DEVICE_TYPE_DRC, 0, toTV ? 0 : kFullVolume);
}

// ---------------------------------------------------------------------------
// Streaming threads
// ---------------------------------------------------------------------------

void Audio::fetchLoop()
{
   net::stream(impl_->url, &Audio::streamSink, this, &impl_->abort);

   impl_->inputClosed = true;
   impl_->ring.close();
}

void Audio::decodeLoop()
{
   Impl *im = impl_;
   std::vector<uint8_t> in(64 * 1024);
   std::vector<uint8_t> out(64 * 1024);

   while (!im->abort.load())
   {
      int avail = 0;
      {
         std::lock_guard<std::mutex> lock(im->streamMutex);
         if (im->stream)
            avail = SDL_AudioStreamAvailable(im->stream);
      }
      if (avail > static_cast<int>(kStreamHighWater))
      {
         std::this_thread::sleep_for(std::chrono::milliseconds(4));
         continue;
      }

      size_t got = im->ring.read(in.data(), in.size());
      if (got == 0)
         break;

      if (mpg123_feed(im->mh, in.data(), got) != MPG123_OK)
      {
         setError(mpg123_strerror(im->mh));
         break;
      }

      bool fatal = false;
      while (!im->abort.load())
      {
         size_t done = 0;
         int rc = mpg123_read(im->mh, out.data(), out.size(), &done);

         if (rc == MPG123_NEW_FORMAT)
         {
            if (!setupStream())
            {
               setError("cannot configure output stream");
               fatal = true;
            }
            continue;
         }

         if (done > 0)
            enqueue(out.data(), done);

         if (rc == MPG123_DONE)
         {
            im->decodeDone = true;
            break;
         }
         if (rc == MPG123_NEED_MORE)
            break;
         if (rc == MPG123_OK)
         {
            if (done == 0)
               break;
            continue;
         }
         if (rc < 0)
         {
            setError(mpg123_strerror(im->mh));
            fatal = true;
            break;
         }
      }

      if (fatal)
         break;
      if (im->decodeDone.load())
         break;
   }

   im->decodeDone = true;
}

void Audio::enqueue(const uint8_t *pcm, size_t bytes)
{
   Impl *im = impl_;
   const int channels = im->srcChannels.load();
   const size_t frameBytes = sizeof(int16_t) * static_cast<size_t>(channels);
   if (frameBytes == 0)
      return;

   size_t frames = bytes / frameBytes;
   if (frames == 0)
      return;

   int64_t skip = skipFrames_.load();
   if (skip > 0)
   {
      const size_t drop = static_cast<size_t>(std::min<int64_t>(skip, frames));
      skipFrames_ -= static_cast<int64_t>(drop);
      pcm += drop * frameBytes;
      bytes -= drop * frameBytes;
      if (bytes == 0)
         return;
   }

   std::lock_guard<std::mutex> lock(im->streamMutex);
   if (im->stream)
      SDL_AudioStreamPut(im->stream, pcm, static_cast<int>(bytes));
}

bool Audio::setupStream()
{
   long rate   = 44100;
   int channels = 2;
   int encoding = 0;

   if (mpg123_getformat(impl_->mh, &rate, &channels, &encoding) != MPG123_OK)
      return false;

   if (rate <= 0 || channels <= 0)
      return false;

   impl_->srcRate     = static_cast<int>(rate);
   impl_->srcChannels = channels;

   SDL_AudioStream *fresh = SDL_NewAudioStream(AUDIO_S16SYS, channels, static_cast<int>(rate),
                                               AUDIO_S16SYS, 2, impl_->outRate);
   if (!fresh)
   {
      util::log("audio: SDL_NewAudioStream failed: %s", SDL_GetError());
      return false;
   }

   std::lock_guard<std::mutex> lock(impl_->streamMutex);
   SDL_AudioStream *old = impl_->stream;
   impl_->stream        = fresh;
   if (old)
      SDL_FreeAudioStream(old);

   util::log("audio: decoder format %ld Hz %d ch", rate, channels);
   return true;
}

void Audio::update()
{
   if (!impl_ || !impl_->audioOpen)
      return;

   if (impl_->routingCountdown-- <= 0)
   {
      applyRouting();
      impl_->routingCountdown = 60;
   }

   if (!active_.load())
      return;

   int avail = 0;
   {
      std::lock_guard<std::mutex> lock(impl_->streamMutex);
      if (impl_->stream)
         avail = SDL_AudioStreamAvailable(impl_->stream);
   }

   buffering_ = !impl_->decodeDone.load() && avail < 32 * 1024;

   if (impl_->decodeDone.load() && avail <= 0 && !ended_.load())
   {
      ended_ = true;
      active_ = false;
      util::log("audio: track finished");
   }
}

// ---------------------------------------------------------------------------
// Introspection
// ---------------------------------------------------------------------------

int64_t Audio::positionMs() const
{
   const int rate = impl_ ? impl_->outRate : cfg::kAudioRate;
   if (rate <= 0)
      return startOffsetMs_;
   return startOffsetMs_ + (playedFrames_.load() * 1000) / rate;
}

std::string Audio::statusText() const
{
   if (!active_.load())
      return ended_.load() ? "Finished" : "Stopped";
   if (paused_.load())
      return "Paused";
   if (buffering_.load())
      return "Buffering";
   return "Playing";
}

std::string Audio::lastError() const
{
   std::lock_guard<std::mutex> lock(textMutex_);
   return error_;
}

void Audio::setError(const std::string &msg)
{
   {
      std::lock_guard<std::mutex> lock(textMutex_);
      error_ = msg;
   }
   util::log("audio: error: %s", msg.c_str());
}

std::string Audio::formatsAvailable()
{
    std::string out;
    const char **decoders = mpg123_supported_decoders();
    if (decoders) {
        for (int i = 0; decoders[i] != nullptr; ++i) {
            if (!out.empty()) out += ", ";
            out += decoders[i];
        }
    }
    return out;
}
