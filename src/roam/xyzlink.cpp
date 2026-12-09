// The nfsu2.xyz switch link (xyzlink.h). The order of things follows the fork's revived_link.cpp and th0mk's page:
// the hello at once after the upgrade, the welcome's address, peers and deltas, a ping every 10 s, the queue's ticket
// and the address's token kept for a reconnect with ?resume, backing off from 250 ms to 5 s.
#include "xyzlink.h"

#include <platform/log.h>
#include <platform/time.h>

#include <cstdio>
#include <cstring>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#else
#include <cstdlib>
#endif

namespace roam { namespace xyz
{

namespace
{

const uint64_t PingMs = 10000;
const uint64_t BackoffMaxMs = 5000;
const size_t   MaxMessage = 1u << 20;

uint64_t nowMs()
{
    return pf::ticksUs() / 1000;
}

void randomBytes(void* out, size_t n)
{
#ifdef __vita__
    uint8_t* p = static_cast<uint8_t*>(out);
    while (n)
    {
        const size_t k = n < 64 ? n : 64;
        if (sceKernelGetRandomNumber(p, k) >= 0)
        {
            p += k;
            n -= k;
        }
    }
#else
    arc4random_buf(out, n);
#endif
}

std::string ipText(uint32_t ip)
{
    char t[16];
    snprintf(t, sizeof(t), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return t;
}

uint32_t ipNumber(const std::string& s, uint32_t fallback)
{
    unsigned a, b, c, d;
    if (sscanf(s.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
        return fallback;
    return a << 24 | b << 16 | c << 8 | d;
}

uint32_t vipOf(const json::Value* v)
{
    if (!v)
        return 0;
    if (v->type == json::Value::Number)
        return uint32_t(int64_t(v->number));
    if (v->type == json::Value::String)
        return ipNumber(v->text, 0);
    return 0;
}

}

std::string helloJson(const Hello& h)
{
    std::string s = "{\"t\":\"hello\",\"name\":" + json::quote(h.name) + ",\"lan\":" + (h.lan ? "1" : "0");
    if (h.udp)
        s += ",\"udp\":" + std::to_string(h.udp);
    if (!h.vip.empty() && !h.token.empty())
        s += ",\"vip\":" + json::quote(h.vip) + ",\"token\":" + json::quote(h.token);
    if (!h.ticket.empty())
        s += ",\"ticket\":" + json::quote(h.ticket);
    if (!h.claim.empty())
        s += ",\"claim\":" + json::quote(h.claim);
    if (h.bundle)
        s += ",\"bundle\":1";
    for (size_t i = 0; i < h.block.size() && i < 32; ++i)
        s += std::string(i ? "," : ",\"block\":[") + json::quote(h.block[i]);
    if (!h.block.empty())
        s += "]";
    return s + "}";
}

Link::Link(const LinkConfig& config, Sink* sink) : m_config(config), m_sink(sink), m_reader(MaxMessage)
{
    m_status.phase = Phase::Connecting;
}

Link::~Link()
{
    m_stream.close();
}

void Link::turn(uint32_t waitMs)
{
    if (m_status.phase == Phase::Removed || m_status.phase == Phase::Off)
    {
        if (waitMs)
            pf::sleepMs(waitMs);
        return;
    }
    if (!m_stream.isOpen())
    {
        const uint64_t now = nowMs();
        if (now < m_nextTry)
        {
            const uint64_t left = m_nextTry - now;
            pf::sleepMs(uint32_t(left < waitMs ? left : waitMs));
            return;
        }
        connect();
        return;
    }
    if (m_opened && (m_lan != m_lanSent || m_udp != m_udpSent))
    {
        std::string m = std::string("{\"t\":\"lan\",\"on\":") + (m_lan ? "1" : "0");
        if (m_lan && m_udp)
            m += ",\"udp\":" + std::to_string(m_udp);
        sendText(m + "}");
        m_lanSent = m_lan;
        m_udpSent = m_udp;
    }
    if (m_opened && nowMs() >= m_nextPing)
        ping();
    if (!m_stream.isOpen())
        return;
    if (m_stream.waitReadable(waitMs))
        receive();
    else if (m_opened && nowMs() - m_lastIn >= m_config.silenceMs)
    {
        char why[64];
        snprintf(why, sizeof(why), "nothing from the server for %.1f s", m_config.silenceMs / 1000.0);
        lost(1006, why);
    }
}

void Link::setAbort(const std::atomic<bool>* quit)
{
    m_quit = quit;
    m_stream.setAbort(quit);
}

void Link::setLan(bool open, uint32_t udp)
{
    m_lan = open;
    m_udp = open ? udp : 0;
}

void Link::connect()
{
    std::string why;
    m_reader.clear();
    m_opened = false;
    if (!m_stream.open(m_config.host.c_str(), m_config.port, m_config.secure, m_config.connectTimeoutMs, why))
    {
        if (!stopped())
            failed(why);
        return;
    }
    uint8_t nonce[16];
    randomBytes(nonce, sizeof(nonce));
    const std::string key = ws::base64(nonce, sizeof(nonce));
    const bool resume = (m_status.vip && !m_token.empty()) || !m_ticket.empty();
    const std::string path = m_config.path + "?queue" + (resume ? "&resume" : "");
    const std::string req = ws::request(m_config.host, path, key, m_config.userAgent);
    if (!m_stream.write(req.data(), req.size()))
    {
        if (!stopped())
            failed("the WebSocket request did not go (" + m_stream.error() + ")");
        m_stream.close();
        return;
    }
    std::string head;
    const uint64_t deadline = nowMs() + m_config.connectTimeoutMs;
    size_t used = 0;
    bool ok = false;
    while (!ws::answer(head, key, &ok, &why, &used))
    {
        if (stopped())
        {
            m_stream.close();
            return;
        }
        if (head.size() > 8192 || nowMs() >= deadline)
        {
            failed("no WebSocket answer from the server");
            return;
        }
        char b[1024];
        const int n = m_stream.read(b, sizeof(b));
        if (n < 0)
        {
            failed("the server closed the connection during the WebSocket handshake (" + m_stream.error() + ")");
            return;
        }
        if (n == 0)
            m_stream.waitReadable(100);
        else
            head.append(b, size_t(n));
    }
    if (!ok)
    {
        failed(why);
        return;
    }
    if (used < head.size())
        m_reader.feed(reinterpret_cast<const uint8_t*>(head.data()) + used, head.size() - used);
    m_opened = true;
    m_lastIn = nowMs();
    Hello h;
    h.name = m_config.name;
    h.claim = m_config.claim;
    h.lan = m_lan;
    h.udp = m_lan ? m_udp : 0;
    if (m_status.vip && !m_token.empty())
    {
        h.vip = ipText(m_status.vip);
        h.token = m_token;
    }
    h.ticket = m_ticket;
    h.block = m_config.block;
    h.bundle = m_config.bundles;
    m_lanSent = m_lan;
    m_udpSent = h.udp;
    if (!sendText(helloJson(h)))
        return;
    m_nextPing = nowMs() + PingMs;
    const size_t blocked = h.block.size() < 32 ? h.block.size() : 32;
    const std::string blocks = blocked ? ", " + std::to_string(blocked) + " player" + (blocked > 1 ? "s" : "") + " blocked" : "";
    pf::logInfo("xyz: connected to %s%s, waiting for an address on the switch%s", m_config.host.c_str(),
                resume ? " (resuming)" : "", blocks.c_str());
    receive();
}

void Link::failed(const std::string& why)
{
    m_stream.close();
    m_opened = false;
    m_status.drop = why;
    ++m_status.failures;
    if (m_status.failures == 1 || m_status.failures % 10 == 0)
        pf::logInfo("xyz: no link to %s (%s); trying again in %u ms (%u attempts)", m_config.host.c_str(), why.c_str(),
                    unsigned(m_backoff), m_status.failures);
    if (m_status.phase == Phase::Online)
        m_sink->offline();
    if (m_status.phase != Phase::Queued)
        m_status.phase = Phase::Connecting;
    m_nextTry = nowMs() + m_backoff;
    m_backoff = m_backoff * 2 > BackoffMaxMs ? BackoffMaxMs : m_backoff * 2;
}

void Link::lost(uint16_t code, const std::string& reason)
{
    const bool wasOnline = m_status.phase == Phase::Online;
    const uint64_t now = nowMs();
    const double onlineS = double(now - m_onlineAt) / 1000.0, quietS = double(now - m_lastIn) / 1000.0;
    m_stream.close();
    m_opened = false;
    m_status.drop = reason;
    m_status.closeCode = code;
    m_status.rttMs = -1;
    if (wasOnline)
        m_sink->offline();
    if (code == CloseKicked || code == CloseBanned || code == CloseRename)
    {
        m_status.phase = Phase::Removed;
        pf::logInfo("xyz: the server's operator %s (%s%s%s): no online play until the game starts again",
                    code == CloseKicked ? "removed this player" : code == CloseBanned ? "banned this player"
                                                                 : "took this player's name away",
                    m_status.removal.c_str(), m_status.removal.empty() ? "" : ", ", reason.c_str());
        return;
    }
    if (code == CloseFull)
        pf::logInfo("xyz: the server is full; trying again until a place frees up");
    else if (wasOnline)
        pf::logInfo("xyz: lost the switch (%u%s%s) after %.1f s online, %.1f s after its last bytes; reconnecting",
                    unsigned(code), reason.empty() ? "" : " ", reason.c_str(), onlineS, quietS);
    else
        pf::logInfo("xyz: the link ended before an address (%u%s%s) %.1f s after the server's last bytes; trying again",
                    unsigned(code), reason.empty() ? "" : " ", reason.c_str(), quietS);
    if (m_status.phase != Phase::Queued)
        m_status.phase = Phase::Connecting;
    m_nextTry = nowMs() + m_backoff;
    m_backoff = m_backoff * 2 > BackoffMaxMs ? BackoffMaxMs : m_backoff * 2;
}

void Link::close(const char* reason)
{
    if (m_stream.isOpen() && m_opened)
    {
        uint8_t payload[2 + 16];
        payload[0] = uint8_t(CloseNormal >> 8);
        payload[1] = uint8_t(CloseNormal & 0xff);
        const size_t n = strlen(reason) < 16 ? strlen(reason) : 16;
        memcpy(payload + 2, reason, n);
        sendLast(ws::CloseOp, payload, 2 + n);
    }
    const bool wasOnline = m_status.phase == Phase::Online;
    m_stream.close();
    m_opened = false;
    m_token.clear();
    m_ticket.clear();
    m_peers.clear();
    m_status.vip = 0;
    if (wasOnline)
        m_sink->offline();
    if (m_status.phase != Phase::Removed)
        m_status.phase = Phase::Off;
}

bool Link::sendFrame(uint8_t opcode, const void* data, size_t size)
{
    if (!m_stream.isOpen())
        return false;
    if (m_maskAt + 4 > sizeof(m_masks))
    {
        randomBytes(m_masks, sizeof(m_masks));
        m_maskAt = 0;
    }
    const uint8_t* mask = m_masks + m_maskAt;
    m_maskAt += 4;
    if (!m_holding)
        m_out.clear();
    ws::frame(m_out, opcode, data, size, mask);
    ++m_traffic.msgsOut;
    m_traffic.bytesOut += size;
    return m_holding || flush();
}

bool Link::flush()
{
    m_holding = false;
    if (m_out.empty() || !m_stream.isOpen())
        return true;
    const bool ok = m_stream.write(m_out.data(), m_out.size());
    m_out.clear();
    if (!ok)
        lost(1006, "the link broke while sending (" + m_stream.error() + ")");
    return ok;
}

// Written once, failure ignored: the link ends anyway.
void Link::sendLast(uint8_t opcode, const void* data, size_t size)
{
    hold();
    if (sendFrame(opcode, data, size) && !m_out.empty())
        m_stream.write(m_out.data(), m_out.size(), 1000);
    m_out.clear();
    m_holding = false;
}

bool Link::sendBinary(const uint8_t* frame, size_t size, unsigned frames)
{
    if (!m_opened || m_status.phase != Phase::Online || !sendFrame(ws::Binary, frame, size))
        return false;
    m_traffic.framesOut += frames;
    m_traffic.bundlesOut += size && frame[0] == Bundle;
    return true;
}

bool Link::sendText(const std::string& json)
{
    return m_opened && sendFrame(ws::Text, json.data(), json.size());
}

void Link::ping()
{
    m_nextPing = nowMs() + PingMs;
    const uint32_t id = ++m_pingId;
    m_pingAt[id % 16].id = id;
    m_pingAt[id % 16].at = nowMs();
    sendText("{\"t\":\"ping\",\"id\":" + std::to_string(id) + "}");
}

void Link::receive()
{
    uint8_t buffer[4096];
    bool ended = false;
    for (int rounds = 0; rounds < 64 && m_stream.isOpen(); ++rounds)
    {
        const int n = m_stream.read(buffer, sizeof(buffer));
        if (n < 0)
            ended = true;
        if (n <= 0)
            break;
        m_lastIn = nowMs();
        m_reader.feed(buffer, size_t(n));
    }
    uint8_t opcode = 0;
    std::vector<uint8_t> payload;
    while (m_stream.isOpen())
    {
        const int r = m_reader.next(&opcode, &payload);
        if (r < 0)
        {
            lost(1009, "a bad or too large message from the server");
            return;
        }
        if (r == 0)
            break;
        message(opcode, payload);
    }
    if (ended && m_stream.isOpen())
        lost(1006, "the server closed the connection: " + m_stream.error());
}

void Link::message(uint8_t opcode, const std::vector<uint8_t>& payload)
{
    switch (opcode)
    {
    case ws::CloseOp:
    {
        const uint16_t code = payload.size() >= 2 ? uint16_t(payload[0] << 8 | payload[1]) : 1005;
        const std::string reason = payload.size() > 2 ? std::string(payload.begin() + 2, payload.end()) : std::string();
        const uint8_t echo[2] = { uint8_t(code >> 8), uint8_t(code) };
        sendLast(ws::CloseOp, echo, 2);
        lost(code, reason);
        return;
    }
    case ws::Ping:
        sendFrame(ws::Pong, payload.data(), payload.size());
        return;
    case ws::Pong:
        return;
    case ws::Text:
        text(reinterpret_cast<const char*>(payload.data()), payload.size());
        return;
    case ws::Binary:
        ++m_traffic.msgsIn;
        m_traffic.bytesIn += payload.size();
        if (!payload.empty() && payload[0] == Bundle && m_status.phase == Phase::Online)
            unbundle(payload);
        else if (payload.size() >= size_t(Header) && m_status.phase == Phase::Online)
        {
            ++m_traffic.framesIn;
            m_sink->frame(payload.data(), payload.size());
        }
        return;
    default:
        return;
    }
}

// A bundle's frames, each as if it came alone.
void Link::unbundle(const std::vector<uint8_t>& b)
{
    ++m_traffic.bundlesIn;
    size_t at = (b.size() >= 4 && (b[1] & BundleStamped)) ? 12 : 4;
    while (at + 4 <= b.size() && m_status.phase == Phase::Online)
    {
        const size_t k = b[at], len = size_t(b[at + 2]) << 8 | b[at + 3], f = at + 4 + 4 * k, end = f + len;
        if (len < size_t(Header) || end > b.size() || b[f] == Bundle)
            return;
        ++m_traffic.framesIn;
        m_sink->frame(b.data() + f, len);
        at = end;
    }
}

void Link::text(const char* p, size_t n)
{
    json::Value m;
    if (!json::parse(p, n, &m) || m.type != json::Value::Object)
        return;
    const std::string t = m.str("t");
    double v = 0;
    if (t == "welcome")
    {
        const uint32_t vip = vipOf(m.get("vip"));
        if (!vip)
            return;
        const bool same = vip == m_status.vip;
        m_status.vip = vip;
        m_status.mask = ipNumber(m.str("mask"), DefaultMask);
        m_token = m.str("token");
        m_ticket.clear();
        m_backoff = 250;
        m_status.failures = 0;
        m_status.queuePos = m_status.queueOf = 0;
        ++m_status.connections;
        m_status.phase = Phase::Online;
        m_onlineAt = nowMs();
        m_bundles = m_config.bundles && m.truthy("bundle");
        pf::logInfo("xyz: on the switch as %s/%d%s%s", ipText(vip).c_str(), __builtin_popcount(m_status.mask),
                    m_status.connections > 1 ? (same ? " (the same address again)" : " (a new address)") : "",
                    m_bundles ? ", bundles both ways" : m_config.bundles ? ", single frames (the switch takes no bundles)" : "");
        m_sink->online(vip, m_status.mask, same);
    }
    else if (t == "queue")
    {
        m_ticket = m.str("ticket");
        double pos = 0, of = 0;
        m.num("pos", &pos);
        m.num("of", &of);
        m_status.queuePos = int(pos);
        m_status.queueOf = int(of);
        m_status.phase = Phase::Queued;
        m_backoff = 250;
        pf::logInfo("xyz: the server is full: in line for a place, %d of %d", int(pos), int(of));
    }
    else if (t == "peers" || t == "delta")
    {
        const json::Value* list = m.get("peers");
        if (!list || list->type != json::Value::Array)
            return;
        std::map<uint32_t, bool> before;
        if (t == "peers")
            before.swap(m_peers);
        else if (const json::Value* gone = m.get("gone"))
            for (const json::Value& g : gone->items)
            {
                const uint32_t vip = vipOf(&g);
                if (vip && m_peers.erase(vip))
                    m_sink->peerGone(vip);
            }
        for (const json::Value& e : list->items)
            if (const uint32_t vip = vipOf(e.get("vip")))
                m_peers[vip] = e.truthy("server");
        for (const auto& b : before)
            if (!m_peers.count(b.first))
                m_sink->peerGone(b.first);
        int players = 0;
        for (const auto& e : m_peers)
            players += !e.second;
        m_status.players = players;
    }
    else if (t == "pong" && m.num("id", &v))
    {
        const uint32_t id = uint32_t(v);
        if (m_pingAt[id % 16].id == id)
            m_status.rttMs = int(nowMs() - m_pingAt[id % 16].at);
    }
    else if (t == "kick" || t == "ban" || t == "rename")
    {
        m_status.removal = m.str("msg");
        m_sink->control(m, std::string(p, n));
    }
    else
        m_sink->control(m, std::string(p, n));
}

}}
