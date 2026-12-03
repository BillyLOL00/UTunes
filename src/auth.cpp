#include "auth.h"

#include <cctype>
#include <vector>

#include "config.h"
#include "net.h"
#include "sc_api.h"
#include "util.h"

namespace auth
{

namespace
{

bool isIdChar(char c)
{
   return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

// Collects candidate script URLs from the soundcloud.com landing page.
std::vector<std::string> collectBundles(const std::string &html)
{
   std::vector<std::string> out;
   const std::string needle = "https://a-v2.sndcdn.com/assets/";

   size_t pos = 0;
   while ((pos = html.find(needle, pos)) != std::string::npos)
   {
      size_t end = pos;
      while (end < html.size() && html[end] != '"' && html[end] != '\'' && html[end] != ' ' &&
             html[end] != '\\' && html[end] != '\n')
         ++end;

      std::string url = html.substr(pos, end - pos);
      if (url.size() > needle.size() && url.find(".js") != std::string::npos)
      {
         bool dup = false;
         for (const std::string &existing : out)
         {
            if (existing == url)
            {
               dup = true;
               break;
            }
         }
         if (!dup)
            out.push_back(url);
      }
      pos = end;
   }
   return out;
}

} // namespace

bool load(StoredAuth &out)
{
   out = StoredAuth{};

   std::string text;
   if (!util::fileExists(cfg::kAuthFile) || !util::readFile(cfg::kAuthFile, text) || text.empty())
      return false;

   json_error_t jerr;
   json_t *root = json_loads(text.c_str(), 0, &jerr);
   if (!root)
   {
      util::log("auth: %s is not valid JSON (%s)", cfg::kAuthFile, jerr.text);
      return false;
   }

   out.clientId   = util::jsonStr(root, "client_id");
   out.oauthToken = util::jsonStr(root, "oauth_token");
   out.username   = util::jsonStr(root, "username");
   out.userId     = util::jsonInt(root, "user_id");
   json_decref(root);

   util::log("auth: loaded credentials (client_id %s, token %s)", out.clientId.empty() ? "no" : "yes",
             out.oauthToken.empty() ? "no" : "yes");
   return true;
}

bool save(const StoredAuth &data)
{
   if (!util::ensureDir(cfg::kAppDir))
   {
      util::log("auth: cannot create %s", cfg::kAppDir);
      return false;
   }

   std::string json = "{\n";
   json += "  \"client_id\": \"" + util::escapeJson(data.clientId) + "\",\n";
   json += "  \"oauth_token\": \"" + util::escapeJson(data.oauthToken) + "\",\n";
   json += "  \"username\": \"" + util::escapeJson(data.username) + "\",\n";
   json += "  \"user_id\": " + util::format("%lld", static_cast<long long>(data.userId)) + ",\n";
   json += "  \"api_base\": \"" + std::string(cfg::kApiBase) + "\"\n";
   json += "}\n";

   if (!util::writeFile(cfg::kAuthFile, json))
   {
      util::log("auth: failed writing %s", cfg::kAuthFile);
      return false;
   }

   util::log("auth: credentials saved to %s", cfg::kAuthFile);
   return true;
}

bool extractClientId(const std::string &blob, std::string &out)
{
   size_t pos = 0;
   while ((pos = blob.find("client_id", pos)) != std::string::npos)
   {
      size_t i = pos + 9;

      // skip separators: "client_id":"...", client_id=..., client_id: '...'
      int guard = 0;
      while (i < blob.size() && !isIdChar(blob[i]) && guard < 8)
      {
         ++i;
         ++guard;
      }

      size_t start = i;
      while (i < blob.size() && isIdChar(blob[i]))
         ++i;

      size_t len = i - start;
      if (len >= 32)
      {
         out = blob.substr(start, 32);
         return true;
      }
      pos = i;
   }
   return false;
}

bool discoverClientId(std::string &out)
{
   std::string html;
   HttpResponse page = net::get(std::string(cfg::kWebBase) + "/");
   if (page.ok())
      html = page.body;

   if (html.empty())
   {
      util::log("auth: soundcloud.com unreachable (%s)", page.error.c_str());
      return false;
   }

   if (extractClientId(html, out))
   {
      util::log("auth: client_id found inline");
      return true;
   }

   std::vector<std::string> bundles = collectBundles(html);
   util::log("auth: scanning %u web player bundles", static_cast<unsigned>(bundles.size()));

   for (const std::string &url : bundles)
   {
      HttpResponse js = net::get(url);
      if (!js.ok() || js.body.empty())
         continue;

      if (extractClientId(js.body, out))
      {
         util::log("auth: client_id recovered from %s", url.c_str());
         return true;
      }
   }

   // The mobile API sometimes exposes it through the player config endpoint.
   HttpResponse cfg = net::get(std::string(cfg::kApiBase) + "/guide");
   if (cfg.ok() && extractClientId(cfg.body, out))
   {
      util::log("auth: client_id recovered from api guide");
      return true;
   }

   util::log("auth: no client_id found");
   return false;
}

bool verifyToken(const std::string &clientId, const std::string &token, UserProfile &profile,
                 std::string &err)
{
   ScApi api;
   api.setCredentials(clientId, token);
   return api.fetchMe(profile, err);
}

} // namespace auth
