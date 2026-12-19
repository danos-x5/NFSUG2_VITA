#ifndef LAUNCHER_NET_H_
#define LAUNCHER_NET_H_

// HTTP(S) transfers with libcurl for the Mods tab and the updater; TLS peer and host are verified against a CA file.

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace launcher { namespace net {

const int MaxRedirects = 5;

// Network modules and Wi-Fi; plainHttp allows http:// (host tests only).
bool start(const char* caFile, bool plainHttp, std::string* error);
void stop();

enum class Result { Ok, Failed, Cancelled };

// Appends up to limit bytes; *done is base plus offset.
Result download(const std::string& url, const std::string& path, uint64_t* have, uint64_t limit,
                const std::atomic<bool>* abort, uint64_t base, std::atomic<uint64_t>* done, std::string* error);

// A page into memory, at most limit bytes, within timeoutMs.
Result fetch(const std::string& url, size_t limit, const std::atomic<bool>* abort, std::string* text,
             std::string* error, long timeoutMs = 60000);
// One GET with a bearer token when given: no redirects; *status 0 without an answer.
Result ask(const std::string& url, const std::string& bearer, size_t limit, long timeoutMs, long* status,
           std::string* text, std::string* error);
// Any method and status, no redirects; *status 0 without an answer.
Result exchange(const std::string& url, const char* method, const std::vector<std::string>& headers,
                const std::vector<uint8_t>* body, size_t limit, long timeoutMs, const std::atomic<bool>* abort,
                long* status, std::string* etag, std::string* text, std::string* error);

}}}

#endif
