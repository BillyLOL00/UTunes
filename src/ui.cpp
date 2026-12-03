#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "config.h"
#include "util.h"

namespace
{

const char *kTabLabels[kTabCount] = {"Liked", "Playlists", "Search", "Profile"};

int clampInt(int v, int lo, int hi)
{
   return v < lo ? lo : (v > hi ? hi : v);
}

int64_t clampMs(int64_t v, int64_t hi)
{
   if (v < 0)
      return 0;
   return v > hi ? hi : v;
}

void drawTransport(Canvas &c, int cx, int cy, int radius, uint32_t bg, uint32_t fg, bool playing)
{
   c.circle(cx, cy, radius, bg);

   if (playing)
   {
      int barW = std::max(2, radius / 4);
      int barH = radius;
      c.fill(cx - barW - radius / 5, cy - barH / 2, barW, barH, fg);
      c.fill(cx + radius / 5, cy - barH / 2, barW, barH, fg);
   }
   else
   {
      const int w = radius;
      const int h = radius;
      const int x0 = cx - radius / 2;
      for (int i = 0; i < w; ++i)
      {
         int half = (h * (w - i)) / w;
         c.fill(x0 + i, cy - half, 1, half * 2 + 1, fg);
      }
   }
}

void drawSkip(Canvas &c, int cx, int cy, int radius, uint32_t fg, bool forward)
{
   const int w  = radius;
   const int h  = radius;
   const int x0 = forward ? (cx - radius / 2) : (cx + radius / 2 - 1);

   for (int i = 0; i < w; ++i)
   {
      int half = (h * (w - i)) / w;
      int x    = forward ? (x0 + i) : (x0 - i);
      c.fill(x, cy - half, 1, half * 2 + 1, fg);
   }

   int barW = std::max(2, radius / 4);
   int barH = radius * 2;
   int bx   = forward ? (cx + radius / 2 + 1) : (cx - radius / 2 - 1 - barW);
   c.fill(bx, cy - barH / 2, barW, barH, fg);
}

void drawArtwork(Canvas &c, int x, int y, int size, bool active)
{
   if (active)
      c.vgradient(x, y, size, size, cfg::rgba(0x33, 0x18, 0x0c), cfg::kAccent);
   else
      c.fill(x, y, size, size, cfg::kPanelAlt);

   // simple eighth note
   int cx = x + size / 2;
   int cy = y + size * 3 / 5;
   int r  = std::max(3, size / 8);
   uint32_t ink = active ? cfg::kWhite : cfg::kTextFaint;
   c.circle(cx - r, cy, r, ink);
   c.fill(cx, cy - size / 3, std::max(2, size / 14), size / 3 + r / 2, ink);
   c.fill(cx, cy - size / 3, size / 5, std::max(2, size / 14), ink);
}

void drawTabs(Canvas &c, const UiLayout &l, const UiState &s)
{
   int tabW = c.w / kTabCount;
   for (int i = 0; i < kTabCount; ++i)
   {
      int x     = i * tabW;
      bool act  = (i == s.tab);
      if (act)
      {
         c.fill(x + 6, l.topH + 4, tabW - 12, l.tabH - 8, cfg::kPanelHigh);
         c.fill(x + 6, l.topH + l.tabH - 6, tabW - 12, 3, cfg::kAccent);
      }
      uint32_t color = act ? cfg::kText : cfg::kTextDim;
      c.textCentered(l.topH + (l.tabH - 8 * l.scale) / 2, kTabLabels[i], color, l.scale, x, tabW);
   }
}

} // namespace

namespace ui
{

UiLayout layout(const Canvas &c, const UiState &s)
{
   UiLayout l;
   l.w = c.w;
   l.h = c.h;

   const bool big = c.h >= 600;
   l.scale   = big ? 3 : 2;
   l.pad     = big ? 32 : 18;
   l.topH    = big ? 64 : 44;
   l.tabH    = big ? 48 : 36;
   l.playerH = big ? 112 : 92;
   l.rowH    = big ? 64 : 48;

   l.listY   = l.topH + l.tabH;
   l.playerY = c.h - l.playerH;
   l.listH   = l.playerY - l.listY;

   if (s.tab == kTabSearch)
   {
      l.searchY = l.listY + 8;
      l.searchH = big ? 44 : 36;
      l.listY += l.searchH + 10;
      l.listH -= l.searchH + 10;
   }
   if (l.listH < 0)
      l.listH = 0;

   l.volBarW = std::max(60, c.w / 7);
   l.volBarH = 6;
   l.volBarX = c.w - l.pad - l.volBarW;
   l.volBarY = l.topH / 2 - l.volBarH / 2;
   l.volTextRight  = l.volBarX - 10;
   l.modeTextRight = l.volTextRight - 8 * l.scale * 5 - l.pad;

   l.artS = big ? 76 : 56;
   l.artX = l.pad;
   l.artY = l.playerY + (l.playerH - 20 - l.artS) / 2;
   l.textX  = l.artX + l.artS + 14;
   l.titleY = l.artY;
   l.subY   = l.artY + 8 * l.scale + 6;

   l.btnR     = big ? 20 : 15;
   l.btnNextX = c.w - l.pad - l.btnR;
   l.btnPlayX = l.btnNextX - (l.btnR * 2 + 16);
   l.btnPrevX = l.btnPlayX - (l.btnR * 2 + 16);
   l.btnY     = l.artY + l.artS / 2;

   l.progX = l.pad;
   l.progW = c.w - 2 * l.pad;
   l.progY = l.playerY + l.playerH - 16;
   l.progH = 6;

   return l;
}

void draw(Canvas &c, const UiState &s)
{
   if (!c.valid())
      return;

   const UiLayout l = layout(c, s);
   const int ts      = l.scale;
   const int tsSmall = 1;

   c.clear(cfg::kBg);

   // ---------------------------------------------------------------- top bar
   c.fill(0, 0, c.w, l.topH, cfg::kPanel);
   c.fill(0, l.topH - 2, c.w, 2, cfg::kLine);

   int tile = l.topH - (l.h >= 600 ? 20 : 16);
   if (tile < 12)
      tile = 12;
   int tileY = (l.topH - tile) / 2;
   c.fill(l.pad, tileY, tile, tile, cfg::kAccent);
   for (int i = 0; i < 4; ++i)
   {
      int bh = (tile / 5) * (i % 2 == 0 ? 2 : 1) + 3;
      c.fill(l.pad + 4 + i * (tile / 5), tileY + tile / 2 - bh / 2, 3, bh, cfg::kWhite);
   }

   int nameX = l.pad + tile + 12;
   c.text(nameX, (l.topH - 8 * ts) / 2, cfg::kAppName, cfg::kText, ts);

   int nameW = Canvas::textWidth(cfg::kAppName, ts);
   if (!s.userName.empty())
   {
      int start  = nameX + nameW + 14;
      int room   = l.modeTextRight - start - 8;
      size_t fit = Canvas::fitChars(room > 0 ? room : 0, ts);
      if (fit > 3)
         c.text(start, (l.topH - 8 * ts) / 2, util::ellipsize(s.userName, fit), cfg::kTextDim, ts);
   }

   // volume
   c.fill(l.volBarX, l.volBarY, l.volBarW, l.volBarH, cfg::kPanelAlt);
   int volW = (l.volBarW * clampInt(s.volume, 0, 100)) / 100;
   if (volW > 0)
      c.fill(l.volBarX, l.volBarY, volW, l.volBarH, cfg::kAccent);
   c.circle(l.volBarX + volW, l.volBarY + l.volBarH / 2, l.volBarH / 2 + 2, cfg::kWhite);

   c.textRight(l.volTextRight, (l.topH - 8 * ts) / 2, util::format("%d%%", s.volume),
               cfg::kTextDim, ts);

   if (!s.screenLabel.empty())
      c.textRight(l.modeTextRight, (l.topH - 8 * ts) / 2, s.screenLabel, cfg::kAccent, ts);

   // ------------------------------------------------------------------- tabs
   drawTabs(c, l, s);

   // -------------------------------------------------------------- search box
   if (s.tab == kTabSearch)
   {
      uint32_t border = s.searchActive ? cfg::kAccent : cfg::kLine;
      c.fill(l.pad, l.searchY, c.w - 2 * l.pad, l.searchH, cfg::kPanelAlt);
      c.rect(l.pad, l.searchY, c.w - 2 * l.pad, l.searchH, border);

      std::string shown = s.query;
      std::string hint  = "Search SoundCloud (tap here, then X)";
      size_t fit = Canvas::fitChars(c.w - 2 * l.pad - 24, ts);
      bool empty = shown.empty();
      if (empty)
         shown = hint;
      else if (shown.size() > fit)
         shown = shown.substr(shown.size() - fit);

      c.text(l.pad + 12, l.searchY + (l.searchH - 8 * ts) / 2, shown,
             empty ? cfg::kTextFaint : cfg::kText, ts);
   }

   // ------------------------------------------------------------------- list
   const int count = static_cast<int>(s.titles.size());

   if (count == 0)
   {
      std::string message = s.emptyText.empty() ? "Nothing here yet" : s.emptyText;
      c.textCentered(l.listY + l.listH / 2 - 8, util::ellipsize(message, Canvas::fitChars(c.w - 2 * l.pad, ts)),
                     cfg::kTextDim, ts, l.pad, c.w - 2 * l.pad);
   }
   else
   {
      const int visible = l.rowH > 0 ? l.listH / l.rowH : 0;
      const int first   = clampInt(s.scroll, 0, std::max(0, count - 1));

      for (int i = 0; i < visible; ++i)
      {
         const int idx = first + i;
         if (idx >= count)
            break;

         const int y      = l.listY + i * l.rowH;
         const bool sel   = (idx == s.selected);
         const bool even  = (i % 2) == 0;

         if (sel)
         {
            c.fill(0, y, c.w, l.rowH, cfg::kPanelHigh);
            c.fill(0, y, 4, l.rowH, cfg::kAccent);
         }
         else if (even)
         {
            c.fill(0, y, c.w, l.rowH, cfg::rgba(0x13, 0x13, 0x17));
         }

         int innerY = y + 6;
         if (s.showProfile)
         {
            c.text(l.pad + 8, y + (l.rowH - 8 * ts) / 2,
                   util::ellipsize(s.titles[idx], Canvas::fitChars(c.w / 2, ts)),
                   sel ? cfg::kText : cfg::kTextDim, ts);
            c.textRight(c.w - l.pad - 8, y + (l.rowH - 8 * ts) / 2,
                        idx < static_cast<int>(s.metas.size()) ? s.metas[idx] : std::string(),
                        cfg::kText, ts);
            continue;
         }

         std::string index = util::format("%d", idx + 1);
         c.textRight(l.pad + 8 * ts + 4, innerY + 1, index, cfg::kTextFaint, tsSmall);

         int titleX = l.pad + 8 * ts + 16;
         int metaW  = (tsSmall * 8 * 5) + 12;
         int room   = c.w - l.pad - metaW - titleX;
         size_t fit = Canvas::fitChars(room > 0 ? room : 0, ts);

         std::string title = idx < static_cast<int>(s.titles.size()) ? s.titles[idx] : "";
         c.text(titleX, innerY, util::ellipsize(title, fit),
                sel ? cfg::kText : cfg::rgba(0xdc, 0xdc, 0xe2), ts);

         if (idx < static_cast<int>(s.subtitles.size()) && !s.subtitles[idx].empty())
         {
            size_t subFit = Canvas::fitChars((room > 0 ? room : 0) + metaW, ts);
            c.text(titleX, innerY + 8 * ts + 4, util::ellipsize(s.subtitles[idx], subFit),
                   cfg::kTextDim, ts);
         }

         if (idx < static_cast<int>(s.metas.size()) && !s.metas[idx].empty())
            c.textRight(c.w - l.pad, innerY + 2, s.metas[idx], cfg::kTextDim, tsSmall);
      }

      // scrollbar
      if (visible > 0 && count > visible)
      {
         int trackX = c.w - 6;
         c.fill(trackX, l.listY, 4, l.listH, cfg::kPanelAlt);
         int thumbH = std::max(16, (visible * l.listH) / count);
         int maxScroll = std::max(1, count - visible);
         int thumbY = l.listY + ((l.listH - thumbH) * clampInt(s.scroll, 0, maxScroll)) / maxScroll;
         c.fill(trackX, thumbY, 4, thumbH, cfg::kAccentSoft);
      }
   }

   // ----------------------------------------------------------------- player
   c.fill(0, l.playerY, c.w, l.playerH, cfg::kPanel);
   c.fill(0, l.playerY, c.w, 2, cfg::kLine);

   drawArtwork(c, l.artX, l.artY, l.artS, s.hasTrack);

   int btnSpace = l.btnPrevX - (l.textX + 8);
   if (btnSpace > 40)
   {
      size_t fit = Canvas::fitChars(btnSpace, ts);
      std::string title = s.hasTrack ? s.nowTitle : "Nothing playing";
      c.text(l.textX, l.titleY, util::ellipsize(title, fit),
             s.hasTrack ? cfg::kText : cfg::kTextFaint, ts);

      std::string sub;
      if (s.hasTrack)
      {
         sub = s.nowArtist;
         if (!s.status.empty())
            sub += "  -  " + s.status;
      }
      else
      {
         sub = s.emptyText.empty() ? "Pick a track from your library" : s.emptyText;
      }
      size_t subFit = Canvas::fitChars(btnSpace, ts);
      c.text(l.textX, l.subY, util::ellipsize(sub, subFit), cfg::kTextDim, ts);
   }

   drawSkip(c, l.btnPrevX, l.btnY, l.btnR, cfg::kTextDim, false);
   drawTransport(c, l.btnPlayX, l.btnY, l.btnR, cfg::kAccent, cfg::kWhite, !s.paused && s.hasTrack);
   drawSkip(c, l.btnNextX, l.btnY, l.btnR, cfg::kTextDim, true);

   int64_t duration = s.durationMs > 0 ? s.durationMs : 0;
   c.fill(l.progX, l.progY, l.progW, l.progH, cfg::kPanelAlt);
   if (duration > 0)
   {
      int64_t pos = clampMs(s.positionMs, duration);
      int w = static_cast<int>((pos * l.progW) / duration);
      if (w > 0)
         c.fill(l.progX, l.progY, w, l.progH, cfg::kAccent);
      c.circle(l.progX + w, l.progY + l.progH / 2, l.progH / 2 + 1, cfg::kWhite);
   }

   int timesScale = l.h >= 600 ? 2 : 1;
   int timesY     = l.progY - 8 * timesScale - 6;
   c.text(l.progX, timesY, util::formatTime(s.positionMs), cfg::kTextFaint, timesScale);
   c.textRight(l.progX + l.progW, timesY, util::formatTime(duration), cfg::kTextDim, timesScale);

   // ---------------------------------------------------------------- overlays
   if (!s.banner.empty())
   {
      int bh = 8 * ts + 16;
      int by = l.listY + 8;
      c.fill(l.pad, by, c.w - 2 * l.pad, bh, cfg::kPanel);
      c.fill(l.pad, by, 4, bh, s.bannerColor ? s.bannerColor : cfg::kAccent);
      size_t fit = Canvas::fitChars(c.w - 2 * l.pad - 24, ts);
      c.text(l.pad + 14, by + (bh - 8 * ts) / 2, util::ellipsize(s.banner, fit),
             s.bannerColor ? s.bannerColor : cfg::kText, ts);
   }

   if (!s.busyText.empty())
   {
      int bw = std::min(c.w - 2 * l.pad, 8 * ts * 22 + 40);
      int bh = 8 * ts + 36;
      int bx = (c.w - bw) / 2;
      int by = (c.h - bh) / 2;
      c.fill(bx, by, bw, bh, cfg::kPanel);
      c.rect(bx, by, bw, bh, cfg::kAccent);
      c.textCentered(by + 18, util::ellipsize(s.busyText, Canvas::fitChars(bw - 24, ts)),
                     cfg::kText, ts, bx, bw);
   }
}

void drawPlaceholder(Canvas &c, const std::string &message)
{
   if (!c.valid())
      return;

   c.clear(cfg::kBg);
   c.vgradient(0, c.h / 2 - 60, c.w, 120, cfg::rgba(0x18, 0x0d, 0x08), cfg::kBg);

   int scale = c.h >= 600 ? 3 : 2;
   size_t fit = Canvas::fitChars(c.w - 80, scale);
   c.textCentered(c.h / 2 - 8 * scale, util::ellipsize(message, fit), cfg::kText, scale, 40,
                  c.w - 80);

}

// ---------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------

int tabAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   if (y < l.topH || y >= l.topH + l.tabH)
      return -1;
   int tabW = c.w / kTabCount;
   int idx  = x / (tabW > 0 ? tabW : 1);
   return (idx >= 0 && idx < kTabCount) ? idx : -1;
}

int rowAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   if (l.rowH <= 0 || y < l.listY || y >= l.listY + l.listH || x < 0 || x >= c.w)
      return -1;

   int row = (y - l.listY) / l.rowH;
   int idx = s.scroll + row;
   if (idx < 0 || idx >= static_cast<int>(s.titles.size()))
      return -1;
   return idx;
}

bool searchBoxAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   if (s.tab != kTabSearch || l.searchH <= 0)
      return false;
   return x >= l.pad && x < c.w - l.pad && y >= l.searchY && y < l.searchY + l.searchH;
}

static bool nearCircle(int x, int y, int cx, int cy, int radius)
{
   int dx = x - cx;
   int dy = y - cy;
   return dx * dx + dy * dy <= (radius + 8) * (radius + 8);
}

bool playPauseAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   return nearCircle(x, y, l.btnPlayX, l.btnY, l.btnR);
}

bool prevAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   return nearCircle(x, y, l.btnPrevX, l.btnY, l.btnR);
}

bool nextAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   return nearCircle(x, y, l.btnNextX, l.btnY, l.btnR);
}

int volumeAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   if (x < l.volBarX - 12 || x > l.volBarX + l.volBarW + 12)
      return -1;
   if (y < l.volBarY - 12 || y > l.volBarY + l.volBarH + 12)
      return -1;

   int v = ((x - l.volBarX) * 100) / (l.volBarW > 0 ? l.volBarW : 1);
   return clampInt(v, 0, 100);
}

int64_t progressAt(const Canvas &c, const UiState &s, int x, int y)
{
   const UiLayout l = layout(c, s);
   if (s.durationMs <= 0)
      return -1;
   if (x < l.progX - 6 || x > l.progX + l.progW + 6)
      return -1;
   if (y < l.progY - 14 || y > l.progY + l.progH + 14)
      return -1;

   int v = ((x - l.progX) * 1000) / (l.progW > 0 ? l.progW : 1);
   v     = clampInt(v, 0, 1000);
   return (s.durationMs * v) / 1000;
}

} // namespace ui
