#include "keyboard.h"

#include <cstring>
#include <malloc.h>

#include <coreinit/filesystem.h>
#include <coreinit/memdefaultheap.h>

#include "util.h"

namespace
{

void utf8ToUtf16(const std::string &in, char16_t *out, size_t capacity)
{
   size_t o = 0;
   for (size_t i = 0; i < in.size() && o + 1 < capacity;)
   {
      unsigned char c = static_cast<unsigned char>(in[i]);
      uint32_t cp     = 0;
      size_t extra    = 0;

      if (c < 0x80)
      {
         cp = c;
      }
      else if ((c & 0xE0) == 0xC0)
      {
         cp    = c & 0x1F;
         extra = 1;
      }
      else if ((c & 0xF0) == 0xE0)
      {
         cp    = c & 0x0F;
         extra = 2;
      }
      else
      {
         cp    = c & 0x07;
         extra = 3;
      }

      if (i + extra >= in.size())
         break;
      for (size_t k = 1; k <= extra; ++k)
         cp = (cp << 6) | (static_cast<unsigned char>(in[i + k]) & 0x3F);

      i += extra + 1;

      if (cp >= 0x10000)
      {
         cp -= 0x10000;
         if (o + 2 < capacity)
         {
            out[o++] = static_cast<char16_t>(0xD800 + (cp >> 10));
            out[o++] = static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
         }
      }
      else
      {
         out[o++] = static_cast<char16_t>(cp);
      }
   }
   out[o] = 0;
}

std::string utf16ToUtf8(const char16_t *in)
{
   std::string out;
   if (!in)
      return out;

   for (size_t i = 0; in[i] != 0; ++i)
   {
      uint32_t cp = in[i];
      if (cp >= 0xD800 && cp <= 0xDBFF && in[i + 1] >= 0xDC00 && in[i + 1] <= 0xDFFF)
      {
         cp = 0x10000 + ((cp - 0xD800) << 10) + (in[i + 1] - 0xDC00);
         ++i;
      }

      if (cp < 0x80)
      {
         out.push_back(static_cast<char>(cp));
      }
      else if (cp < 0x800)
      {
         out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
         out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      }
      else if (cp < 0x10000)
      {
         out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
         out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
         out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      }
      else
      {
         out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
         out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
         out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
         out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      }
   }
   return out;
}

} // namespace

bool Keyboard::init()
{
   if (created_)
      return true;

   const uint32_t size = nn::swkbd::GetWorkMemorySize(0);
   workMemory_         = MEMAllocFromDefaultHeapEx(size, 0x40);
   if (!workMemory_)
   {
      util::log("keyboard: work memory allocation failed (%u bytes)", size);
      return false;
   }

   fsClient_ = static_cast<FSClient *>(MEMAllocFromDefaultHeap(sizeof(FSClient)));
   if (!fsClient_)
   {
      util::log("keyboard: FSClient allocation failed");
      return false;
   }
   memset(fsClient_, 0, sizeof(FSClient));

   static bool fsInitialised = false;
   if (!fsInitialised)
   {
      FSInit();
      fsInitialised = true;
   }

   FSStatus status = FSAddClient(fsClient_, FS_ERROR_FLAG_ALL);
   if (status != FS_STATUS_OK)
   {
      util::log("keyboard: FSAddClient failed (%d)", static_cast<int>(status));
      MEMFreeToDefaultHeap(fsClient_);
      fsClient_ = nullptr;
      return false;
   }

   nn::swkbd::CreateArg args;
   args.workMemory  = workMemory_;
   args.regionType  = nn::swkbd::RegionType::USA;
   args.unk_0x08    = 0;
   args.fsClient    = fsClient_;

   if (!nn::swkbd::Create(args))
   {
      util::log("keyboard: nn::swkbd::Create failed");
      FSDelClient(fsClient_, FS_ERROR_FLAG_ALL);
      MEMFreeToDefaultHeap(fsClient_);
      fsClient_ = nullptr;
      return false;
   }

   created_ = true;
   ready_   = true;
   nn::swkbd::MuteAllSound(true);
   util::log("keyboard: ready");
   return true;
}

void Keyboard::shutdown()
{
   if (created_)
   {
      nn::swkbd::Destroy();
      created_ = false;
   }
   if (fsClient_)
   {
      FSDelClient(fsClient_, FS_ERROR_FLAG_ALL);
      MEMFreeToDefaultHeap(fsClient_);
      fsClient_ = nullptr;
   }
   if (workMemory_)
   {
      MEMFreeToDefaultHeap(workMemory_);
      workMemory_ = nullptr;
   }
   ready_  = false;
   status_ = Status::Idle;
}

bool Keyboard::open(const std::string &hint, const std::string &initial, int maxLength)
{
   if (!created_)
      return false;

   utf8ToUtf16(initial, initial_, sizeof(initial_) / sizeof(initial_[0]));
   utf8ToUtf16(hint, hint_, sizeof(hint_) / sizeof(hint_[0]));

   nn::swkbd::AppearArg args;
   args.keyboardArg.configArg.languageType   = nn::swkbd::LanguageType::English;
   args.keyboardArg.configArg.controllerType = nn::swkbd::ControllerType::DrcGamepad;
   args.keyboardArg.configArg.keyboardMode   = nn::swkbd::KeyboardMode::Full;
   args.keyboardArg.configArg.keyboardLayout = nn::swkbd::KeyboardLayout::LanguageDefault;
   args.keyboardArg.configArg.showWordSuggestions = false;
   args.keyboardArg.configArg.disableNewLine = true;

   args.inputFormArg.type                = nn::swkbd::InputFormType::Default;
   args.inputFormArg.initialText         = (initial_[0] != 0) ? initial_ : nullptr;
   args.inputFormArg.hintText            = hint_[0] ? hint_ : nullptr;
   args.inputFormArg.maxTextLength       = maxLength > 0 ? maxLength : -1;
   args.inputFormArg.passwordMode        = nn::swkbd::PasswordMode::Clear;
   args.inputFormArg.higlightInitialText = false;
   args.inputFormArg.showCopyPasteButtons = true;

   text_.clear();

   if (!nn::swkbd::AppearInputForm(args))
   {
      util::log("keyboard: AppearInputForm failed");
      status_ = Status::Idle;
      return false;
   }

   status_ = Status::Pending;
   util::log("keyboard: opened (%s)", hint.c_str());
   return true;
}

void Keyboard::dismiss()
{
   if (!created_ || status_ != Status::Pending)
      return;
   nn::swkbd::DisappearInputForm();
   status_ = Status::Cancelled;
}

void Keyboard::update(const nn::swkbd::ControllerInfo &info)
{
   if (!created_ || status_ != Status::Pending)
      return;

   if (nn::swkbd::IsNeedCalcSubThreadFont())
      nn::swkbd::CalcSubThreadFont();
   if (nn::swkbd::IsNeedCalcSubThreadPredict())
      nn::swkbd::CalcSubThreadPredict();

   nn::swkbd::Calc(info);

   bool ok     = false;
   bool cancel = false;

   if (nn::swkbd::IsDecideOkButton(&ok) || ok)
   {
      text_ = utf16ToUtf8(nn::swkbd::GetInputFormString());
      nn::swkbd::DisappearInputForm();
      status_ = Status::Accepted;
      util::log("keyboard: accepted %u characters", static_cast<unsigned>(text_.size()));
      return;
   }

   if (nn::swkbd::IsDecideCancelButton(&cancel) || cancel)
   {
      nn::swkbd::DisappearInputForm();
      status_ = Status::Cancelled;
      util::log("keyboard: cancelled");
   }
}

bool Keyboard::visible() const
{
   if (!created_)
      return false;
   return nn::swkbd::GetStateInputForm() != nn::swkbd::State::Hidden;
}

void Keyboard::drawTV()
{
   if (created_)
      nn::swkbd::DrawTV();
}

void Keyboard::drawDRC()
{
   if (created_)
      nn::swkbd::DrawDRC();
}
