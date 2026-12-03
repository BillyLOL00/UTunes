// UTunes - unified input across the GamePad (VPAD), Wii U Pro Controller and
// Wii Remote (KPAD). Exposes a per-frame edge + held button mask and touch data.
#pragma once

#include <cstdint>

#include <padscore/kpad.h>
#include <vpad/input.h>

enum class Btn : uint32_t
{
   A = 0,
   B,
   X,
   Y,
   Left,
   Right,
   Up,
   Down,
   L,
   R,
   ZL,
   ZR,
   Plus,
   Minus,
   Home,
   StickL,
   StickR,
   One,
   Two,
   Count
};

inline uint32_t bit(Btn b) { return 1u << static_cast<uint32_t>(b); }

struct TouchState
{
   bool down = false;
   int x     = 0; // calibrated coordinates in the 1280x720 touch space
   int y     = 0;
};

struct InputFrame
{
   uint32_t pressed = 0; // edge-triggered this frame
   uint32_t held    = 0; // currently held
   TouchState touch;
   bool touchTapped = false; // touch began this frame
   bool touchReleased = false;

   bool down(Btn b) const { return (pressed & bit(b)) != 0; }
   bool isHeld(Btn b) const { return (held & bit(b)) != 0; }
   bool any() const { return pressed != 0 || touchTapped; }
};

class Input
{
public:
   bool init();
   void shutdown();
   void poll();

   const InputFrame &frame() const { return frame_; }

   // Raw samples are forwarded to the system software keyboard each frame.
   VPADStatus *vpadStatus() { return &vpad_; }
   KPADStatus *kpadStatus(int channel);

private:
   InputFrame frame_{};
   VPADStatus vpad_{};
   KPADStatus kpad_[4]{};
   bool wasTouching_ = false;
   int lastTouchX_   = 0;
   int lastTouchY_   = 0;
};
