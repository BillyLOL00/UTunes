// UTunes - application shell: boot sequence, auth flow, data loading,
// input routing, screen modes and the main loop.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "audio.h"
#include "auth.h"
#include "gfx.h"
#include "input.h"
#include "keyboard.h"
#include "sc_api.h"
#include "sc_types.h"
#include "ui.h"

class App
{
public:
   bool init();
   int run();
   void shutdown();

private:
   enum class Screen
   {
      Booting,
      Offline,
      Login,
      Main
   };

   enum class KbPurpose
   {
      None,
      Token,
      Search
   };

   // boot / networking
   bool checkConnection();
   bool ensureClientId();
   bool authenticate();
   void loadLibrary();
   void runSearch(const std::string &query);

   // data views
   std::vector<Track> &visibleTracks();
   bool inPlaylistView() const;
   int visibleCount() const;
   void openPlaylist(int index);
   void activateSelection();
   void clampSelection();
   void scrollToSelection();

   // playback
   void playFromQueue(const std::vector<Track> &list, int index);
   void playIndex(int index);
   void playNext();
   void playPrevious();
   void handleTrackEnded();

   // input
   void handleInput();
   void pressA();
   void handleTouch(int x, int y);
   bool processKeyboard();
   void switchScreenMode(bool gamePad);

   // rendering
   void render();
   void drawLoginScreen(Canvas &c);
   void drawMessageScreen(Canvas &c, const std::string &title,
                          const std::vector<std::string> &lines, uint32_t accent);
   void fillUiState(UiState &state);
   Canvas &activeCanvas();
   Canvas &idleCanvas();
   int visibleRows();

   static void drawKeyboardDRCThunk();
   static App *instance_;

   void pumpBusy(const std::string &text);
   void setBanner(const std::string &text, uint32_t color);
   void setBusy(const std::string &text) { busy_ = text; }

   Gfx gfx_;
   Input input_;
   Audio audio_;
   Keyboard keyboard_;
   ScApi api_;
   StoredAuth auth_;
   UserProfile profile_;

   std::vector<Track> likes_;
   std::vector<Track> searchResults_;
   std::vector<Track> playlistTracks_;
   std::vector<Playlist> playlists_;

   std::vector<Track> queue_;
   int queueIndex_ = -1;

   Screen screen_ = Screen::Booting;
   KbPurpose kbPurpose_ = KbPurpose::None;

   int tab_ = kTabLikes;
   int selected_[kTabCount] = {0, 0, 0, 0};
   int scroll_[kTabCount]   = {0, 0, 0, 0};

   bool playlistOpen_ = false;
   std::string playlistTitle_;
   std::string searchQuery_;
   std::string loginStatus_;

   bool gamePadMode_ = true;
   bool running_     = true;

   std::string banner_;
   uint32_t bannerColor_ = 0;
   int bannerFrames_     = 0;
   std::string busy_;

   int repeatUp_ = 0;
   int repeatDown_ = 0;
   std::string lastAudioError_;

   bool swkbdHooksSet_ = false;
   bool keyboardVisible_ = false;
};
