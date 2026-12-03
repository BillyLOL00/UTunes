// UTunes - global constants, paths and palette.
#pragma once

#include <cstdint>

#ifndef UTUNES_VERSION
#define UTUNES_VERSION "1.0.0"
#endif

namespace cfg
{

inline constexpr const char *kAppName    = "UTunes";
inline constexpr const char *kVersion    = UTUNES_VERSION;
inline constexpr const char *kUserAgent  = "UTunes/1.0 (Nintendo Wii U; Aroma)";

// --- filesystem ---------------------------------------------------------------
inline constexpr const char *kAppDir     = "sd:/wiiu/apps/UTunes";
inline constexpr const char *kAuthFile   = "sd:/wiiu/apps/UTunes/auth.json";
inline constexpr const char *kLogFile    = "sd:/wiiu/apps/UTunes/utunes.log";
inline constexpr const char *kCaBundle   = "romfs:/ca-bundle.crt";
inline constexpr const char *kShaderFile = "romfs:/quad.gsh";

// --- screen geometry ----------------------------------------------------------
inline constexpr int kTvWidth  = 1280;
inline constexpr int kTvHeight = 720;
inline constexpr int kDrcWidth  = 854;
inline constexpr int kDrcHeight = 480;

// --- network ------------------------------------------------------------------
inline constexpr const char *kApiBase    = "https://api-v2.soundcloud.com";
inline constexpr const char *kWebBase    = "https://soundcloud.com";
inline constexpr const char *kClientIdPatternHint = "a-v2.sndcdn.com";
inline constexpr int kApiPageSize  = 50;
inline constexpr int kSearchLimit  = 40;
inline constexpr int kHttpTimeoutS = 20;

// --- audio --------------------------------------------------------------------
inline constexpr int kAudioRate     = 44100;
inline constexpr int kAudioChannels = 2;
inline constexpr int kVolumeStep    = 5;

// --- colours (RGBA8888, big endian byte order R,G,B,A) ------------------------
constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 0xFF)
{
   return (static_cast<uint32_t>(r) << 24) | (static_cast<uint32_t>(g) << 16) |
          (static_cast<uint32_t>(b) << 8) | static_cast<uint32_t>(a);
}

inline constexpr uint32_t kBg         = rgba(0x0e, 0x0e, 0x10);
inline constexpr uint32_t kPanel      = rgba(0x17, 0x17, 0x1b);
inline constexpr uint32_t kPanelAlt   = rgba(0x1f, 0x1f, 0x25);
inline constexpr uint32_t kPanelHigh  = rgba(0x2b, 0x1a, 0x12);
inline constexpr uint32_t kLine       = rgba(0x2c, 0x2c, 0x33);
inline constexpr uint32_t kText       = rgba(0xf3, 0xf3, 0xf5);
inline constexpr uint32_t kTextDim    = rgba(0x9c, 0x9e, 0xa6);
inline constexpr uint32_t kTextFaint  = rgba(0x6a, 0x6c, 0x74);
inline constexpr uint32_t kAccent     = rgba(0xff, 0x55, 0x00);
inline constexpr uint32_t kAccentSoft = rgba(0x66, 0x24, 0x08);
inline constexpr uint32_t kGood       = rgba(0x3e, 0xcf, 0x8e);
inline constexpr uint32_t kBad        = rgba(0xff, 0x5a, 0x5a);
inline constexpr uint32_t kWhite      = rgba(0xff, 0xff, 0xff);
inline constexpr uint32_t kBlack      = rgba(0x00, 0x00, 0x00);

} // namespace cfg
