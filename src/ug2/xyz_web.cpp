// nfsu2.xyz's web server address (xyz_web.h).

#include "xyz_web.h"
#include <cctype>
#include <cstdlib>

namespace ug2 { namespace xyzweb {

bool parseServer(const std::string& text, Server* server)
{
    std::string rest = text.empty() ? std::string(DefaultServer) : text;
    server->secure = true;
    if (rest.compare(0, 8, "https://") == 0)
        rest = rest.substr(8);
    else if (rest.compare(0, 7, "http://") == 0)
    {
        rest = rest.substr(7);
        server->secure = false;
    }
    while (!rest.empty() && rest.back() == '/')
        rest.pop_back();
    server->port = server->secure ? 443 : 80;
    const size_t colon = rest.find(':');
    if (colon != std::string::npos)
    {
        const long port = strtol(rest.c_str() + colon + 1, nullptr, 10);
        if (port <= 0 || port > 65535)
            return false;
        server->port = uint16_t(port);
        rest = rest.substr(0, colon);
    }
    for (char c : rest)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-')
            return false;
    server->host = rest;
    return !rest.empty();
}

std::string baseUrl(const Server& server)
{
    const bool usual = server.port == (server.secure ? 443 : 80);
    return std::string(server.secure ? "https://" : "http://") + server.host +
           (usual ? std::string() : ":" + std::to_string(server.port));
}

}}
