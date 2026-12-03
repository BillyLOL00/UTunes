// UTunes - credential persistence (sd:/wiiu/apps/UTunes/auth.json), public
// client_id discovery from SoundCloud's web player assets, token verification.
#pragma once

#include <cstdint>
#include <string>

#include "sc_types.h"

struct StoredAuth
{
   std::string clientId;
   std::string oauthToken;
   std::string username;
   int64_t userId = 0;
};

namespace auth
{

bool load(StoredAuth &out);
bool save(const StoredAuth &data);

// Extracts a 32 char client_id from an arbitrary JS/HTML blob.
bool extractClientId(const std::string &blob, std::string &out);

// Fetches soundcloud.com, walks its JS bundles and returns a public client_id.
bool discoverClientId(std::string &out);

// True when the token is accepted by https://api-v2.soundcloud.com/me.
bool verifyToken(const std::string &clientId, const std::string &token, UserProfile &profile,
                 std::string &err);

} // namespace auth
