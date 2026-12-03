// UTunes - SoundCloud API v2 client (jansson based).
#pragma once

#include <string>
#include <vector>

#include <jansson.h>

#include "net.h"
#include "sc_types.h"

class ScApi
{
public:
   void setCredentials(const std::string &clientId, const std::string &oauthToken);

   bool hasClientId() const { return !clientId_.empty(); }
   bool hasToken() const { return !token_.empty(); }
   const std::string &clientId() const { return clientId_; }
   const std::string &token() const { return token_; }

   // Low level: absolute path such as "/me" plus extra query parameters.
   HttpResponse apiGet(const std::string &path, const std::string &extraQuery = "") const;

   bool fetchMe(UserProfile &out, std::string &err) const;
   bool fetchLikes(std::vector<Track> &out, std::string &err) const;
   bool fetchPlaylists(std::vector<Playlist> &out, std::string &err) const;
   bool searchTracks(const std::string &query, std::vector<Track> &out, std::string &err) const;
   bool fetchPlaylistTracks(const Playlist &playlist, std::vector<Track> &out,
                            std::string &err) const;
   bool fetchPlaylist(int64_t playlistId, Playlist &out, std::string &err) const;

   // Turns a track into a progressive MP3 URL by walking its transcodings.
   bool resolveStreamUrl(Track &track, std::string &url, std::string &err) const;

private:
   std::vector<std::string> authHeaders() const;
   bool parseTrackList(json_t *root, std::vector<Track> &out) const;

   std::string clientId_;
   std::string token_;
};
