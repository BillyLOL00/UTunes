// UTunes - SoundCloud data model.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Track
{
   int64_t id        = 0;
   std::string title = "Unknown track";
   std::string artist;
   std::string artworkUrl;
   std::string permalinkUrl;
   std::string transcodingUrl; // API endpoint returning the progressive MP3 URL
   int64_t durationMs = 0;
   int64_t userId     = 0;
   bool streamable    = false;
   bool liked         = false;
};

struct Playlist
{
   int64_t id        = 0;
   std::string title = "Untitled playlist";
   std::string artworkUrl;
   std::string permalinkUrl;
   int64_t userId    = 0;
   int64_t trackCount = 0;
   bool liked        = false;
   std::vector<Track> tracks;
};

struct UserProfile
{
   int64_t id        = 0;
   std::string username;
   std::string fullName;
   std::string permalinkUrl;
   std::string avatarUrl;
   std::string city;
   std::string country;
   int64_t followers   = 0;
   int64_t trackCount  = 0;
   int64_t likeCount   = 0;
   int64_t playlistCount = 0;
};
