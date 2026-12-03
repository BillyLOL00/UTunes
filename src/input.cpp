#include "input.h"

#include <cstring>

#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>

#include "util.h"

namespace
{

constexpr int kPadChannels = 4;

void mapVpad(uint32_t hold, uint32_t trigger, InputFrame &f)
{
   struct Map
   {
      uint32_t vpadBit;
      Btn btn;
   };
   static const Map maps[] = {
       {VPAD_BUTTON_A, Btn::A},
       {VPAD_BUTTON_B, Btn::B},
       {VPAD_BUTTON_X, Btn::X},
       {VPAD_BUTTON_Y, Btn::Y},
       {VPAD_BUTTON_LEFT, Btn::Left},
       {VPAD_BUTTON_RIGHT, Btn::Right},
       {VPAD_BUTTON_UP, Btn::Up},
       {VPAD_BUTTON_DOWN, Btn::Down},
       {VPAD_BUTTON_L, Btn::L},
       {VPAD_BUTTON_R, Btn::R},
       {VPAD_BUTTON_ZL, Btn::ZL},
       {VPAD_BUTTON_ZR, Btn::ZR},
       {VPAD_BUTTON_PLUS, Btn::Plus},
       {VPAD_BUTTON_MINUS, Btn::Minus},
       {VPAD_BUTTON_HOME, Btn::Home},
       {VPAD_BUTTON_STICK_L, Btn::StickL},
       {VPAD_BUTTON_STICK_R, Btn::StickR},
   };

   for (const Map &m : maps)
   {
      if (hold & m.vpadBit)
         f.held |= bit(m.btn);
      if (trigger & m.vpadBit)
         f.pressed |= bit(m.btn);
   }
}

void mapKpadCore(uint32_t hold, uint32_t trigger, InputFrame &f)
{
   struct Map
   {
      uint32_t bit;
      Btn btn;
   };
   static const Map maps[] = {
       {WPAD_BUTTON_A, Btn::A},       {WPAD_BUTTON_B, Btn::B},
       {WPAD_BUTTON_1, Btn::X},       {WPAD_BUTTON_2, Btn::Y},
       {WPAD_BUTTON_LEFT, Btn::Left}, {WPAD_BUTTON_RIGHT, Btn::Right},
       {WPAD_BUTTON_UP, Btn::Up},     {WPAD_BUTTON_DOWN, Btn::Down},
       {WPAD_BUTTON_PLUS, Btn::Plus}, {WPAD_BUTTON_MINUS, Btn::Minus},
       {WPAD_BUTTON_HOME, Btn::Home}, {WPAD_BUTTON_Z, Btn::ZL},
       {WPAD_BUTTON_C, Btn::ZR},
   };

   for (const Map &m : maps)
   {
      if (hold & m.bit)
         f.held |= bit(m.btn);
      if (trigger & m.bit)
         f.pressed |= bit(m.btn);
   }
}

// Classic and Pro controllers share the same button bit positions.
void mapClassicLike(uint32_t hold, uint32_t trigger, InputFrame &f)
{
   struct Map
   {
      uint32_t bit;
      Btn btn;
   };
   static const Map maps[] = {
       {WPAD_CLASSIC_BUTTON_A, Btn::A},
       {WPAD_CLASSIC_BUTTON_B, Btn::B},
       {WPAD_CLASSIC_BUTTON_X, Btn::X},
       {WPAD_CLASSIC_BUTTON_Y, Btn::Y},
       {WPAD_CLASSIC_BUTTON_LEFT, Btn::Left},
       {WPAD_CLASSIC_BUTTON_RIGHT, Btn::Right},
       {WPAD_CLASSIC_BUTTON_UP, Btn::Up},
       {WPAD_CLASSIC_BUTTON_DOWN, Btn::Down},
       {WPAD_CLASSIC_BUTTON_L, Btn::L},
       {WPAD_CLASSIC_BUTTON_R, Btn::R},
       {WPAD_CLASSIC_BUTTON_ZL, Btn::ZL},
       {WPAD_CLASSIC_BUTTON_ZR, Btn::ZR},
       {WPAD_CLASSIC_BUTTON_PLUS, Btn::Plus},
       {WPAD_CLASSIC_BUTTON_MINUS, Btn::Minus},
       {WPAD_CLASSIC_BUTTON_HOME, Btn::Home},
   };

   for (const Map &m : maps)
   {
      if (hold & m.bit)
         f.held |= bit(m.btn);
      if (trigger & m.bit)
         f.pressed |= bit(m.btn);
   }

   if (hold & WPAD_PRO_BUTTON_STICK_L)
      f.held |= bit(Btn::StickL);
   if (hold & WPAD_PRO_BUTTON_STICK_R)
      f.held |= bit(Btn::StickR);
}

} // namespace

bool Input::init()
{
   KPADInit();
   WPADEnableURCC(true);
   VPADSetBtnRepeat(VPAD_CHAN_0, 0.35f, 0.10f);
   util::log("input: initialised");
   return true;
}

KPADStatus *Input::kpadStatus(int channel)
{
   if (channel < 0 || channel >= kPadChannels)
      return nullptr;
   return &kpad_[channel];
}

void Input::shutdown()
{
   KPADShutdown();
}

void Input::poll()
{
   frame_ = InputFrame{};

   // --- GamePad -------------------------------------------------------------
   VPADStatus status;
   memset(&status, 0, sizeof(status));
   VPADReadError vErr = VPAD_READ_SUCCESS;
   int32_t read        = VPADRead(VPAD_CHAN_0, &status, 1, &vErr);
   vpad_               = status;

   if (read > 0 && vErr == VPAD_READ_SUCCESS)
   {
      mapVpad(status.hold, status.trigger, frame_);

      VPADTouchData *raw = &status.tpFiltered2;
      if (!raw->touched)
         raw = &status.tpFiltered1;
      if (!raw->touched)
         raw = &status.tpNormal;

      TouchState touch;
      if (raw->touched)
      {
         VPADTouchData calibrated;
         memset(&calibrated, 0, sizeof(calibrated));
         VPADGetTPCalibratedPoint(VPAD_CHAN_0, &calibrated, raw);
         if (calibrated.touched)
         {
            touch.down = true;
            touch.x    = calibrated.x;
            touch.y    = calibrated.y;
         }
      }

      if (touch.down && !wasTouching_)
         frame_.touchTapped = true;
      if (!touch.down && wasTouching_)
         frame_.touchReleased = true;

      wasTouching_ = touch.down;
      lastTouchX_  = touch.down ? touch.x : lastTouchX_;
      lastTouchY_  = touch.down ? touch.y : lastTouchY_;

      frame_.touch      = touch;
      frame_.touch.x    = lastTouchX_;
      frame_.touch.y    = lastTouchY_;
      frame_.touch.down = touch.down;
   }

   // --- Wii Remote / Pro / Classic -----------------------------------------
   for (int ch = 0; ch < kPadChannels; ++ch)
   {
      KPADStatus pad;
      memset(&pad, 0, sizeof(pad));

      uint32_t count = KPADRead(static_cast<KPADChan>(WPAD_CHAN_0 + ch), &pad, 1);
      if (count == 0)
         continue;
      kpad_[ch] = pad;

      mapKpadCore(pad.hold, pad.trigger, frame_);

      if (pad.extensionType == WPAD_EXT_PRO_CONTROLLER)
         mapClassicLike(pad.pro.hold, pad.pro.trigger, frame_);
      else if (pad.extensionType == WPAD_EXT_CLASSIC)
         mapClassicLike(pad.classic.hold, pad.classic.trigger, frame_);
   }
}
