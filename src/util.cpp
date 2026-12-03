#include "util.h"

#include "config.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#include <coreinit/debug.h>

namespace util
{

namespace
{
FILE *g_logFile = nullptr;
bool g_logReady = false;
} // namespace

void logInit()
{
   ensureDir(cfg::kAppDir);
   g_logFile  = fopen(cfg::kLogFile, "w");
   g_logReady = (g_logFile != nullptr);
   log("UTunes starting up");
}

void logShutdown()
{
   if (g_logFile)
   {
      fflush(g_logFile);
      fclose(g_logFile);
      g_logFile = nullptr;
   }
   g_logReady = false;
}

void log(const char *fmt, ...)
{
   char buf[1024];
   va_list args;
   va_start(args, fmt);
   vsnprintf(buf, sizeof(buf), fmt, args);
   va_end(args);

   OSReport("[UTunes] %s\n", buf);
   if (g_logReady && g_logFile)
   {
      fputs(buf, g_logFile);
      fputc('\n', g_logFile);
      fflush(g_logFile);
   }
}

bool ensureDir(const std::string &path)
{
   if (path.empty())
      return false;

   std::string partial;
   size_t pos = 0;
   // keep a leading device specifier such as "sd:" intact
   size_t colon = path.find(':');
   if (colon != std::string::npos)
   {
      partial = path.substr(0, colon + 1);
      pos     = colon + 1;
   }

   while (pos <= path.size())
   {
      size_t slash = path.find('/', pos);
      if (slash == std::string::npos)
         slash = path.size();

      if (slash > pos)
      {
         partial += "/";
         partial += path.substr(pos, slash - pos);
         if (mkdir(partial.c_str(), 0777) != 0)
         {
            struct stat st;
            if (stat(partial.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
               return false;
         }
      }
      if (slash == path.size())
         break;
      pos = slash + 1;
   }
   return true;
}

bool fileExists(const std::string &path)
{
   struct stat st;
   return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool readFile(const std::string &path, std::string &out)
{
   FILE *f = fopen(path.c_str(), "rb");
   if (!f)
      return false;

   out.clear();
   char buf[4096];
   size_t n;
   while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
      out.append(buf, n);
   fclose(f);
   return true;
}

bool writeFile(const std::string &path, const std::string &data)
{
   FILE *f = fopen(path.c_str(), "wb");
   if (!f)
      return false;
   size_t written = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
   fflush(f);
   fclose(f);
   return written == data.size();
}

std::string format(const char *fmt, ...)
{
   char buf[2048];
   va_list args;
   va_start(args, fmt);
   vsnprintf(buf, sizeof(buf), fmt, args);
   va_end(args);
   return std::string(buf);
}

std::string trim(const std::string &s)
{
   size_t a = 0;
   size_t b = s.size();
   while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
      a++;
   while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
      b--;
   return s.substr(a, b - a);
}

std::string toLower(std::string s)
{
   for (char &c : s)
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
   return s;
}

std::string urlEncode(const std::string &s)
{
   static const char *hex = "0123456789ABCDEF";
   std::string out;
   out.reserve(s.size() * 3);
   for (unsigned char c : s)
   {
      if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
         out.push_back(static_cast<char>(c));
      else
      {
         out.push_back('%');
         out.push_back(hex[c >> 4]);
         out.push_back(hex[c & 0x0F]);
      }
   }
   return out;
}

std::string escapeJson(const std::string &s)
{
   std::string out;
   out.reserve(s.size() + 8);
   for (char c : s)
   {
      switch (c)
      {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
         if (static_cast<unsigned char>(c) < 0x20)
            out += format("\\u%04x", static_cast<unsigned char>(c));
         else
            out.push_back(c);
      }
   }
   return out;
}

std::string formatTime(int64_t ms)
{
   if (ms < 0)
      ms = 0;
   int64_t total = ms / 1000;
   int64_t hours = total / 3600;
   int64_t mins  = (total % 3600) / 60;
   int64_t secs  = total % 60;
   if (hours > 0)
      return format("%lld:%02lld:%02lld", static_cast<long long>(hours),
                    static_cast<long long>(mins), static_cast<long long>(secs));
   return format("%lld:%02lld", static_cast<long long>(mins), static_cast<long long>(secs));
}

std::string ellipsize(const std::string &s, size_t maxChars)
{
   if (s.size() <= maxChars)
      return s;
   if (maxChars < 2)
      return s.substr(0, maxChars);
   return s.substr(0, maxChars - 3) + "...";
}

bool startsWith(const std::string &s, const std::string &prefix)
{
   return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool contains(const std::string &s, const std::string &needle)
{
   return s.find(needle) != std::string::npos;
}

size_t findSub(const std::string &haystack, const std::string &needle, size_t from)
{
   return haystack.find(needle, from);
}

std::string jsonStr(json_t *obj, const char *key, const char *def)
{
   if (!obj)
      return def;
   json_t *v = json_object_get(obj, key);
   if (!json_is_string(v))
      return def;
   return json_string_value(v);
}

int64_t jsonInt(json_t *obj, const char *key, int64_t def)
{
   if (!obj)
      return def;
   json_t *v = json_object_get(obj, key);
   if (json_is_integer(v))
      return json_integer_value(v);
   if (json_is_real(v))
      return static_cast<int64_t>(json_real_value(v));
   return def;
}

bool jsonBool(json_t *obj, const char *key, bool def)
{
   if (!obj)
      return def;
   json_t *v = json_object_get(obj, key);
   if (json_is_boolean(v))
      return json_is_true(v);
   return def;
}

json_t *jsonObj(json_t *obj, const char *key)
{
   if (!obj)
      return nullptr;
   json_t *v = json_object_get(obj, key);
   return json_is_object(v) ? v : nullptr;
}

json_t *jsonArr(json_t *obj, const char *key)
{
   if (!obj)
      return nullptr;
   json_t *v = json_object_get(obj, key);
   return json_is_array(v) ? v : nullptr;
}

std::string jsonStrAt(json_t *arr, size_t idx, const char *def)
{
   if (!arr || !json_is_array(arr) || idx >= json_array_size(arr))
      return def;
   json_t *v = json_array_get(arr, idx);
   if (!json_is_string(v))
      return def;
   return json_string_value(v);
}

} // namespace util
