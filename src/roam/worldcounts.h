#ifndef ROAM_WORLDCOUNTS_H_
#define ROAM_WORLDCOUNTS_H_

// Players per world: one GET of nfsu2.xyz's /players?rooms= at a time, on its own thread.
// Sends only the room hashes and our User-Agent.

#include <cstdint>
#include <string>
#include <vector>

namespace roam { namespace xyz
{

struct CountsServer
{
    std::string host;
    uint16_t    port = 443;
    bool        secure = true;
    std::string userAgent = "NFSU2VITA";
    uint32_t    timeoutMs = 5000;
};

class WorldCounts
{
public:
    WorldCounts();
    ~WorldCounts();
    // A GET of these rooms' counts; false while one runs.
    bool ask(const CountsServer& server, const std::vector<uint32_t>& rooms);
    // Last answer's number (0 none), rooms asked, counts (-1 missing).
    uint32_t last(std::vector<uint32_t>* rooms, std::vector<int>* counts);
    bool busy();
    // Waits for a GET under way.
    void finish();

private:
    WorldCounts(const WorldCounts&) = delete;
    WorldCounts& operator=(const WorldCounts&) = delete;
    struct Impl;
    Impl* m_impl;
};

// One GET as WorldCounts makes it; false with why set.
bool fetchCounts(const CountsServer& server, const std::vector<uint32_t>& rooms, std::vector<int>* counts, std::string* why);

}}

#endif
