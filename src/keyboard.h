// UTunes - thin wrapper around the native Wii U software keyboard (nn::swkbd),
// used to type the SoundCloud OAuth token and search queries.
#pragma once

#include <string>

#include <coreinit/filesystem.h>
#include <nn/swkbd/swkbd_cpp.h>

class Keyboard
{
public:
   enum class Status
   {
      Idle,
      Pending,
      Accepted,
      Cancelled
   };

   bool init();
   void shutdown();

   bool ready() const { return ready_; }
   Status status() const { return status_; }
   void clearStatus() { status_ = Status::Idle; }
   bool isOpen() const { return status_ == Status::Pending; }

   // Shows the input form on the GamePad (the system keyboard's native screen).
   bool open(const std::string &hint, const std::string &initial, int maxLength);
   void dismiss();

   // Feeds controller state and advances the keyboard animation.
   void update(const nn::swkbd::ControllerInfo &info);

   std::string text() const { return text_; }
   // True while the system wants the keyboard rendered on a given screen.
   bool visible() const;

   void drawTV();
   void drawDRC();

private:
   bool ready_  = false;
   bool created_ = false;
   Status status_ = Status::Idle;
   std::string text_;
   void *workMemory_ = nullptr;
   FSClient *fsClient_ = nullptr;
   char16_t initial_[512] = {0};
   char16_t hint_[256]    = {0};
};
