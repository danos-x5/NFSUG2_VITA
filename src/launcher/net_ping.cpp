// The Online tab's ping: a relay ServerPing datagram and its ServerPong, through BSD sockets (SceNet on the Vita).

#include "net_ping.h"
#include "../roam/relay.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>

namespace ug2 { namespace launcher { namespace net {

namespace
{

int64_t nowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

}

bool parseAddress(const std::string& text, unsigned* ip, unsigned* port)
{
    unsigned a, b, c, d, p = roam::relay::DefaultPort;
    char extra;
    const int got = sscanf(text.c_str(), "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &p, &extra);
    if ((got != 4 && got != 5) || a > 255 || b > 255 || c > 255 || d > 255 || !p || p > 65535)
        return false;
    *ip = a << 24 | b << 16 | c << 8 | d;
    *port = p;
    return true;
}

bool ping(const std::string& address, int timeoutMs, int* ms, std::string* error)
{
    unsigned ip = 0, port = 0;
    if (!parseAddress(address, &ip, &port))
    {
        *error = "the server address " + address + " is not a.b.c.d:port";
        return false;
    }
    const int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0)
    {
        *error = "no socket";
        return false;
    }
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(uint16_t(port));
    to.sin_addr.s_addr = htonl(ip);
    static std::minstd_rand nonces{ unsigned(nowUs()) };
    const uint32_t nonce = uint32_t(nonces()) | 1u;
    uint8_t frame[roam::relay::Header];
    const int64_t start = nowUs();
    bool answered = false;
    if (sendto(sock, frame, size_t(roam::relay::putPing(frame, roam::relay::ServerPing, nonce, 0)), 0,
               reinterpret_cast<const sockaddr*>(&to), sizeof(to)) < 0)
        *error = "sending failed";
    else
    {
        while (nowUs() - start < int64_t(timeoutMs) * 1000)
        {
            uint8_t in[roam::relay::MaxFrame];
            sockaddr_in from;
            socklen_t fromBytes = sizeof(from);
            const ssize_t n = recvfrom(sock, in, sizeof(in), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&from), &fromBytes);
            if (n == roam::relay::Header && in[0] == roam::relay::ServerPong && roam::relay::get32(in + 4) == nonce &&
                from.sin_addr.s_addr == to.sin_addr.s_addr)
            {
                answered = true;
                break;
            }
            if (n < 0)
                usleep(2000);
        }
        if (!answered)
            *error = "no answer";
    }
    *ms = int((nowUs() - start + 500) / 1000);
    close(sock);
    return answered;
}

}}}
