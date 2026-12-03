// UTunes - streaming audio engine.
//
//   libcurl (background thread) -> byte ring buffer (background thread, mpg123)
//   -> SDL_AudioStream (rate/channel conversion) -> SDL2_mixer music hook
//
// Device routing uses the AX device volume so that only the screen that owns the
// UI produces sound (GamePad speakers or TV).
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <mpg123.h>
#include <SDL.h>

#include "sc_types.h"

enum class AudioOutput
{
   GamePad,
   TV
};

class Audio
{
public:
   bool init(AudioOutput output);
   void shutdown();

   // Starts streaming `streamUrl` for `track`. Returns false if the engine is
   // not ready; network errors surface through lastError()/statusText().
   bool play(const Track &track, const std::string &streamUrl);
   void stop();
   void togglePause();
   void setPaused(bool paused);
   // Restarts the stream and discards decoded audio until `ms` (progressive MP3
   // streams are not byte-seekable, so seeking is done by re-decoding).
   void seek(int64_t ms);

   void setVolume(int percent);
   int volume() const { return volume_.load(); }
   void nudgeVolume(int delta);

   void setOutput(AudioOutput output);
   AudioOutput output() const { return output_; }

   // Drains the ring buffer, detects end of track and re-applies device routing.
   // Call once per frame from the main loop.
   void update();

   bool isActive() const { return active_.load(); }
   bool isPaused() const { return paused_.load(); }
   bool isBuffering() const { return buffering_.load(); }
   bool hasEnded() const { return ended_.load(); }
   void clearEnded() { ended_ = false; }

   int64_t positionMs() const;
   int64_t durationMs() const { return durationMs_; }
   const Track &currentTrack() const { return track_; }

   std::string statusText() const;
   std::string lastError() const;

   static std::string formatsAvailable();

private:
   struct Impl;
   Impl *impl_ = nullptr;

   static void musicHook(void *udata, Uint8 *stream, int len);
   static size_t streamSink(void *user, const char *data, size_t len);

   void fetchLoop();
   void decodeLoop();
   void enqueue(const uint8_t *pcm, size_t bytes);
   bool setupStream();
   void applyRouting();
   void setError(const std::string &msg);

   std::atomic<int> volume_{80};
   std::atomic<bool> active_{false};
   std::atomic<bool> paused_{false};
   std::atomic<bool> buffering_{false};
   std::atomic<bool> ended_{false};
   std::atomic<int64_t> playedFrames_{0};
   std::atomic<int64_t> skipFrames_{0};
   int64_t startOffsetMs_ = 0;
   int64_t durationMs_    = 0;
   Track track_{};
   AudioOutput output_ = AudioOutput::GamePad;
   mutable std::mutex textMutex_;
   std::string error_;
};
