// The /vault exchange over pf::tls::Stream (stream_http.h). The answer's reading is the fork
// unclejahjah/NFSUG2Revived-vita's request() in src/platform/cloud_saves.cpp (MIT, THIRD_PARTY.md), split in two.

#include "stream_http.h"
#include <platform/time.h>
#include <platform/tls.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace ug2 { namespace cloud {

namespace
{

bool header(const std::string& line, const char* name, std::string* value)
{
    const size_t n = strlen(name);
    if (line.size() < n + 1 || strncasecmp(line.c_str(), name, n) != 0 || line[n] != ':')
        return false;
    size_t i = n + 1;
    while (i < line.size() && line[i] == ' ')
        ++i;
    *value = line.substr(i);
    return true;
}

uint64_t nowMs()
{
    return pf::ticksUs() / 1000;
}

}

int parseAnswer(const std::string& raw, bool ended, Response* response)
{
    const size_t end = raw.find("\r\n\r\n");
    if (end == std::string::npos)
        return ended ? -1 : 0;
    Response& r = *response;
    r = Response();
    const size_t bodyAt = end + 4;
    long long length = -1;
    bool chunked = false, first = true;
    size_t pos = 0;
    while (pos < end + 2)
    {
        const size_t eol = raw.find("\r\n", pos);
        const std::string line = raw.substr(pos, eol - pos);
        pos = eol + 2;
        std::string value;
        if (first)
        {
            if (line.compare(0, 5, "HTTP/") != 0 || line.size() < 12)
                return -1;
            r.status = atoi(line.c_str() + 9);
            first = false;
        }
        else if (header(line, "ETag", &value))
            r.etag = value;
        else if (header(line, "Content-Length", &value))
            length = atoll(value.c_str());
        else if (header(line, "Transfer-Encoding", &value))
            chunked = strncasecmp(value.c_str(), "chunked", 7) == 0;
    }
    if (r.status == 304 || r.status == 204 || (r.status >= 100 && r.status < 200))
        length = 0;
    if (chunked)
    {
        Bytes out;
        size_t at = bodyAt;
        for (;;)
        {
            const size_t eol = raw.find("\r\n", at);
            if (eol == std::string::npos)
                return ended ? -1 : 0;
            const size_t n = strtoul(raw.c_str() + at, nullptr, 16);
            if (n == 0)
            {
                r.body = out;
                return 1;
            }
            if (n > MaxBox * 2 || eol + 2 + n + 2 > raw.size())
                return ended ? -1 : 0;
            out.insert(out.end(), raw.begin() + long(eol + 2), raw.begin() + long(eol + 2 + n));
            at = eol + 2 + n + 2;
        }
    }
    const size_t have = raw.size() - bodyAt;
    if (length >= 0)
    {
        if (have < size_t(length))
            return ended ? -1 : 0;
        r.body.assign(raw.begin() + long(bodyAt), raw.begin() + long(bodyAt + size_t(length)));
        return 1;
    }
    if (!ended)
        return 0;
    r.body.assign(raw.begin() + long(bodyAt), raw.end());
    return 1;
}

StreamTransport::StreamTransport(const Server& server, const char* userAgent, uint32_t timeoutMs)
    :   m_server(server), m_userAgent(userAgent), m_timeoutMs(timeoutMs)
{
}

bool StreamTransport::exchange(const char* method, const Headers& headers, const Bytes* body, Response* response,
                               std::string* why)
{
    const uint64_t until = nowMs() + m_timeoutMs;
    pf::tls::Stream stream;
    if (!stream.open(m_server.host.c_str(), m_server.port, m_server.secure, m_timeoutMs, *why))
        return false;
    std::string head = std::string(method) + " /vault HTTP/1.1\r\nHost: " + m_server.host +
                       (m_server.port == (m_server.secure ? 443 : 80) ? std::string() : ":" + std::to_string(m_server.port)) +
                       "\r\nUser-Agent: " + m_userAgent + "\r\nAccept: */*\r\nConnection: close\r\n";
    for (const auto& h : headers)
        head += h.first + ": " + h.second + "\r\n";
    if (body)
        head += "Content-Type: application/octet-stream\r\nContent-Length: " + std::to_string(body->size()) + "\r\n";
    head += "\r\n";
    const bool sent = stream.write(head.data(), head.size(), m_timeoutMs) &&
                      (!body || body->empty() || stream.write(body->data(), body->size(), m_timeoutMs));
    std::fill(head.begin(), head.end(), '\0');
    if (!sent)
    {
        *why = "the request was not sent";
        return false;
    }
    std::string raw;
    char buffer[4096];
    for (;;)
    {
        const uint64_t now = nowMs();
        if (now >= until)
        {
            *why = "no answer in time";
            return false;
        }
        const int n = stream.read(buffer, sizeof(buffer));
        if (n > 0)
            raw.append(buffer, size_t(n));
        if (raw.size() > MaxBox * 2 + 65536)
        {
            *why = "the answer is too large";
            return false;
        }
        const int whole = parseAnswer(raw, n < 0, response);
        if (whole > 0)
            return true;
        if (whole < 0)
        {
            *why = "a broken answer";
            return false;
        }
        if (n == 0)
            stream.waitReadable(uint32_t(std::min<uint64_t>(until - now, 500)));
    }
}

}}
