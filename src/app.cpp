#include "app.h"

#include <cstring>

#include <nn/ac/ac_cpp.h>
#include <whb/proc.h>

#include "config.h"
#include "util.h"

App *App::instance_ = nullptr;

namespace
{

std::string trackSubtitle(const Track &t)
{
   return t.artist;
}

std::string trackMeta(const Track &t)
{
   return util::formatTime(t.durationMs);
}

} // namespace

// ---------------------------------------------------------------------------
// Boot
// ---------------------------------------------------------------------------

bool App::checkConnection()
{
   nn::Result init = nn::ac::Initialize();
   if (init.IsFailure())
   {
      util::log("ac: Initialize failed (%d)", static_cast<int>(init.GetDescription()));
      return false;
   }

   nn::ac::Status status = nn::ac::STATUS_FAILED;
   nn::Result result     = nn::ac::GetConnectStatus(&status);
   nn::ac::Finalize();

   const bool online = result.IsSuccess() && status == nn::ac::STATUS_OK;
   util::log("ac: connection %s", online ? "available" : "unavailable");
   return online;
}

bool App::ensureClientId()
{
   if (!auth_.clientId.empty())
   {
      api_.setCredentials(auth_.clientId, auth_.oauthToken);
      util::log("auth: reusing stored client_id");
      return true;
   }

   pumpBusy("Fetching SoundCloud client_id...");
   std::string discovered;
   if (!auth::discoverClientId(discovered) || discovered.empty())
      return false;

   auth_.clientId = discovered;
   api_.setCredentials(auth_.clientId, auth_.oauthToken);
   auth::save(auth_);
   return true;
}

bool App::authenticate()
{
   if (auth_.oauthToken.empty() || auth_.clientId.empty())
      return false;

   pumpBusy("Verifying your SoundCloud token...");

   std::string err;
   UserProfile profile;
   if (!auth::verifyToken(auth_.clientId, auth_.oauthToken, profile, err))
   {
      loginStatus_ = "Token check failed: " + err;
      util::log("auth: token rejected (%s)", err.c_str());
      return false;
   }

   profile_      = profile;
   auth_.username = profile.username;
   auth_.userId   = profile.id;
   auth::save(auth_);
   return true;
}

void App::loadLibrary()
{
   std::string err;

   pumpBusy("Loading your liked tracks...");
   likes_.clear();
   if (!api_.fetchLikes(likes_, err))
      setBanner(err, cfg::kBad);
   else
      util::log("library: %u liked tracks", static_cast<unsigned>(likes_.size()));

   pumpBusy("Loading your playlists...");
   playlists_.clear();
   if (!api_.fetchPlaylists(playlists_, err))
      setBanner(err, cfg::kBad);
   else
      util::log("library: %u playlists", static_cast<unsigned>(playlists_.size()));

   busy_.clear();
}

void App::runSearch(const std::string &query)
{
   searchQuery_ = query;
   searchResults_.clear();

   if (query.empty())
      return;

   pumpBusy("Searching SoundCloud...");
   std::string err;
   if (!api_.searchTracks(query, searchResults_, err))
      setBanner(err, cfg::kBad);
   else
      util::log("search: %u results for '%s'", static_cast<unsigned>(searchResults_.size()),
                query.c_str());
   busy_.clear();
}

bool App::init()
{
   instance_ = this;

   util::logInit();
   util::log("UTunes %s booting", cfg::kVersion);

   net::init();

   if (!gfx_.init())
   {
      util::log("fatal: renderer initialisation failed");
      return false;
   }

   input_.init();
   gfx_.setKeyboardHooks(&keyboardVisible_, nullptr, &App::drawKeyboardDRCThunk);

   if (!audio_.init(AudioOutput::GamePad))
      setBanner("Audio engine failed to start", cfg::kBad);
   audio_.setVolume(80);

   auth::load(auth_);

   if (!checkConnection())
   {
      screen_ = Screen::Offline;
      return true;
   }

   if (!ensureClientId())
   {
      loginStatus_ = "Could not obtain a SoundCloud client_id. Check your connection.";
      screen_      = Screen::Login;
      return true;
   }

   if (authenticate())
   {
      loadLibrary();
      screen_ = Screen::Main;
   }
   else
   {
      if (loginStatus_.empty())
         loginStatus_ = "Enter your SoundCloud oauth_token to sign in.";
      screen_ = Screen::Login;
   }

   return true;
}

// ---------------------------------------------------------------------------
// Views
// ---------------------------------------------------------------------------

bool App::inPlaylistView() const
{
   return playlistOpen_ && tab_ == kTabPlaylists;
}

std::vector<Track> &App::visibleTracks()
{
   if (inPlaylistView())
      return playlistTracks_;
   if (tab_ == kTabSearch)
      return searchResults_;
   return likes_;
}

int App::visibleCount() const
{
   if (inPlaylistView())
      return static_cast<int>(playlistTracks_.size());
   if (tab_ == kTabSearch)
      return static_cast<int>(searchResults_.size());
   if (tab_ == kTabPlaylists)
      return static_cast<int>(playlists_.size());
   if (tab_ == kTabProfile)
      return 8;
   return static_cast<int>(likes_.size());
}

int App::visibleRows()
{
   UiState tmp;
   tmp.tab = tab_;
   UiLayout l = ui::layout(activeCanvas(), tmp);
   if (l.rowH <= 0)
      return 1;
   int rows = l.listH / l.rowH;
   return rows > 0 ? rows : 1;
}

void App::clampSelection()
{
   int count = visibleCount();
   if (count <= 0)
   {
      selected_[tab_] = 0;
      scroll_[tab_]   = 0;
      return;
   }
   if (selected_[tab_] < 0)
      selected_[tab_] = 0;
   if (selected_[tab_] >= count)
      selected_[tab_] = count - 1;
   if (scroll_[tab_] < 0)
      scroll_[tab_] = 0;
}

void App::scrollToSelection()
{
   clampSelection();
   const int rows = visibleRows();
   if (selected_[tab_] < scroll_[tab_])
      scroll_[tab_] = selected_[tab_];
   if (selected_[tab_] >= scroll_[tab_] + rows)
      scroll_[tab_] = selected_[tab_] - rows + 1;
   if (scroll_[tab_] < 0)
      scroll_[tab_] = 0;
}

void App::openPlaylist(int index)
{
   if (index < 0 || index >= static_cast<int>(playlists_.size()))
      return;

   pumpBusy("Loading playlist...");
   playlistTracks_.clear();

   std::string err;
   if (!api_.fetchPlaylistTracks(playlists_[index], playlistTracks_, err))
   {
      setBanner(err, cfg::kBad);
      busy_.clear();
      return;
   }

   playlistTitle_ = playlists_[index].title;
   playlistOpen_  = true;
   selected_[kTabPlaylists] = 0;
   scroll_[kTabPlaylists]   = 0;
   busy_.clear();
   setBanner(util::format("%u tracks", static_cast<unsigned>(playlistTracks_.size())), cfg::kTextDim);
}

void App::activateSelection()
{
   const int index = selected_[tab_];

   if (tab_ == kTabProfile)
      return;

   if (tab_ == kTabPlaylists && !playlistOpen_)
   {
      openPlaylist(index);
      return;
   }

   playIndex(index);
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------

void App::playFromQueue(const std::vector<Track> &list, int index)
{
   if (index < 0 || index >= static_cast<int>(list.size()))
      return;

   pumpBusy("Resolving stream...");

   Track track = list[index];
   std::string url;
   std::string err;

   if (!api_.resolveStreamUrl(track, url, err))
   {
      busy_.clear();
      setBanner("Cannot play this track: " + err, cfg::kBad);
      return;
   }

   queue_      = list;
   queueIndex_ = index;

   if (!audio_.play(track, url))
   {
      setBanner("Audio engine could not start the stream", cfg::kBad);
   }
   else
   {
      setBanner(track.title, cfg::kTextDim);
   }

   busy_.clear();
}

void App::playIndex(int index)
{
   playFromQueue(visibleTracks(), index);
}

void App::playNext()
{
   if (queue_.empty())
      return;
   if (queueIndex_ + 1 < static_cast<int>(queue_.size()))
      playFromQueue(queue_, queueIndex_ + 1);
   else
      setBanner("End of queue", cfg::kTextDim);
}

void App::playPrevious()
{
   if (queue_.empty())
      return;
   if (queueIndex_ > 0)
      playFromQueue(queue_, queueIndex_ - 1);
   else
      setBanner("Start of queue", cfg::kTextDim);
}

void App::handleTrackEnded()
{
   audio_.clearEnded();
   if (queueIndex_ + 1 < static_cast<int>(queue_.size()))
      playFromQueue(queue_, queueIndex_ + 1);
   else
      setBanner("Queue finished", cfg::kTextDim);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void App::switchScreenMode(bool gamePad)
{
   gamePadMode_ = gamePad;
   audio_.setOutput(gamePad ? AudioOutput::GamePad : AudioOutput::TV);
   setBanner(gamePad ? "UI and audio on the GamePad" : "UI and audio on the TV", cfg::kAccent);
}

void App::handleInput()
{
   const InputFrame &f = input_.frame();

   if (keyboard_.isOpen())
      return;

   if (f.down(Btn::Y))
      switchScreenMode(!gamePadMode_);

   if (screen_ == Screen::Offline)
   {
      if (f.down(Btn::A))
         pressA();
      if (f.down(Btn::Plus))
         running_ = false;
      return;
   }

   if (screen_ == Screen::Login)
   {
      if (f.down(Btn::A))
         pressA();
      if (f.down(Btn::B) || f.down(Btn::Plus))
         running_ = false;
      return;
   }

   if (screen_ != Screen::Main)
      return;

   if (f.down(Btn::Plus))
   {
      running_ = false;
      return;
   }

   if (f.down(Btn::Minus))
   {
      tab_ = kTabSearch;
      playlistOpen_ = false;
      if (keyboard_.init())
      {
         kbPurpose_ = KbPurpose::Search;
         keyboard_.open("Search SoundCloud", searchQuery_, 80);
      }
      return;
   }

   if (f.down(Btn::Left))
   {
      playlistOpen_ = false;
      tab_ = (tab_ + kTabCount - 1) % kTabCount;
      clampSelection();
   }
   if (f.down(Btn::Right))
   {
      playlistOpen_ = false;
      tab_ = (tab_ + 1) % kTabCount;
      clampSelection();
   }

   bool moveUp   = f.down(Btn::Up);
   bool moveDown = f.down(Btn::Down);

   // key repeat while held
   if (f.isHeld(Btn::Up))
   {
      if (++repeatUp_ > 22 && repeatUp_ % 4 == 0)
         moveUp = true;
   }
   else
      repeatUp_ = 0;

   if (f.isHeld(Btn::Down))
   {
      if (++repeatDown_ > 22 && repeatDown_ % 4 == 0)
         moveDown = true;
   }
   else
      repeatDown_ = 0;

   if (moveUp)
   {
      selected_[tab_]--;
      scrollToSelection();
   }
   if (moveDown)
   {
      selected_[tab_]++;
      scrollToSelection();
   }

   if (f.down(Btn::A))
      activateSelection();

   if (f.down(Btn::B))
   {
      if (inPlaylistView())
      {
         playlistOpen_ = false;
         setBanner("Back to playlists", cfg::kTextDim);
      }
   }

   if (f.down(Btn::X))
      audio_.togglePause();

   if (f.down(Btn::L))
      playPrevious();
   if (f.down(Btn::R))
      playNext();

   if (f.isHeld(Btn::ZL))
      audio_.nudgeVolume(-1);
   if (f.isHeld(Btn::ZR))
      audio_.nudgeVolume(+1);
}

void App::pressA()
{
   if (screen_ == Screen::Offline)
   {
      pumpBusy("Checking connection...");
      if (checkConnection() && ensureClientId())
      {
         busy_.clear();
         if (authenticate())
         {
            loadLibrary();
            screen_ = Screen::Main;
         }
         else
         {
            screen_ = Screen::Login;
         }
      }
      else
      {
         busy_.clear();
      }
      return;
   }

   if (screen_ == Screen::Login)
   {
      if (!keyboard_.init())
      {
         loginStatus_ = "Software keyboard unavailable.";
         return;
      }
      kbPurpose_ = KbPurpose::Token;
      keyboard_.open("Paste your SoundCloud oauth_token", auth_.oauthToken, 200);
   }
}

void App::handleTouch(int x, int y)
{
   if (screen_ != Screen::Main)
   {
      pressA();
      return;
   }

   UiState state;
   fillUiState(state);
   Canvas &c = activeCanvas();

   int tab = ui::tabAt(c, state, x, y);
   if (tab >= 0)
   {
      tab_          = tab;
      playlistOpen_ = false;
      clampSelection();
      return;
   }

   if (ui::searchBoxAt(c, state, x, y))
   {
      tab_ = kTabSearch;
      if (keyboard_.init())
      {
         kbPurpose_ = KbPurpose::Search;
         keyboard_.open("Search SoundCloud", searchQuery_, 80);
      }
      return;
   }

   if (ui::playPauseAt(c, state, x, y))
   {
      audio_.togglePause();
      return;
   }
   if (ui::prevAt(c, state, x, y))
   {
      playPrevious();
      return;
   }
   if (ui::nextAt(c, state, x, y))
   {
      playNext();
      return;
   }

   int vol = ui::volumeAt(c, state, x, y);
   if (vol >= 0)
   {
      audio_.setVolume(vol);
      return;
   }

   int64_t seekMs = ui::progressAt(c, state, x, y);
   if (seekMs >= 0)
   {
      audio_.seek(seekMs);
      return;
   }

   int row = ui::rowAt(c, state, x, y);
   if (row >= 0)
   {
      selected_[tab_] = row;
      scrollToSelection();
      activateSelection();
   }
}

bool App::processKeyboard()
{
   nn::swkbd::ControllerInfo info;
   info.vpad = input_.vpadStatus();
   for (int i = 0; i < 4; ++i)
      info.kpad[i] = input_.kpadStatus(i);

   keyboard_.update(info);

   const Keyboard::Status status = keyboard_.status();

   if (status == Keyboard::Status::Cancelled)
   {
      keyboard_.clearStatus();
      kbPurpose_ = KbPurpose::None;
      return true;
   }

   if (status != Keyboard::Status::Accepted)
      return keyboard_.isOpen();

   const std::string text = keyboard_.text();
   const KbPurpose purpose = kbPurpose_;

   keyboard_.clearStatus();
   kbPurpose_ = KbPurpose::None;

   if (purpose == KbPurpose::Token)
   {
      auth_.oauthToken = text;
      if (!api_.clientId().empty())
         auth_.clientId = api_.clientId();
      api_.setCredentials(auth_.clientId, auth_.oauthToken);

      if (authenticate())
      {
         loadLibrary();
         screen_ = Screen::Main;
         setBanner("Signed in as " + profile_.username, cfg::kGood);
      }
      else
      {
         screen_ = Screen::Login;
         if (loginStatus_.empty())
            loginStatus_ = "That token was rejected.";
      }
   }
   else if (purpose == KbPurpose::Search)
   {
      tab_          = kTabSearch;
      playlistOpen_ = false;
      runSearch(text);
      selected_[kTabSearch] = 0;
      scroll_[kTabSearch]   = 0;
   }

   return true;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

Canvas &App::activeCanvas()
{
   return gamePadMode_ ? gfx_.drc() : gfx_.tv();
}

Canvas &App::idleCanvas()
{
   return gamePadMode_ ? gfx_.tv() : gfx_.drc();
}

void App::drawKeyboardDRCThunk()
{
   if (instance_)
      instance_->keyboard_.drawDRC();
}

void App::fillUiState(UiState &s)
{
   s = UiState{};
   s.userName    = profile_.username.empty() ? auth_.username : profile_.username;
   s.screenLabel = gamePadMode_ ? "GAMEPAD" : "TV";
   s.tab         = tab_;
   s.query       = searchQuery_;
   s.searchActive = (kbPurpose_ == KbPurpose::Search);
   s.selected    = selected_[tab_];
   s.scroll      = scroll_[tab_];

   s.hasTrack    = audio_.isActive() || audio_.currentTrack().id != 0;
   s.nowTitle    = audio_.currentTrack().title;
   s.nowArtist   = audio_.currentTrack().artist;
   s.status      = audio_.statusText();
   s.positionMs  = audio_.positionMs();
   s.durationMs  = audio_.durationMs();
   s.volume      = audio_.volume();
   s.paused      = audio_.isPaused();
   s.banner      = banner_;
   s.bannerColor = bannerColor_;
   s.busyText    = busy_;

   if (tab_ == kTabProfile)
   {
      s.showProfile = true;
      s.titles = {"User", "Tracks", "Followers", "Likes", "Playlists", "Client ID", "Screen", "Version"};
      s.metas  = {
          profile_.username.empty() ? std::string("-") : profile_.username,
          util::format("%lld", static_cast<long long>(profile_.trackCount)),
          util::format("%lld", static_cast<long long>(profile_.followers)),
          util::format("%lld", static_cast<long long>(profile_.likeCount)),
          util::format("%lld", static_cast<long long>(profile_.playlistCount)),
          util::format("%lld", static_cast<long long>(auth_.clientId.size())) + " chars",
          gamePadMode_ ? std::string("GamePad") : std::string("TV"),
          cfg::kVersion};
      s.emptyText = "Sign in to see your profile";
      return;
   }

   if (tab_ == kTabPlaylists && !playlistOpen_)
   {
      s.emptyText = "No playlists found";
      for (const Playlist &p : playlists_)
      {
         s.titles.push_back(p.title);
         s.subtitles.push_back(util::format("%lld tracks", static_cast<long long>(p.trackCount)));
         s.metas.push_back(util::format("%lld", static_cast<long long>(p.trackCount)));
      }
      return;
   }

   if (inPlaylistView())
   {
      s.emptyText = "This playlist is empty";
      for (const Track &t : playlistTracks_)
      {
         s.titles.push_back(t.title);
         s.subtitles.push_back(trackSubtitle(t));
         s.metas.push_back(trackMeta(t));
      }
      return;
   }

   if (tab_ == kTabSearch)
   {
      s.emptyText = searchQuery_.empty() ? "Tap the search box to find music"
                                         : "No results for \"" + searchQuery_ + "\"";
      for (const Track &t : searchResults_)
      {
         s.titles.push_back(t.title);
         s.subtitles.push_back(trackSubtitle(t));
         s.metas.push_back(trackMeta(t));
      }
      return;
   }

   s.emptyText = likes_.empty() ? "No liked tracks yet" : "";
   for (const Track &t : likes_)
   {
      s.titles.push_back(t.title);
      s.subtitles.push_back(trackSubtitle(t));
      s.metas.push_back(trackMeta(t));
   }
}

void App::drawMessageScreen(Canvas &c, const std::string &title,
                            const std::vector<std::string> &lines, uint32_t accent)
{
   const int scale = c.h >= 600 ? 3 : 2;
   const int small = c.h >= 600 ? 2 : 1;

   c.clear(cfg::kBg);
   c.vgradient(0, c.h / 2 - 90, c.w, 180, cfg::rgba(0x18, 0x0d, 0x08), cfg::kBg);

   c.textCentered(c.h / 2 - 60, util::ellipsize(title, Canvas::fitChars(c.w - 80, scale)), accent,
                  scale, 0, c.w);

   int y = c.h / 2 + 4;
   for (const std::string &line : lines)
   {
      c.textCentered(y, util::ellipsize(line, Canvas::fitChars(c.w - 80, small)), cfg::kTextDim,
                     small, 0, c.w);
      y += 8 * small + 8;
   }
}

void App::drawLoginScreen(Canvas &c)
{
   std::vector<std::string> lines;
   lines.push_back("Sign in with your SoundCloud oauth_token.");
   lines.push_back("Press A (or tap) to open the software keyboard.");
   lines.push_back("Y swaps screens - Plus quits.");
   if (!loginStatus_.empty())
      lines.push_back(loginStatus_);

   drawMessageScreen(c, "Welcome to UTunes", lines, cfg::kAccent);
}

void App::render()
{
   keyboardVisible_ = keyboard_.visible();

   Canvas &active = activeCanvas();
   Canvas &idle   = idleCanvas();

   if (screen_ == Screen::Main)
   {
      UiState state;
      fillUiState(state);
      ui::draw(active, state);
   }
   else if (screen_ == Screen::Login)
   {
      drawLoginScreen(active);
   }
   else if (screen_ == Screen::Offline)
   {
      drawMessageScreen(active, "No internet connection",
                        {"UTunes needs an active Wii U internet connection.",
                         "Connect via System Settings, then press A to retry."},
                        cfg::kBad);
   }
   else
   {
      drawMessageScreen(active, "Starting UTunes", {"Contacting SoundCloud..."}, cfg::kAccent);
   }

   ui::drawPlaceholder(idle, gamePadMode_ ? "Displaying via GamePad" : "Displaying via TV");

   gfx_.present();
}

void App::pumpBusy(const std::string &text)
{
   busy_ = text;

   for (int i = 0; i < 2; ++i)
   {
      Canvas &active = activeCanvas();
      Canvas &idle   = idleCanvas();

      if (screen_ == Screen::Main)
      {
         UiState state;
         fillUiState(state);
         ui::draw(active, state);
      }
      else
      {
         drawMessageScreen(active, "UTunes", {text}, cfg::kAccent);
      }

      ui::drawPlaceholder(idle, gamePadMode_ ? "Displaying via GamePad" : "Displaying via TV");
      gfx_.present();
   }
}

void App::setBanner(const std::string &text, uint32_t color)
{
   banner_       = text;
   bannerColor_  = color;
   bannerFrames_ = 180;
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

int App::run()
{
   util::log("main loop entered");

   while (running_ && WHBProcIsRunning())
   {
      input_.poll();

      bool keyboardOwnsFrame = false;
      if (keyboard_.isOpen() || keyboard_.status() != Keyboard::Status::Idle)
         keyboardOwnsFrame = processKeyboard();

      if (!keyboardOwnsFrame)
         handleInput();

      const InputFrame &f = input_.frame();
      if (f.touch.down && !keyboard_.isOpen())
      {
         Canvas &active = activeCanvas();
         int ax = (f.touch.x * active.w) / cfg::kTvWidth;
         int ay = (f.touch.y * active.h) / cfg::kTvHeight;
         if (ax < 0)
            ax = 0;
         if (ay < 0)
            ay = 0;

         if (f.touchTapped || screen_ != Screen::Main)
            handleTouch(ax, ay);
         else
         {
            UiState state;
            fillUiState(state);
            int vol = ui::volumeAt(active, state, ax, ay);
            if (vol >= 0)
               audio_.setVolume(vol);

            int64_t seekMs = ui::progressAt(active, state, ax, ay);
            if (seekMs >= 0)
               audio_.seek(seekMs);
         }
      }

      audio_.update();
      if (audio_.hasEnded())
         handleTrackEnded();

      const std::string audioError = audio_.lastError();
      if (!audioError.empty() && audioError != lastAudioError_)
      {
         lastAudioError_ = audioError;
         setBanner("Audio: " + audioError, cfg::kBad);
      }

      if (bannerFrames_ > 0)
      {
         if (--bannerFrames_ == 0)
            banner_.clear();
      }

      render();
   }

   util::log("main loop exited");
   return 0;
}

void App::shutdown()
{
   audio_.shutdown();
   keyboard_.shutdown();
   input_.shutdown();
   gfx_.shutdown();
   net::shutdown();
   util::log("shutdown complete");
   util::logShutdown();
}
