#include "sc_api.h"

#include <cstring>

#include "config.h"
#include "util.h"

namespace
{

Track parseTrack(json_t *o)
{
   Track t;
   if (!o)
      return t;

   t.id            = util::jsonInt(o, "id");
   t.title         = util::jsonStr(o, "title", "Unknown track");
   t.durationMs    = util::jsonInt(o, "duration");
   t.permalinkUrl  = util::jsonStr(o, "permalink_url");
   t.artworkUrl    = util::jsonStr(o, "artwork_url");
   t.streamable    = util::jsonBool(o, "streamable", true);

   json_t *user = util::jsonObj(o, "user");
   if (user)
   {
      t.artist = util::jsonStr(user, "username", "Unknown artist");
      t.userId = util::jsonInt(user, "id");
   }
   if (t.artworkUrl.empty() && user)
      t.artworkUrl = util::jsonStr(user, "avatar_url");

   json_t *media = util::jsonObj(o, "media");
   json_t *transcodings = util::jsonArr(media, "transcodings");
   if (transcodings)
   {
      size_t n = json_array_size(transcodings);
      std::string fallback;
      for (size_t i = 0; i < n; ++i)
      {
         json_t *tc = json_array_get(transcodings, i);
         if (!json_is_object(tc))
            continue;

         std::string preset  = util::jsonStr(tc, "preset");
         std::string protocol = util::jsonStr(tc, "protocol");
         std::string url     = util::jsonStr(tc, "url");
         if (url.empty())
            continue;

         bool isMp3 = preset.find("mp3") != std::string::npos;
         if (!isMp3)
            continue;

         if (protocol == "progressive")
         {
            t.transcodingUrl = url;
            break;
         }
         if (fallback.empty())
            fallback = url;
      }
      if (t.transcodingUrl.empty())
         t.transcodingUrl = fallback;
   }

   return t;
}

Playlist parsePlaylist(json_t *o)
{
   Playlist p;
   if (!o)
      return p;

   p.id           = util::jsonInt(o, "id");
   p.title        = util::jsonStr(o, "title", "Untitled playlist");
   p.artworkUrl   = util::jsonStr(o, "artwork_url");
   p.permalinkUrl = util::jsonStr(o, "permalink_url");
   p.trackCount   = util::jsonInt(o, "track_count");

   json_t *user = util::jsonObj(o, "user");
   if (user)
   {
      p.userId = util::jsonInt(user, "id");
      if (p.artworkUrl.empty())
         p.artworkUrl = util::jsonStr(user, "avatar_url");
   }
   return p;
}

std::string snippet(const std::string &body)
{
   if (body.size() <= 160)
      return body;
   return body.substr(0, 160) + "...";
}

} // namespace

void ScApi::setCredentials(const std::string &clientId, const std::string &oauthToken)
{
   clientId_ = clientId;
   token_    = oauthToken;
}

std::vector<std::string> ScApi::authHeaders() const
{
   std::vector<std::string> headers;
   headers.push_back("Accept: application/json");
   if (!token_.empty())
      headers.push_back("Authorization: OAuth " + token_);
   return headers;
}

HttpResponse ScApi::apiGet(const std::string &path, const std::string &extraQuery) const
{
   std::string url = cfg::kApiBase + path;
   url += (path.find('?') == std::string::npos) ? "?" : "&";
   url += "client_id=" + util::urlEncode(clientId_);
   if (!extraQuery.empty())
      url += "&" + extraQuery;
   return net::get(url, authHeaders());
}

bool ScApi::fetchMe(UserProfile &out, std::string &err) const
{
   HttpResponse res = apiGet("/me");
   if (!res.ok())
   {
      err = util::format("me: HTTP %ld %s", res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = util::format("me: bad JSON (%s)", jerr.text);
      return false;
   }

   out.id          = util::jsonInt(root, "id");
   out.username    = util::jsonStr(root, "username", "soundcloud user");
   out.fullName    = util::jsonStr(root, "full_name");
   out.permalinkUrl = util::jsonStr(root, "permalink_url");
   out.avatarUrl   = util::jsonStr(root, "avatar_url");
   out.city        = util::jsonStr(root, "city");
   out.country     = util::jsonStr(root, "country");
   out.followers   = util::jsonInt(root, "followers_count");
   out.trackCount  = util::jsonInt(root, "track_count");
   out.likeCount   = util::jsonInt(root, "likes_count");
   out.playlistCount = util::jsonInt(root, "playlist_count");

   json_decref(root);
   return true;
}

bool ScApi::parseTrackList(json_t *root, std::vector<Track> &out) const
{
   if (!root)
      return false;

   json_t *collection = util::jsonArr(root, "collection");
   if (!collection)
      return false;

   size_t n = json_array_size(collection);
   for (size_t i = 0; i < n; ++i)
   {
      json_t *item = json_array_get(collection, i);
      if (!json_is_object(item))
         continue;

      // /me/likes wraps each entry, search returns raw tracks
      json_t *trackObj = util::jsonObj(item, "track");
      if (!trackObj)
         trackObj = item;

      Track t = parseTrack(trackObj);
      if (t.id != 0)
         out.push_back(t);
   }
   return true;
}

bool ScApi::fetchLikes(std::vector<Track> &out, std::string &err) const
{
   std::string next = std::string(cfg::kApiBase) + "/me/likes?limit=50&linked_partitioning=1";
   int pages        = 0;

   while (!next.empty() && pages < 6)
   {
      std::string url = next;
      if (url.find("client_id=") == std::string::npos)
      {
         url += (url.find('?') == std::string::npos) ? "?" : "&";
         url += "client_id=" + util::urlEncode(clientId_);
      }

      HttpResponse res = net::get(url, authHeaders());
      if (!res.ok())
      {
         err = util::format("likes: HTTP %ld %s", res.status, res.error.c_str());
         return false;
      }

      json_error_t jerr;
      json_t *root = json_loads(res.body.c_str(), 0, &jerr);
      if (!root)
      {
         err = util::format("likes: bad JSON (%s)", jerr.text);
         return false;
      }

      if (!parseTrackList(root, out))
      {
         json_decref(root);
         err = util::format("likes: unexpected payload %s", snippet(res.body).c_str());
         return false;
      }

      next = util::jsonStr(root, "next_href");
      json_decref(root);
      ++pages;
   }

   for (Track &t : out)
      t.liked = true;

   return true;
}

bool ScApi::fetchPlaylists(std::vector<Playlist> &out, std::string &err) const
{
   HttpResponse res = apiGet("/me/playlists", "limit=50&linked_partitioning=1");
   if (!res.ok())
   {
      err = util::format("playlists: HTTP %ld %s", res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = util::format("playlists: bad JSON (%s)", jerr.text);
      return false;
   }

   json_t *array = json_is_array(root) ? root : util::jsonArr(root, "collection");
   if (!array)
   {
      json_decref(root);
      err = util::format("playlists: unexpected payload %s", snippet(res.body).c_str());
      return false;
   }

   size_t n = json_array_size(array);
   for (size_t i = 0; i < n; ++i)
   {
      json_t *item = json_array_get(array, i);
      if (!json_is_object(item))
         continue;
      Playlist p = parsePlaylist(item);
      if (p.id != 0)
         out.push_back(p);
   }

   json_decref(root);
   return true;
}

bool ScApi::searchTracks(const std::string &query, std::vector<Track> &out,
                         std::string &err) const
{
   HttpResponse res = apiGet("/search/tracks",
                             util::format("q=%s&limit=%d&linked_partitioning=1",
                                          util::urlEncode(query).c_str(), cfg::kSearchLimit));
   if (!res.ok())
   {
      err = util::format("search: HTTP %ld %s", res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = util::format("search: bad JSON (%s)", jerr.text);
      return false;
   }

   json_t *collection = util::jsonArr(root, "collection");
   if (!collection)
   {
      json_decref(root);
      err = util::format("search: unexpected payload %s", snippet(res.body).c_str());
      return false;
   }

   size_t n = json_array_size(collection);
   for (size_t i = 0; i < n; ++i)
   {
      Track t = parseTrack(json_array_get(collection, i));
      if (t.id != 0)
         out.push_back(t);
   }

   json_decref(root);
   return true;
}

bool ScApi::fetchPlaylist(int64_t playlistId, Playlist &out, std::string &err) const
{
   HttpResponse res = apiGet(util::format("/playlists/%lld", static_cast<long long>(playlistId)));
   if (!res.ok())
   {
      err = util::format("playlist %lld: HTTP %ld %s", static_cast<long long>(playlistId),
                         res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = util::format("playlist: bad JSON (%s)", jerr.text);
      return false;
   }

   out = parsePlaylist(root);
   json_decref(root);
   return out.id != 0;
}

bool ScApi::fetchPlaylistTracks(const Playlist &playlist, std::vector<Track> &out,
                                std::string &err) const
{
   HttpResponse res = apiGet(util::format("/playlists/%lld/tracks",
                                          static_cast<long long>(playlist.id)),
                             "limit=100&linked_partitioning=1");
   if (!res.ok())
   {
      err = util::format("playlist tracks: HTTP %ld %s", res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = util::format("playlist tracks: bad JSON (%s)", jerr.text);
      return false;
   }

   json_t *array = json_is_array(root) ? root : util::jsonArr(root, "collection");
   if (!array)
   {
      json_decref(root);
      err = "playlist tracks: unexpected payload";
      return false;
   }

   size_t n = json_array_size(array);
   for (size_t i = 0; i < n; ++i)
   {
      Track t = parseTrack(json_array_get(array, i));
      if (t.id != 0)
         out.push_back(t);
   }

   json_decref(root);
   return true;
}

bool ScApi::resolveStreamUrl(Track &track, std::string &url, std::string &err) const
{
   Track working = track;

   if (working.transcodingUrl.empty())
   {
      HttpResponse detail =
          apiGet(util::format("/tracks/%lld", static_cast<long long>(track.id)));
      if (!detail.ok())
      {
         err = util::format("track %lld: HTTP %ld %s", static_cast<long long>(track.id),
                            detail.status, detail.error.c_str());
         return false;
      }

      json_error_t jerr;
      json_t *root = json_loads(detail.body.c_str(), 0, &jerr);
      if (!root)
      {
         err = "track detail: bad JSON";
         return false;
      }
      working = parseTrack(root);
      json_decref(root);
   }

   if (working.transcodingUrl.empty())
   {
      err = "no progressive MP3 transcoding available";
      return false;
   }

   std::string tcUrl = working.transcodingUrl;
   if (tcUrl.find("client_id=") == std::string::npos)
   {
      tcUrl += (tcUrl.find('?') == std::string::npos) ? "?" : "&";
      tcUrl += "client_id=" + util::urlEncode(clientId_);
   }

   HttpResponse res = net::get(tcUrl, authHeaders());
   if (!res.ok())
   {
      err = util::format("transcoding: HTTP %ld %s", res.status, res.error.c_str());
      return false;
   }

   json_error_t jerr;
   json_t *root = json_loads(res.body.c_str(), 0, &jerr);
   if (!root)
   {
      err = "transcoding: bad JSON";
      return false;
   }

   url = util::jsonStr(root, "url");
   json_decref(root);

   if (url.empty())
   {
      err = "transcoding returned no url";
      return false;
   }

   track.transcodingUrl = working.transcodingUrl;
   return true;
}
