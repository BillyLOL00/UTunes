#include "gfx.h"

#include <cstring>
#include <cstddef>
#include <malloc.h>

#include <coreinit/memdefaultheap.h>
#include <vector>

#include <gx2/draw.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2/utils.h>
#include <gx2r/buffer.h>
#include <gx2r/draw.h>
#include <whb/gfx.h>

#include "config.h"
#include "font8x8_basic.h"
#include "util.h"

// ---------------------------------------------------------------------------
// Canvas
// ---------------------------------------------------------------------------

void Canvas::clear(uint32_t color)
{
   if (!valid())
      return;
   for (int y = 0; y < h; ++y)
   {
      uint32_t *r = row(y);
      for (int x = 0; x < w; ++x)
         r[x] = color;
   }
}

void Canvas::pixel(int x, int y, uint32_t color)
{
   if (x < 0 || y < 0 || x >= w || y >= h)
      return;
   row(y)[x] = color;
}

void Canvas::blend(int x, int y, uint32_t color, uint8_t alpha)
{
   if (x < 0 || y < 0 || x >= w || y >= h || alpha == 0)
      return;
   if (alpha == 255)
   {
      row(y)[x] = color;
      return;
   }

   uint32_t *p = &row(y)[x];
   uint32_t dst = *p;
   int a  = alpha;
   int ia = 255 - a;

   int dr = (dst >> 24) & 0xFF, dg = (dst >> 16) & 0xFF, db = (dst >> 8) & 0xFF;
   int sr = (color >> 24) & 0xFF, sg = (color >> 16) & 0xFF, sb = (color >> 8) & 0xFF;

   int r = (sr * a + dr * ia) / 255;
   int g = (sg * a + dg * ia) / 255;
   int b = (sb * a + db * ia) / 255;
   *p = cfg::rgba(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b),
                  static_cast<uint8_t>(dst & 0xFF));
}

void Canvas::fill(int x, int y, int w0, int h0, uint32_t color)
{
   if (!valid() || w0 <= 0 || h0 <= 0)
      return;
   int x0 = x < 0 ? 0 : x;
   int y0 = y < 0 ? 0 : y;
   int x1 = x + w0;
   int y1 = y + h0;
   if (x1 > w)
      x1 = w;
   if (y1 > h)
      y1 = h;

   for (int yy = y0; yy < y1; ++yy)
   {
      uint32_t *r = row(yy);
      for (int xx = x0; xx < x1; ++xx)
         r[xx] = color;
   }
}

void Canvas::rect(int x, int y, int w0, int h0, uint32_t color)
{
   fill(x, y, w0, 1, color);
   fill(x, y + h0 - 1, w0, 1, color);
   fill(x, y, 1, h0, color);
   fill(x + w0 - 1, y, 1, h0, color);
}

void Canvas::vgradient(int x, int y, int w0, int h0, uint32_t top, uint32_t bottom)
{
   if (h0 <= 0)
      return;
   for (int i = 0; i < h0; ++i)
   {
      int t = (i * 255) / (h0 > 1 ? h0 - 1 : 1);
      auto mix = [&](int shift) {
         int a = (top >> shift) & 0xFF;
         int b = (bottom >> shift) & 0xFF;
         return (a * (255 - t) + b * t) / 255;
      };
      uint32_t c = cfg::rgba(static_cast<uint8_t>(mix(24)), static_cast<uint8_t>(mix(16)),
                             static_cast<uint8_t>(mix(8)), 0xFF);
      fill(x, y + i, w0, 1, c);
   }
}

void Canvas::circle(int cx, int cy, int radius, uint32_t color)
{
   if (radius <= 0)
      return;
   int r2 = radius * radius;
   for (int y = -radius; y <= radius; ++y)
   {
      for (int x = -radius; x <= radius; ++x)
      {
         if (x * x + y * y <= r2)
            pixel(cx + x, cy + y, color);
      }
   }
}

void Canvas::line(int x0, int y0, int x1, int y1, uint32_t color, int thickness)
{
   int dx = x1 - x0;
   int dy = y1 - y0;
   int steps = (dx > 0 ? dx : -dx);
   int sy    = (dy > 0 ? dy : -dy);
   if (sy > steps)
      steps = sy;
   if (steps == 0)
   {
      fill(x0, y0, thickness, thickness, color);
      return;
   }

   for (int i = 0; i <= steps; ++i)
   {
      int x = x0 + (dx * i) / steps;
      int y = y0 + (dy * i) / steps;
      fill(x, y, thickness, thickness, color);
   }
}

int Canvas::textWidth(const std::string &s, int scale)
{
   if (s.empty())
      return 0;
   return static_cast<int>(s.size()) * 8 * scale;
}

size_t Canvas::fitChars(size_t width, int scale)
{
   size_t per = static_cast<size_t>(8 * scale);
   if (per == 0)
      return 0;
   return width / per;
}

void Canvas::text(int x, int y, const std::string &s, uint32_t color, int scale)
{
   if (!valid() || scale <= 0)
      return;

   int cx = x;
   for (size_t i = 0; i < s.size(); ++i)
   {
      unsigned char ch = static_cast<unsigned char>(s[i]);
      if (ch < 32 || ch > 126)
         ch = '?';

      const unsigned char *glyph = font8x8_basic[ch];
      for (int gy = 0; gy < 8; ++gy)
      {
         unsigned char bits = static_cast<unsigned char>(glyph[gy]);
         if (!bits)
            continue;
         for (int gx = 0; gx < 8; ++gx)
         {
            if (bits & (1 << gx))
               fill(cx + gx * scale, y + gy * scale, scale, scale, color);
         }
      }
      cx += 8 * scale;
   }
}

void Canvas::textCentered(int y, const std::string &s, uint32_t color, int scale, int areaX, int areaW)
{
   int tw = textWidth(s, scale);
   text(areaX + (areaW - tw) / 2, y, s, color, scale);
}

void Canvas::textRight(int rightX, int y, const std::string &s, uint32_t color, int scale)
{
   text(rightX - textWidth(s, scale), y, s, color, scale);
}

// ---------------------------------------------------------------------------
// GX2 presenter
// ---------------------------------------------------------------------------

struct Gfx::Impl
{
   WHBGfxShaderGroup group = {};
   GX2Sampler sampler = {};
   // one vertex stream per screen: pixel-space shaders need different data for
   // 1280x720 and 854x480, and GX2 reads the buffer when the draw call executes
   GX2RBuffer posBuf[2] = {};
   GX2RBuffer uvBuf[2]  = {};
   GX2Texture tvTex = {};
   GX2Texture drcTex = {};
   std::vector<uint8_t> shaderData;
   bool ready = false;

   // The shader shipped in romfs/ expects positions already in clip space. If a
   // build ever swaps in SDL's viewport shader (which takes pixel coordinates
   // plus u_viewSize/u_texSize uniforms) the loop below adapts to it instead of
   // drawing nothing.
   bool pixelSpace      = false;
   int32_t viewSizeOffset = -1;
   int32_t texSizeOffset  = -1;
};

namespace
{

const float kPositions[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
// texture V axis is flipped relative to clip space on the Wii U
const float kTexCoords[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};

bool nameContainsCI(const char *name, const char *needle)
{
   if (!name || !needle)
      return false;
   const size_t nl = std::strlen(needle);
   const size_t len = std::strlen(name);
   if (nl > len)
      return false;

   for (size_t i = 0; i + nl <= len; ++i)
   {
      size_t j = 0;
      for (; j < nl; ++j)
      {
         char a = name[i + j];
         char b = needle[j];
         if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
         if (b >= 'A' && b <= 'Z')
            b = static_cast<char>(b - 'A' + 'a');
         if (a != b)
            break;
      }
      if (j == nl)
         return true;
   }
   return false;
}

void uploadVertices(GX2RBuffer &buf, const float verts[4][2])
{
   void *dst = GX2RLockBufferEx(&buf, static_cast<GX2RResourceFlags>(0));
   if (dst)
      memcpy(dst, verts, sizeof(float) * 8);
   GX2RUnlockBufferEx(&buf, static_cast<GX2RResourceFlags>(0));
}

bool setupTexture(GX2Texture &tex, Canvas &canvas, int width, int height)
{
   memset(&tex, 0, sizeof(tex));
   tex.surface.width       = static_cast<uint32_t>(width);
   tex.surface.height      = static_cast<uint32_t>(height);
   tex.surface.depth       = 1;
   tex.surface.dim         = GX2_SURFACE_DIM_TEXTURE_2D;
   tex.surface.format      = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
   tex.surface.tileMode    = GX2_TILE_MODE_LINEAR_ALIGNED;
   tex.surface.use         = GX2_SURFACE_USE_TEXTURE;
   tex.surface.pitch       = 0;
   tex.surface.mipLevels   = 1;
   tex.viewNumSlices       = 1;
   tex.compMap             = 0x00010203;
   tex.surface.aa          = GX2_AA_MODE1X;

   GX2CalcSurfaceSizeAndAlignment(&tex.surface);
   GX2InitTextureRegs(&tex);

   tex.surface.image = MEMAllocFromDefaultHeapEx(tex.surface.imageSize, tex.surface.alignment);
   if (!tex.surface.image)
      return false;
   memset(tex.surface.image, 0, tex.surface.imageSize);

   canvas.w      = width;
   canvas.h      = height;
   canvas.stride = static_cast<int>(tex.surface.pitch / 4);
   canvas.px     = static_cast<uint32_t *>(tex.surface.image);
   return true;
}

} // namespace

bool Gfx::init()
{
   impl_ = new Impl();
   if (!impl_)
      return false;

   std::string shader;
   if (!util::readFile(cfg::kShaderFile, shader) || shader.empty())
   {
      util::log("gfx: cannot read shader %s", cfg::kShaderFile);
      return false;
   }
   impl_->shaderData.assign(shader.begin(), shader.end());

   if (!WHBGfxInit())
   {
      util::log("gfx: WHBGfxInit failed");
      return false;
   }

   if (!WHBGfxLoadGFDShaderGroup(&impl_->group, 0, impl_->shaderData.data()))
   {
      util::log("gfx: WHBGfxLoadGFDShaderGroup failed");
      return false;
   }

   // Bind the vertex attributes by looking up the names the shader actually
   // declares, then fall back to the names documented for romfs/quad.gsh.
   const char *posName = nullptr;
   const char *uvName  = nullptr;
   GX2VertexShader *vs = impl_->group.vertexShader;
   if (vs)
   {
      for (uint32_t i = 0; i < vs->attribVarCount; ++i)
      {
         const char *n = vs->attribVars[i].name;
         if (!n)
            continue;
         if (!posName && nameContainsCI(n, "pos"))
            posName = n;
         else if (!uvName && (nameContainsCI(n, "tex") || nameContainsCI(n, "uv")))
            uvName = n;
      }
      for (uint32_t i = 0; i < vs->uniformVarCount; ++i)
      {
         const char *n = vs->uniformVars[i].name;
         if (!n)
            continue;
         if (nameContainsCI(n, "viewsize"))
            impl_->viewSizeOffset = static_cast<int32_t>(vs->uniformVars[i].offset);
         else if (nameContainsCI(n, "texsize"))
            impl_->texSizeOffset = static_cast<int32_t>(vs->uniformVars[i].offset);
      }
   }
   impl_->pixelSpace = impl_->viewSizeOffset >= 0 && impl_->texSizeOffset >= 0;

   if (impl_->pixelSpace)
      util::log("gfx: shader takes pixel-space positions (viewSize %d, texSize %d)",
                impl_->viewSizeOffset, impl_->texSizeOffset);

   bool posBound = posName && WHBGfxInitShaderAttribute(&impl_->group, posName, 0, 0,
                                                        GX2_ATTRIB_FORMAT_FLOAT_32_32);
   if (!posBound)
      posBound = WHBGfxInitShaderAttribute(&impl_->group, "position", 0, 0,
                                           GX2_ATTRIB_FORMAT_FLOAT_32_32);

   bool uvBound = uvName && WHBGfxInitShaderAttribute(&impl_->group, uvName, 1, 0,
                                                      GX2_ATTRIB_FORMAT_FLOAT_32_32);
   if (!uvBound)
      uvBound = WHBGfxInitShaderAttribute(&impl_->group, "tex_coord_in", 1, 0,
                                          GX2_ATTRIB_FORMAT_FLOAT_32_32);

   if (!posBound || !uvBound)
   {
      util::log("gfx: shader attributes missing (position=%d texcoord=%d)", posBound, uvBound);
      return false;
   }

   WHBGfxInitFetchShader(&impl_->group);

   GX2InitSampler(&impl_->sampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);

   for (int s = 0; s < 2; ++s)
   {
      impl_->posBuf[s].flags = static_cast<GX2RResourceFlags>(GX2R_RESOURCE_BIND_VERTEX_BUFFER |
                                                              GX2R_RESOURCE_USAGE_CPU_WRITE |
                                                              GX2R_RESOURCE_USAGE_GPU_READ);
      impl_->posBuf[s].elemSize  = 8;
      impl_->posBuf[s].elemCount = 4;
      if (!GX2RCreateBuffer(&impl_->posBuf[s]))
      {
         util::log("gfx: GX2RCreateBuffer(position %d) failed", s);
         return false;
      }
      uploadVertices(impl_->posBuf[s], kPositions);

      impl_->uvBuf[s].flags = static_cast<GX2RResourceFlags>(GX2R_RESOURCE_BIND_VERTEX_BUFFER |
                                                             GX2R_RESOURCE_USAGE_CPU_WRITE |
                                                             GX2R_RESOURCE_USAGE_GPU_READ);
      impl_->uvBuf[s].elemSize  = 8;
      impl_->uvBuf[s].elemCount = 4;
      if (!GX2RCreateBuffer(&impl_->uvBuf[s]))
      {
         util::log("gfx: GX2RCreateBuffer(texcoord %d) failed", s);
         return false;
      }
      uploadVertices(impl_->uvBuf[s], kTexCoords);
   }

   if (!setupTexture(impl_->tvTex, tvCanvas_, cfg::kTvWidth, cfg::kTvHeight))
   {
      util::log("gfx: TV texture allocation failed");
      return false;
   }
   if (!setupTexture(impl_->drcTex, drcCanvas_, cfg::kDrcWidth, cfg::kDrcHeight))
   {
      util::log("gfx: DRC texture allocation failed");
      return false;
   }

   impl_->ready = true;
   util::log("gfx: ready (TV %dx%d stride %d, DRC %dx%d stride %d)", tvCanvas_.w, tvCanvas_.h,
             tvCanvas_.stride, drcCanvas_.w, drcCanvas_.h, drcCanvas_.stride);
   return true;
}

void Gfx::shutdown()
{
   if (!impl_)
      return;

   if (impl_->tvTex.surface.image)
      MEMFreeToDefaultHeap(impl_->tvTex.surface.image);
   if (impl_->drcTex.surface.image)
      MEMFreeToDefaultHeap(impl_->drcTex.surface.image);

   tvCanvas_  = Canvas{};
   drcCanvas_ = Canvas{};

   for (int s = 0; s < 2; ++s)
   {
      if (impl_->posBuf[s].buffer)
         GX2RDestroyBufferEx(&impl_->posBuf[s], static_cast<GX2RResourceFlags>(0));
      if (impl_->uvBuf[s].buffer)
         GX2RDestroyBufferEx(&impl_->uvBuf[s], static_cast<GX2RResourceFlags>(0));
   }

   if (impl_->ready)
      WHBGfxShutdown();

   delete impl_;
   impl_ = nullptr;
}

void Gfx::present()
{
   if (!impl_ || !impl_->ready)
      return;

   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, impl_->tvTex.surface.image,
                 impl_->tvTex.surface.imageSize);
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, impl_->drcTex.surface.image,
                 impl_->drcTex.surface.imageSize);

   WHBGfxBeginRender();

   auto drawScreen = [&](int screen, GX2Texture &tex, int width, int height) {
      if (impl_->pixelSpace)
      {
         const float fw = static_cast<float>(width);
         const float fh = static_cast<float>(height);
         const float pos[4][2] = {{0.0f, 0.0f}, {fw, 0.0f}, {fw, fh}, {0.0f, fh}};
         const float uv[4][2]  = {{0.0f, 0.0f}, {fw, 0.0f}, {fw, fh}, {0.0f, fh}};
         uploadVertices(impl_->posBuf[screen], pos);
         uploadVertices(impl_->uvBuf[screen], uv);
         if (impl_->viewSizeOffset >= 0)
         {
            float size[4] = {fw, fh, 0.0f, 0.0f};
            GX2SetVertexUniformReg(static_cast<uint32_t>(impl_->viewSizeOffset), 1, size);
         }
         if (impl_->texSizeOffset >= 0)
         {
            float size[4] = {fw, fh, 0.0f, 0.0f};
            GX2SetVertexUniformReg(static_cast<uint32_t>(impl_->texSizeOffset), 1, size);
         }
      }

      GX2SetFetchShader(&impl_->group.fetchShader);
      GX2SetVertexShader(impl_->group.vertexShader);
      GX2SetPixelShader(impl_->group.pixelShader);
      GX2RSetAttributeBuffer(&impl_->posBuf[screen], 0, impl_->posBuf[screen].elemSize, 0);
      GX2RSetAttributeBuffer(&impl_->uvBuf[screen], 1, impl_->uvBuf[screen].elemSize, 0);
      GX2SetPixelTexture(&tex, impl_->group.pixelShader->samplerVars[0].location);
      GX2SetPixelSampler(&impl_->sampler, impl_->group.pixelShader->samplerVars[0].location);
      GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 0, 1);
   };

   WHBGfxBeginRenderTV();
   WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
   drawScreen(0, impl_->tvTex, cfg::kTvWidth, cfg::kTvHeight);
   if (keyboardVisible_ && *keyboardVisible_ && keyboardDrawTV_)
      keyboardDrawTV_();
   WHBGfxFinishRenderTV();

   WHBGfxBeginRenderDRC();
   WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
   drawScreen(1, impl_->drcTex, cfg::kDrcWidth, cfg::kDrcHeight);
   if (keyboardVisible_ && *keyboardVisible_ && keyboardDrawDRC_)
      keyboardDrawDRC_();
   WHBGfxFinishRenderDRC();

   WHBGfxFinishRender();
}
