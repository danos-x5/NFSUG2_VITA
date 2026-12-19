#ifndef UG2_XYZ_WEB_H_
#define UG2_XYZ_WEB_H_

// nfsu2.xyz's web server address (cloud_saves_server): the launcher's name checks, and cloud saves where built.

#include <cstdint>
#include <string>

namespace ug2 { namespace xyzweb {

const char DefaultServer[] = "nfsu2.xyz";
const char ServerKey[] = "cloud_saves_server";

struct Server
{
    std::string host;
    uint16_t port = 443;
    bool secure = true;
};
// "host[:port]", "https://..." or "http://..." (a local test server).
bool parseServer(const std::string& text, Server* server);
// "https://host" with any port not the usual.
std::string baseUrl(const Server& server);

}}

#endif
