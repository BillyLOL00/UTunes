#include "net.h"

#include <cstring>

#include <curl/curl.h>

#include "config.h"
#include "util.h"

namespace net
{

namespace
{

bool g_ready     = false;
bool g_verifying = false;

size_t bodySink(char *ptr, size_t size, size_t nmemb, void *user)
{
   auto *out = static_cast<std::string *>(user);
   size_t total = size * nmemb;
   out->append(ptr, total);
   return total;
}

struct StreamCtx
{
   WriteSink sink = nullptr;
   void *user     = nullptr;
   const std::atomic<bool> *abortFlag = nullptr;
   bool aborted   = false;
};

size_t streamSink(char *ptr, size_t size, size_t nmemb, void *user)
{
   auto *ctx = static_cast<StreamCtx *>(user);
   if (ctx->abortFlag && ctx->abortFlag->load())
   {
      ctx->aborted = true;
      return 0; // returning != nmemb cancels the transfer
   }
   size_t total = size * nmemb;
   size_t accepted = ctx->sink ? ctx->sink(ctx->user, ptr, total) : total;
   if (accepted != total)
   {
      ctx->aborted = true;
      return 0;
   }
   return total;
}

int progressCb(void *clientp, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
   auto *ctx = static_cast<StreamCtx *>(clientp);
   if (ctx->abortFlag && ctx->abortFlag->load())
   {
      ctx->aborted = true;
      return 1;
   }
   return 0;
}

void applyCommon(CURL *curl, const std::vector<std::string> &headers, struct curl_slist *&list)
{
   curl_easy_setopt(curl, CURLOPT_USERAGENT, cfg::kUserAgent);
   curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
   curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
   curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, static_cast<long>(cfg::kHttpTimeoutS));
   curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
   curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
   curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, g_verifying ? 1L : 0L);
   curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, g_verifying ? 2L : 0L);
   curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

   if (g_verifying)
      curl_easy_setopt(curl, CURLOPT_CAINFO, cfg::kCaBundle);

   list = nullptr;
   for (const std::string &h : headers)
      list = curl_slist_append(list, h.c_str());
   if (list)
      curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
}

std::string describe(CURLcode code)
{
   if (code == CURLE_OK)
      return "";
   return curl_easy_strerror(code);
}

} // namespace

bool init()
{
   if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
   {
      util::log("net: curl_global_init failed");
      return false;
   }

   std::string ca;
   g_verifying = util::fileExists(cfg::kCaBundle) && util::readFile(cfg::kCaBundle, ca) &&
                 ca.find("BEGIN CERTIFICATE") != std::string::npos;

   if (g_verifying)
      util::log("net: TLS verification enabled with %s", cfg::kCaBundle);
   else
      util::log("net: WARNING ca-bundle.crt missing or empty, TLS verification disabled");

   g_ready = true;
   return true;
}

void shutdown()
{
   if (!g_ready)
      return;
   curl_global_cleanup();
   g_ready = false;
}

bool verifying()
{
   return g_verifying;
}

HttpResponse get(const std::string &url, const std::vector<std::string> &headers)
{
   HttpResponse res;

   CURL *curl = curl_easy_init();
   if (!curl)
   {
      res.error = "curl_easy_init failed";
      return res;
   }

   struct curl_slist *list = nullptr;
   applyCommon(curl, headers, list);
   curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
   curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
   curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, bodySink);
   curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
   curl_easy_setopt(curl, CURLOPT_TIMEOUT, static_cast<long>(cfg::kHttpTimeoutS));

   CURLcode code = curl_easy_perform(curl);
   if (code == CURLE_OK)
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &res.status);
   else
      res.error = describe(code);

   if (list)
      curl_slist_free_all(list);
   curl_easy_cleanup(curl);

   if (!res.error.empty())
      util::log("net: GET %s -> %s", url.c_str(), res.error.c_str());
   else
      util::log("net: GET %s -> %ld (%u bytes)", url.c_str(), res.status,
                static_cast<unsigned>(res.body.size()));

   return res;
}

HttpResponse post(const std::string &url, const std::string &body,
                  const std::vector<std::string> &headers)
{
   HttpResponse res;

   CURL *curl = curl_easy_init();
   if (!curl)
   {
      res.error = "curl_easy_init failed";
      return res;
   }

   struct curl_slist *list = nullptr;
   applyCommon(curl, headers, list);
   curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
   curl_easy_setopt(curl, CURLOPT_POST, 1L);
   curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
   curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
   curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, bodySink);
   curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
   curl_easy_setopt(curl, CURLOPT_TIMEOUT, static_cast<long>(cfg::kHttpTimeoutS));

   CURLcode code = curl_easy_perform(curl);
   if (code == CURLE_OK)
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &res.status);
   else
      res.error = describe(code);

   if (list)
      curl_slist_free_all(list);
   curl_easy_cleanup(curl);
   return res;
}

HttpResponse stream(const std::string &url, WriteSink sink, void *user,
                    const std::atomic<bool> *abortFlag,
                    const std::vector<std::string> &headers)
{
   HttpResponse res;
   StreamCtx ctx;
   ctx.sink      = sink;
   ctx.user      = user;
   ctx.abortFlag = abortFlag;

   CURL *curl = curl_easy_init();
   if (!curl)
   {
      res.error = "curl_easy_init failed";
      return res;
   }

   struct curl_slist *list = nullptr;
   applyCommon(curl, headers, list);
   curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
   curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
   curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, streamSink);
   curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
   curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progressCb);
   curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
   curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
   curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 64L * 1024L);
   curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);

   CURLcode code = curl_easy_perform(curl);
   if (code == CURLE_OK)
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &res.status);
   else if (ctx.aborted)
      res.error = "aborted";
   else
      res.error = describe(code);

   if (list)
      curl_slist_free_all(list);
   curl_easy_cleanup(curl);

   return res;
}

} // namespace net
