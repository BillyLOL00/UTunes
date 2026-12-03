// UTunes - logging, file helpers, string/JSON utilities.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <jansson.h>

namespace util
{

// --- logging ------------------------------------------------------------------
void logInit();
void logShutdown();
void log(const char *fmt, ...);

// --- files --------------------------------------------------------------------
bool ensureDir(const std::string &path);
bool fileExists(const std::string &path);
bool readFile(const std::string &path, std::string &out);
bool writeFile(const std::string &path, const std::string &data);

// --- strings ------------------------------------------------------------------
std::string format(const char *fmt, ...);
std::string trim(const std::string &s);
std::string toLower(std::string s);
std::string urlEncode(const std::string &s);
std::string escapeJson(const std::string &s);
std::string formatTime(int64_t ms);          // 3:07 / 1:02:44
std::string ellipsize(const std::string &s, size_t maxChars);
bool startsWith(const std::string &s, const std::string &prefix);
bool contains(const std::string &s, const std::string &needle);
size_t findSub(const std::string &haystack, const std::string &needle, size_t from = 0);

// --- jansson helpers (never throw, tolerate missing keys) ---------------------
std::string jsonStr(json_t *obj, const char *key, const char *def = "");
int64_t jsonInt(json_t *obj, const char *key, int64_t def = 0);
bool jsonBool(json_t *obj, const char *key, bool def = false);
json_t *jsonObj(json_t *obj, const char *key);
json_t *jsonArr(json_t *obj, const char *key);
std::string jsonStrAt(json_t *arr, size_t idx, const char *def = "");

} // namespace util
