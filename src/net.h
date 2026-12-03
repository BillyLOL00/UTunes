// UTunes - libcurl + mbedTLS HTTPS layer with a bundled root CA store.
#pragma once

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

struct HttpResponse
{
   long status = 0;
   std::string body;
   std::string error;

   bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

namespace net
{

// Returns true when the CA bundle was found and verification is enabled.
bool init();
void shutdown();
bool verifying();

HttpResponse get(const std::string &url, const std::vector<std::string> &headers = {});
HttpResponse post(const std::string &url, const std::string &body,
                  const std::vector<std::string> &headers = {});

// Chunked consumer for audio streaming: return the number of bytes accepted,
// or anything else to abort the transfer.
using WriteSink = size_t (*)(void *user, const char *data, size_t len);

// `abortFlag` is polled while the transfer runs and cancels it when set.
HttpResponse stream(const std::string &url, WriteSink sink, void *user,
                    const std::atomic<bool> *abortFlag,
                    const std::vector<std::string> &headers = {});

} // namespace net
