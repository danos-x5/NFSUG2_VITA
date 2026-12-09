#ifndef CLOUD_STREAM_HTTP_H_
#define CLOUD_STREAM_HTTP_H_

// The /vault exchange over pf::tls::Stream, the game's TLS: one request a connection.

#include "vault.h"

namespace ug2 { namespace cloud {

class StreamTransport : public Transport
{
public:
    StreamTransport(const Server& server, const char* userAgent, uint32_t timeoutMs = 30000);
    bool exchange(const char* method, const Headers& headers, const Bytes* body, Response* response,
                  std::string* why) override;

private:
    const Server m_server;
    const std::string m_userAgent;
    const uint32_t m_timeoutMs;
};

// An answer so far: 1 whole, 0 not yet, -1 broken.
int parseAnswer(const std::string& raw, bool ended, Response* response);

}}

#endif
