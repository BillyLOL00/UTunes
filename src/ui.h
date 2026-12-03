// UTunes - immediate mode UI drawn onto a CPU canvas. The same model is
// rendered to the TV (1280x720) or the GamePad (854x480) with scaled metrics.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gfx.h"

enum UiTab
{
   kTabLikes = 0,
   kTabPlaylists = 1,
   kTabSearch = 2,
   kTabProfile = 3,
   kTabCount = 4
};

struct UiState
{
   std::string userName;
   std::string userMeta;
   std::string screenLabel; // "GAMEPAD" or "TV"

   int tab = kTabLikes;

   // List contents
   std::vector<std::string> titles;
   std::vector<std::string> subtitles;
   std::vector<std::string> metas;
   std::string emptyText;
   int selected = 0;
   int scroll   = 0;

   // Search
   std::string query;
   bool searchActive = false;

   // Player
   bool hasTrack = false;
   std::string nowTitle;
   std::string nowArtist;
   std::string status;
   int64_t positionMs = 0;
   int64_t durationMs = 0;
   int volume         = 80;
   bool paused        = false;

   // Profile pane (key/value rows reuse titles/metas)
   bool showProfile = false;

   // Banners
   std::string banner;
   uint32_t bannerColor = 0;
   std::string busyText;
};

struct UiLayout
{
   int w = 0, h = 0;
   int scale = 2;
   int pad   = 16;

   int topH = 44, tabH = 36, playerH = 92, rowH = 48;
   int listY = 0, listH = 0, playerY = 0;

   int searchY = 0, searchH = 0;

   int volBarX = 0, volBarY = 0, volBarW = 0, volBarH = 0;
   int volTextRight = 0, modeTextRight = 0;

   int artX = 0, artY = 0, artS = 0;
   int textX = 0, titleY = 0, subY = 0;
   int btnPrevX = 0, btnPlayX = 0, btnNextX = 0, btnY = 0, btnR = 0;
   int progX = 0, progY = 0, progW = 0, progH = 0;
};

namespace ui
{

UiLayout layout(const Canvas &c, const UiState &state);

void draw(Canvas &c, const UiState &state);

// Centre-screen placeholder used for the screen that is not displaying the UI.
void drawPlaceholder(Canvas &c, const std::string &message);

// --- touch helpers (canvas coordinates) -------------------------------------
int tabAt(const Canvas &c, const UiState &state, int x, int y);   // -1 when missed
int rowAt(const Canvas &c, const UiState &state, int x, int y);  // absolute item index
bool searchBoxAt(const Canvas &c, const UiState &state, int x, int y);
bool playPauseAt(const Canvas &c, const UiState &state, int x, int y);
bool prevAt(const Canvas &c, const UiState &state, int x, int y);
bool nextAt(const Canvas &c, const UiState &state, int x, int y);
int volumeAt(const Canvas &c, const UiState &state, int x, int y);    // 0..100 or -1
int64_t progressAt(const Canvas &c, const UiState &state, int x, int y); // ms or -1

} // namespace ui
