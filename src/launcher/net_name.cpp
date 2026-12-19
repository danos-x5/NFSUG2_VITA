// The launcher's name claim, through BSD sockets (SceNet on the Vita).

#include "net_name.h"
#include "net_ping.h"
#include "../roam/relay.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstring>

namespace ug2 { namespace launcher { namespace net {

namespace relay = roam::relay;

namespace
{

const int64_t ResendMs = 500;

int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

Claim claimOf(uint8_t result)
{
    return result == relay::NameOk ? Claim::Yours : result == relay::NameIsTaken ? Claim::Taken
           : result == relay::NameNotAllowed ? Claim::NotAllowed : Claim::Limited;
}

int prove(uint8_t* out, const relay::ChallengeMsg& c, const uint8_t* request, const identity::Identity& identity)
{
    relay::ProveMsg m;
    m.c = c;
    m.request = request;
    m.size = relay::NameClaimBytes;
    uint8_t text[relay::ProofTextMax];
    const int n = relay::proofText(text, c, request, m.size);
    identity::sign(identity.seed, text, size_t(n), m.signature, m.key);
    return relay::putProve(out, m);
}

}

Claim claimName(const std::string& address, const identity::Identity& identity, const std::string& name, int timeoutMs)
{
    unsigned ip = 0, port = 0;
    const int sock = parseAddress(address, &ip, &port) ? socket(AF_INET, SOCK_DGRAM, 0) : -1;
    if (sock < 0)
        return Claim::NoAnswer;
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(uint16_t(port));
    to.sin_addr.s_addr = htonl(ip);
    uint32_t nonce = 0;
    identity::systemRandom(&nonce, sizeof(nonce));
    uint8_t request[relay::NameClaimBytes], proof[relay::ProveMax];
    relay::putNameClaim(request, nonce, name.c_str());
    int proved = 0;
    Claim result = Claim::NoAnswer;
    bool done = false;
    auto send = [&](const uint8_t* data, int size) {
        sendto(sock, data, size_t(size), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    };
    const int64_t start = nowMs();
    int64_t next = start;
    while (!done && nowMs() - start < timeoutMs)
    {
        if (nowMs() >= next)
        {
            if (proved)
                send(proof, proved);
            else
                send(request, relay::NameClaimBytes);
            next += ResendMs;
        }
        uint8_t in[relay::MaxFrame];
        sockaddr_in from;
        socklen_t fromBytes = sizeof(from);
        const ssize_t n = recvfrom(sock, in, sizeof(in), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&from), &fromBytes);
        if (n < 0)
        {
            usleep(2000);
            continue;
        }
        if (from.sin_addr.s_addr != to.sin_addr.s_addr || from.sin_port != to.sin_port)
            continue;
        relay::ChallengeMsg c;
        if (!proved && relay::getChallenge(in, int(n), &c) && c.nonce == nonce)
        {
            proved = prove(proof, c, request, identity);
            send(proof, proved);
            next = nowMs() + ResendMs;
        }
        else if (proved && n == relay::Header && in[0] == relay::NameAnswer && relay::get32(in + 4) == nonce)
        {
            result = claimOf(in[8]);
            done = true;
        }
    }
    close(sock);
    return result;
}

}}}
