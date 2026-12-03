// UTunes - software renderer for two independent canvases (TV + GamePad) with a
// native GX2 presenter. SDL2's Wii U video driver would mirror a single texture
// to both screens, which cannot satisfy the "different content per screen" rule.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

struct Canvas
{
   int w      = 0;
   int h      = 0;
   int stride = 0; // pixels per row (may exceed w because of GX2 pitch padding)
   uint32_t *px = nullptr;

   uint32_t *row(int y) const { return px + static_cast<size_t>(y) * static_cast<size_t>(stride); }
   bool valid() const { return px != nullptr && w > 0 && h > 0; }

   void clear(uint32_t color);
   void pixel(int x, int y, uint32_t color);
   void blend(int x, int y, uint32_t color, uint8_t alpha);
   void fill(int x, int y, int w0, int h0, uint32_t color);
   void rect(int x, int y, int w0, int h0, uint32_t color);
   void vgradient(int x, int y, int w0, int h0, uint32_t top, uint32_t bottom);
   void circle(int cx, int cy, int radius, uint32_t color);
   void line(int x0, int y0, int x1, int y1, uint32_t color, int thickness = 1);

   // 8x8 bitmap text
   void text(int x, int y, const std::string &s, uint32_t color, int scale = 2);
   void textCentered(int y, const std::string &s, uint32_t color, int scale, int areaX, int areaW);
   void textRight(int rightX, int y, const std::string &s, uint32_t color, int scale);

   static int textWidth(const std::string &s, int scale);
   static int textHeight(int scale) { return 8 * scale; }
   // Maximum characters that fit in `width` pixels at `scale`.
   static size_t fitChars(size_t width, int scale);
};

class Gfx
{
public:
   bool init();
   void shutdown();

   // Pushes both canvases to the screens.
   void present();

   // The Wii U software keyboard must draw inside a valid GX2 context, so the
   // presenter calls these hooks right after compositing each screen.
   void setKeyboardHooks(bool *visible, void (*drawTV)(), void (*drawDRC)())
   {
      keyboardVisible_ = visible;
      keyboardDrawTV_  = drawTV;
      keyboardDrawDRC_ = drawDRC;
   }

   Canvas &tv() { return tvCanvas_; }
   Canvas &drc() { return drcCanvas_; }

private:
   struct Impl;
   Impl *impl_ = nullptr;
   bool *keyboardVisible_ = nullptr;
   void (*keyboardDrawTV_)()  = nullptr;
   void (*keyboardDrawDRC_)() = nullptr;
   Canvas tvCanvas_{};
   Canvas drcCanvas_{};
};
