// Vita races' link to our server: online-menu's relay client (UDP, the TCP link for LAN streams) beside nfsu2.xyz,
// with the virtual LAN's switch frames turned into the relay's.
#include "vitanet.h"

#include "menulink.h"
#include "username.h"
#include "vlan.h"
#include "xyzwire.h"
#include "../updater/monocypher/monocypher-ed25519.h"
#include "../updater/monocypher/monocypher.h"

#include <platform/cores.h>
#include <platform/log.h>
#include <platform/sync.h>
#include <platform/time.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#define VITANET_RANDOM(out, bytes) sceKernelGetRandomNumber(out, bytes)
#else
#include <cstdlib>
#define VITANET_RANDOM(out, bytes) (arc4random_buf(out, bytes), 0)
#endif

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif

namespace roam
{

namespace wn = win32::net;

namespace
{

const int64_t JoinEveryUs  = 1000000;
const int     JoinTries    = 10;
const int64_t SilentUs     = 15000000;     // the server has said nothing for this long: join again
const int64_t TickEveryUs  = 10000;
const int     PollUs       = 10000;
const int     ReceiveBytes = 32 * 1024;
const int64_t KeepaliveUs  = 2000000;
const int64_t LinkRetryUs  = 2000000;
const int64_t RetryUs      = 30000000;     // after Failed, joins start again
const size_t  LinkQueueMax = 4u << 20;
const int     NameTries    = 8;

int64_t nowUs()
{
    return int64_t(pf::ticksUs());
}

uint32_t random32()
{
    uint32_t v = 0;
    while (!v)
        if (VITANET_RANDOM(&v, sizeof(v)) < 0)
            v = 0;
    return v;
}

void randomBytes(void* out, size_t bytes)
{
    while (VITANET_RANDOM(out, bytes) < 0)
        pf::sleepMs(1);
}

int threadMask()
{
#ifdef __vita__
    return pf::Thread::Cpu0 << pf::cores::roamCore(NFSU_ROAM_CORE);
#else
    return pf::Thread::CpuDefault;
#endif
}

// Stream ops: the switch's (xyzwire.h) and the relay's (relay.h).
uint8_t relayOp(uint8_t xyzOp)
{
    switch (xyzOp)
    {
    case xyz::Syn: return relay::Syn;
    case xyz::SynAck: return relay::SynAck;
    case xyz::Rst: return relay::Rst;
    case xyz::Data: return relay::Data;
    case xyz::Fin: return relay::Fin;
    default: return 0;
    }
}

uint8_t xyzOp(uint8_t relayOp)
{
    switch (relayOp)
    {
    case relay::Syn: return xyz::Syn;
    case relay::SynAck: return xyz::SynAck;
    case relay::Rst: return xyz::Rst;
    case relay::Data: return xyz::Data;
    case relay::Fin: return xyz::Fin;
    default: return 0;
    }
}

}

struct VitaNet::Run : VirtualLan::Link
{
    Run() : sendMutex("vitanet_tx"), mutex("vitanet") {}

    enum class LinkState { Off, Connecting, Binding, Bound };
    pf::Mutex          sendMutex;
    int                tcp = -1;
    LinkState          linkState = LinkState::Off;
    std::vector<uint8_t> tx, rx;
    int64_t            linkRetry = 0, nextKeepalive = 0, nextLinkKeepalive = 0;
    std::atomic<uint32_t> liveToken{0};
    std::atomic<bool>  linkBound{false};
    std::atomic<uint64_t> lanDropped{0};
    uint8_t            serverCaps = 0;
    uint32_t           modesLobby = 0;
    uint8_t            modes = 0;
    char               roomKey[relay::RoomNameMax + 1] = {};
    uint32_t           welcomes = 0;

    // The virtual LAN's switch frames, as relay frames: LAN UDP and port unreachable.
    void datagram(const uint8_t* frame, int size) override
    {
        xyz::Head h;
        if (!xyz::getHead(frame, size, &h) || size < xyz::Header + xyz::LanHeader || h.kind != xyz::LanUdp)
        {
            ++lanDropped;
            return;
        }
        xyz::Lan l;
        xyz::getLan(frame + xyz::Header, &l);
        const int n = size - xyz::Header - xyz::LanHeader;
        if (n > relay::MaxPayload)
        {
            ++lanDropped;
            return;
        }
        uint8_t f[relay::MaxFrame];
        relay::UdpHeader u;
        u.addr = liveToken.load();
        u.dst = h.dst;
        u.srcPort = h.srcPort;
        u.dstPort = h.dstPort;
        if (l.op == xyz::UdpUnreach)
        {
            relay::putIcmp(f, u);
            backend->send(sock, f, relay::Header, &cfg.server);
            return;
        }
        relay::putLanUdp(f, u);
        memcpy(f + relay::Header, frame + xyz::Header + xyz::LanHeader, size_t(n));
        backend->send(sock, f, relay::Header + n, &cfg.server);
    }

    // A stream's switch frame as relay stream frames of StreamChunk bytes at most.
    bool stream(const uint8_t* frame, int size) override
    {
        xyz::Head h;
        if (!xyz::getHead(frame, size, &h) || size < xyz::Header + xyz::LanHeader || h.kind != xyz::LanTcp)
            return false;
        xyz::Lan l;
        xyz::getLan(frame + xyz::Header, &l);
        const uint8_t op = relayOp(l.op);
        if (!op)
            return true;
        const uint8_t* data = frame + xyz::Header + xyz::LanHeader;
        const int n = size - xyz::Header - xyz::LanHeader;
        pf::LockGuard guard(sendMutex);
        if (!linkBound.load() || tx.size() + size_t(n) + 64 > LinkQueueMax)
            return false;
        relay::StreamHeader s;
        s.op = op;
        s.dst = h.dst;
        s.srcPort = h.srcPort;
        s.dstPort = h.dstPort;
        s.cid = l.conn;
        int off = 0;
        do
        {
            const int k = std::min(n - off, relay::StreamChunk);
            uint8_t f[relay::StreamFrameMax];
            relay::putStream(f, s);
            if (k > 0)
                memcpy(f + relay::StreamHeaderBytes, data + off, size_t(k));
            const int total = relay::StreamHeaderBytes + std::max(k, 0);
            tx.push_back(uint8_t(total >> 8));
            tx.push_back(uint8_t(total));
            tx.insert(tx.end(), f, f + total);
            off += std::max(k, 0);
        } while (off < n);
        flushLocked();
        return true;
    }

    // A relay LAN datagram or port unreachable for the virtual LAN.
    void lanDatagram(const uint8_t* b, int n)
    {
        relay::UdpHeader u;
        uint8_t f[xyz::MaxFrame];
        xyz::Lan l;
        if (relay::getUdp(b, n, &u, relay::LanUdp))
        {
            l.op = xyz::UdpData;
            const int size = xyz::lanFrame(f, xyz::LanUdp, u.dst, u.srcPort, u.dstPort, l, b + relay::Header, n - relay::Header);
            xyz::put32(f + 4, u.addr);
            cfg.lan->receiveDatagram(f, size);
        }
        else if (relay::getUdp(b, n, &u, relay::Icmp))
        {
            l.op = xyz::UdpUnreach;
            const int size = xyz::lanFrame(f, xyz::LanUdp, u.dst, u.srcPort, u.dstPort, l, nullptr, 0);
            xyz::put32(f + 4, u.addr);
            cfg.lan->receiveDatagram(f, size);
        }
    }

    void flushLocked()
    {
        while (!tx.empty() && tcp >= 0)
        {
            const int n = backend->send(tcp, tx.data(), int(tx.size()), nullptr);
            if (n <= 0)
                return;
            tx.erase(tx.begin(), tx.begin() + n);
        }
    }

    void linkSend(const uint8_t* frame, int size)
    {
        pf::LockGuard guard(sendMutex);
        tx.push_back(uint8_t(size >> 8));
        tx.push_back(uint8_t(size));
        tx.insert(tx.end(), frame, frame + size);
        flushLocked();
    }

    void linkClose(const char* why)
    {
        if (linkState == LinkState::Off)
            return;
        if (cfg.lan)
            cfg.lan->detach();
        linkBound.store(false);
        {
            pf::LockGuard guard(sendMutex);
            backend->close(tcp);
            tcp = -1;
            tx.clear();
        }
        rx.clear();
        linkState = LinkState::Off;
        linkRetry = nowUs() + LinkRetryUs;
        pf::logInfo("vita races: LAN link closed: %s", why);
    }

    void linkOpen(int64_t now)
    {
        const int t = backend->open(1, 0);
        if (t < 0)
        {
            linkRetry = now + LinkRetryUs;
            return;
        }
        const int r = backend->connect(t, cfg.server);
        if (r < 0 && r != -wn::wsa::WouldBlock)
        {
            backend->close(t);
            linkRetry = now + LinkRetryUs;
            return;
        }
        backend->setOption(t, wn::Option::NoDelay, 1);
        pf::LockGuard guard(sendMutex);
        tcp = t;
        linkState = LinkState::Connecting;
    }

    void linkFrame(const uint8_t* f, int n)
    {
        if (n < 1)
            return;
        relay::StreamHeader s;
        if (f[0] == relay::Stream && cfg.lan && relay::getStream(f, n, &s))
        {
            const uint8_t op = xyzOp(s.op);
            if (!op)
                return;
            uint8_t out[xyz::MaxFrame];
            xyz::Lan l;
            l.op = op;
            l.conn = s.cid;
            const int k = n - relay::StreamHeaderBytes;
            if (k > xyz::LanData)
                return;
            const int size = xyz::lanFrame(out, xyz::LanTcp, s.dst, s.srcPort, s.dstPort, l, f + relay::StreamHeaderBytes, k);
            xyz::put32(out + 4, s.src);
            cfg.lan->receiveStream(out, size);
        }
        else if (f[0] == relay::Gone && n >= relay::Header && cfg.lan)
            cfg.lan->playerGone(relay::get32(f + 4));
        else if (f[0] == relay::StreamBound && n >= relay::Header && linkState == LinkState::Binding)
        {
            linkState = LinkState::Bound;
            linkBound.store(true);
            if (cfg.lan)
                cfg.lan->attach(this, relay::get32(f + 4), relay::LanNetmask);
            pf::logInfo("vita races: LAN link up");
        }
    }

    void linkPoll(int64_t now)
    {
        if (!cfg.lan)
            return;
        uint32_t token = 0, myVip = 0;
        bool on = false;
        {
            pf::LockGuard guard(mutex);
            on = state == State::Online;
            token = this->token;
            myVip = vip;
        }
        if (!on)
        {
            linkClose("offline");
            return;
        }
        if (linkState == LinkState::Off)
        {
            if (now >= linkRetry)
                linkOpen(now);
            return;
        }
        wn::PollEntry e = { tcp, wn::Readable | wn::Writable, 0 };
        backend->poll(&e, 1, 0);
        if (linkState == LinkState::Connecting)
        {
            int error = 0;
            if (e.ready & wn::Failed)
                backend->getOption(tcp, wn::Option::Error, &error);
            if ((e.ready & wn::Failed) || error)
            {
                linkClose("the server took no TCP link");
                return;
            }
            if (!(e.ready & wn::Writable))
                return;
            uint8_t b[relay::Header];
            linkSend(b, relay::putControl(b, relay::StreamBind, token, myVip));
            linkState = LinkState::Binding;
            nextLinkKeepalive = now + KeepaliveUs;
            return;
        }
        {
            pf::LockGuard guard(sendMutex);
            flushLocked();
        }
        if (now >= nextLinkKeepalive)
        {
            uint8_t b[relay::Header];
            linkSend(b, relay::putControl(b, relay::Keepalive, token));
            nextLinkKeepalive = now + KeepaliveUs;
        }
        uint8_t buf[4096];
        for (;;)
        {
            const int n = backend->recv(tcp, buf, int(sizeof(buf)), nullptr, false, nullptr);
            if (n == 0 || (n < 0 && n != -wn::wsa::WouldBlock))
            {
                linkClose(n == 0 ? "the server closed it" : "a read failed");
                return;
            }
            if (n < 0)
                break;
            rx.insert(rx.end(), buf, buf + n);
        }
        size_t off = 0;
        while (rx.size() - off >= 2)
        {
            const size_t len = size_t(rx[off]) << 8 | rx[off + 1];
            if (len > size_t(relay::LinkFrameMax) || len == 0)
            {
                linkClose("a bad frame");
                return;
            }
            if (rx.size() - off - 2 < len)
                break;
            linkFrame(rx.data() + off + 2, int(len));
            off += 2 + len;
        }
        rx.erase(rx.begin(), rx.begin() + off);
    }

    std::unique_ptr<rc_session> own;
    VitaNetConfig      cfg;
    wn::Backend*       backend = nullptr;
    int                sock = -1;
    pf::Mutex          mutex;
    pf::Thread*        thread = nullptr;
    std::atomic<bool>  quit{false};
    State              state = State::Joining;
    uint8_t            refusal = 0;
    uint32_t           nonce = 0, token = 0, vip = 0, room = 0;
    int                joins = 0;
    int64_t            nextJoin = 0, lastHeard = 0, nextTick = 0, failedAt = 0;
    uint8_t            secret[64] = {}, publicKey[relay::KeyBytes] = {};
    uint8_t            lastJoin[relay::JoinBytes] = {};
    bool               proved = false;
    int                nameTries = 0;

    rc_session* s() { return cfg.session ? cfg.session : own.get(); }

    static int entry(void* argument)
    {
        static_cast<Run*>(argument)->loop();
        return 0;
    }

    static void ioSend(void* user, uint32_t ip, uint16_t port, const uint8_t* buf, int len)
    {
        Run* r = static_cast<Run*>(user);
        if (len <= 0 || len > relay::MaxPayload)
            return;
        uint8_t frame[relay::MaxFrame];
        relay::UdpHeader h;
        h.addr = r->token;
        h.dst = ip;
        h.srcPort = r->s()->conf.port;
        h.dstPort = port;
        relay::putUdp(frame, h);
        memcpy(frame + relay::Header, buf, size_t(len));
        r->backend->send(r->sock, frame, relay::Header + len, &r->cfg.server);
    }

    static void ioSendMany(void* user, const uint32_t* ip, const uint16_t* port, int n, const uint8_t* buf, int len)
    {
        Run* r = static_cast<Run*>(user);
        bool many = n > 1 && (r->serverCaps & relay::CapMany);
        for (int i = 0; i < n; ++i)
            many = many && relay::vipOk(ip[i]) && port[i] == port[0];
        for (int i = 0; i < n;)
        {
            const int k = many ? std::min(n - i, relay::ManyMax) : 1;
            uint8_t frame[relay::MaxFrame];
            relay::UdpHeader h;
            h.addr = r->token;
            h.srcPort = r->s()->conf.port;
            h.dstPort = port[0];
            const int size = k > 1 ? relay::putUdpMany(frame, h, ip + i, k, buf, len) : 0;
            if (size)
                r->backend->send(r->sock, frame, size, &r->cfg.server);
            else
                for (int j = i; j < i + k; ++j)
                    ioSend(user, ip[j], port[j], buf, len);
            i += k;
        }
    }

    static void ioEvent(void* user, int ev, int peer, const char* text)
    {
        Run* r = static_cast<Run*>(user);
        if (r->cfg.event)
            r->cfg.event(r, ev, peer, text);
        else
            pf::logInfo("vita races: %s", text);
    }

    void installIo()
    {
        rc_io io;
        memset(&io, 0, sizeof(io));
        io.user = this;
        io.send = &ioSend;
        io.send_many = &ioSendMany;
        io.event = &ioEvent;
        s()->io = io;
    }

    static void menuSend(void* user, uint8_t* frame, int size)
    {
        Run* r = static_cast<Run*>(user);
        if (size < relay::Header || size > relay::MaxFrame)
            return;
        relay::put32(frame + 4, r->token);
        r->backend->send(r->sock, frame, size, &r->cfg.server);
    }

    void sendJoin(int64_t now)
    {
        if (joins >= JoinTries)
        {
            state = State::Failed;
            failedAt = now;
            if (cfg.menu)
                cfg.menu->offline();
            pf::logInfo("vita races: no answer from the server after %d joins", joins);
            return;
        }
        relay::JoinMsg j;
        j.nonce = nonce;
        j.proto = RC_PROTO_VER;
        j.core = RC_CORE_VER;
        memcpy(j.game, relay::GameId, sizeof(j.game));
        snprintf(j.version, sizeof(j.version), "%s", cfg.version);
        j.traffic = 1;
        j.caps = uint8_t(cfg.caps | (cfg.signs ? relay::CapNames : 0));
        j.onlineSet = cfg.onlineSet;
        snprintf(j.name, sizeof(j.name), "%s", cfg.name);
        snprintf(j.room, sizeof(j.room), "%s", cfg.room);
        backend->send(sock, lastJoin, relay::putJoin(lastJoin, j), &cfg.server);
        proved = false;
        ++joins;
        nextJoin = now + JoinEveryUs;
    }

    void prove(const relay::ChallengeMsg& c)
    {
        proved = true;
        relay::ProveMsg m;
        m.c = c;
        m.request = lastJoin;
        m.size = relay::JoinBytes;
        memcpy(m.key, publicKey, sizeof(publicKey));
        uint8_t text[relay::ProofTextMax], b[relay::ProveMax];
        crypto_ed25519_sign(m.signature, secret, text, size_t(relay::proofText(text, c, lastJoin, relay::JoinBytes)));
        backend->send(sock, b, relay::putProve(b, m), &cfg.server);
    }

    void nextName(int64_t now)
    {
        ++nameTries;
        snprintf(cfg.name, sizeof(cfg.name), "%s", username::another(cfg.nameBase, &randomBytes).c_str());
        nonce = random32();
        joins = 0;
        nextJoin = now;
        pf::logInfo("vita races: the name is taken on our server: joining as %s", cfg.name);
    }

    void rejoin(int64_t now, const char* why)
    {
        pf::logInfo("vita races: %s: joining again", why);
        if (cfg.menu)
            cfg.menu->offline();
        state = State::Joining;
        nonce = random32();
        joins = 0;
        nextJoin = now;
    }

    void online(const relay::WelcomeMsg& w, int64_t now)
    {
        token = w.token;
        liveToken.store(w.token);
        vip = w.vip;
        room = w.room;
        serverCaps = w.caps;
        nameTries = 0;
        snprintf(roomKey, sizeof(roomKey), "%s", w.roomKey);
        static uint32_t s_welcomes;             // over restarts: the game takes each lobby once
        welcomes = ++s_welcomes;
        // Another join after a silence goes back to this lobby.
        if (cfg.freeRoam && (cfg.caps & relay::CapMenu) && (w.caps & relay::CapMenu))
            snprintf(cfg.room, sizeof(cfg.room), "%c%s", relay::JoinRejoin, w.roomKey);
        if (cfg.menu)
            cfg.menu->welcome(w, (cfg.caps & relay::CapMenu) != 0, now);
        rc_session* x = s();
        if (!cfg.session)
        {
            rc_config c;
            memset(&c, 0, sizeof(c));
            c.self_id = cfg.selfId ? cfg.selfId : random32();
            c.port = RC_DEFAULT_PORT;
            c.platform = RC_PLAT_VITA;
            c.rate_hz = 20;
            c.snap_states = RC_SNAP_STATES;
            c.lobbies = 1;
            c.own = 1;
            snprintf(c.name, sizeof(c.name), "%s", cfg.name);
            rc_io io;
            memset(&io, 0, sizeof(io));
            rc_session_init(x, &c, &io);
            installIo();
        }
        x->conf.hub_ip = w.hubIp;
        x->conf.hub_port = w.hubPort;
        if (!cfg.freeRoam)                      // the game sets its own, from roomKey()
            x->conf.room = w.room;
        x->conf.max_players = w.roomMax >= 2 ? w.roomMax : relay::RoomMax;
        x->conf.discovery = 0;
        snprintf(x->conf.name, sizeof(x->conf.name), "%s", cfg.name);
        state = State::Online;
        lastHeard = now;
        nextTick = now;
        pf::logInfo("vita races: online as %s, %u.%u.%u.%u, room %s, server caps %02x", cfg.name, vip >> 24, (vip >> 16) & 0xff,
                    (vip >> 8) & 0xff, vip & 0xff, w.roomKey, unsigned(w.caps));
    }

    // True: a LAN datagram for the virtual LAN (given to it outside mutex).
    bool handle(const uint8_t* b, int n, int64_t now)
    {
        if (n < relay::Header && !(n == relay::RefuseBytes && b[0] == relay::Refuse))
            return false;
        if (state == State::Online && (b[0] == relay::LanUdp || b[0] == relay::Icmp))
        {
            lastHeard = now;
            return cfg.lan != nullptr;
        }
        if (state == State::Online && b[0] == relay::Keepalive)
        {
            lastHeard = now;
            const uint32_t sent = relay::get32(b + 8), rtt = uint32_t(now) - sent;
            if (cfg.menu && sent && rtt < 10000000)
                cfg.menu->ping(int((rtt + 500) / 1000));
            return false;
        }
        if (state == State::Online && cfg.menu && relay::menuFrame(b[0]))
        {
            lastHeard = now;
            cfg.menu->receive(b, n, now);
            return false;
        }
        if (state == State::Online && b[0] == relay::LobbyModes)
        {
            lastHeard = now;
            modesLobby = relay::get32(b + 8);
            modes = b[12];
            return false;
        }
        if (b[0] == relay::Welcome)
        {
            relay::WelcomeMsg w;
            if (state == State::Joining && relay::getWelcome(b, n, &w) && w.nonce == nonce && relay::vipOk(w.vip))
                online(w, now);
            return false;
        }
        if (b[0] == relay::Challenge)
        {
            relay::ChallengeMsg c;
            if (cfg.signs && state == State::Joining && joins && !proved && relay::getChallenge(b, n, &c) && c.nonce == nonce)
                prove(c);
            return false;
        }
        if (b[0] == relay::Refuse)
        {
            relay::RefuseMsg m;
            if (cfg.autoName && state == State::Joining && nameTries < NameTries && relay::getRefuse(b, n, &m) &&
                m.nonce == nonce && m.reason == relay::NameTaken)
            {
                nextName(now);
                return false;
            }
            if ((state == State::Joining || state == State::Online) && relay::getRefuse(b, n, &m) && m.nonce == nonce)
            {
                state = State::Refused;
                refusal = m.reason;
                if (cfg.menu)
                    cfg.menu->offline();
                pf::logInfo("vita races: the server refused us (reason %u)", unsigned(m.reason));
            }
            return false;
        }
        relay::UdpHeader h;
        if (state != State::Online || !relay::getUdp(b, n, &h) || h.dst != vip)
            return false;
        lastHeard = now;
        rc_receive(s(), h.addr, h.srcPort, b + relay::Header, n - relay::Header, now);
        return false;
    }

    void loop()
    {
        uint8_t buf[relay::MaxFrame + 64];
        while (!quit.load())
        {
            {
                pf::LockGuard guard(mutex);
                const int64_t now = nowUs();
                if (state == State::Failed && now - failedAt >= RetryUs)
                    rejoin(now, "a while after no answer");
                if (state == State::Joining && now >= nextJoin)
                    sendJoin(now);
                if (state == State::Online && now - lastHeard > SilentUs)
                    rejoin(now, "the server went silent");
                if ((state == State::Online || cfg.freeRoam) && now >= nextTick)
                {
                    rc_tick(s(), now);
                    nextTick = now + TickEveryUs;
                }
                if (state == State::Online && now >= nextKeepalive)
                {
                    uint8_t b[relay::Header];
                    backend->send(sock, b, relay::putControl(b, relay::Keepalive, token, uint32_t(now) | 1), &cfg.server);
                    nextKeepalive = now + KeepaliveUs;
                }
                if (cfg.menu)
                    cfg.menu->tick(now, &Run::menuSend, this);
            }
            linkPoll(nowUs());
            if (cfg.lan)
                cfg.lan->tick(nowUs());
            wn::PollEntry e[2] = { { sock, wn::Readable, 0 }, { tcp, wn::Readable, 0 } };
            backend->poll(e, linkState != LinkState::Off && linkState != LinkState::Connecting ? 2 : 1, PollUs);
            for (;;)
            {
                wn::Address from;
                bool truncated = false;
                const int n = backend->recv(sock, buf, int(sizeof(buf)), &from, false, &truncated);
                if (n < 0)
                    break;
                if (truncated || from.ip != cfg.server.ip || from.port != cfg.server.port)
                    continue;
                bool lanFrame;
                {
                    pf::LockGuard guard(mutex);
                    lanFrame = handle(buf, n, nowUs());
                }
                if (lanFrame)
                    lanDatagram(buf, n);
            }
        }
    }
};

int VitaNet::start(const VitaNetConfig& config, wn::Backend& backend)
{
    if (m_run)
        return -wn::wsa::Already;
    if (!config.server.ip || !config.server.port || (config.loopbackOnly && (config.server.ip >> 24) != 127))
        return -wn::wsa::Access;
    if (const int r = wn::acquire(backend))
        return r;
    const int sock = backend.open(2, 0);
    if (sock < 0)
    {
        wn::release(backend);
        return sock;
    }
    wn::Address local;
    local.ip = config.loopbackOnly ? 0x7f000001u : 0;
    if (const int r = backend.bind(sock, local))
    {
        backend.close(sock);
        wn::release(backend);
        return r;
    }
    backend.setOption(sock, wn::Option::RcvBuf, ReceiveBytes);
    Run* r = new Run();
    r->cfg = config;
    if (config.signs)
    {
        uint8_t seed[sizeof(config.seed)];
        memcpy(seed, config.seed, sizeof(seed));
        crypto_ed25519_key_pair(r->secret, r->publicKey, seed);
        crypto_wipe(r->cfg.seed, sizeof(r->cfg.seed));
    }
    if (!config.session)
        r->own.reset(new rc_session());
    r->backend = &backend;
    r->sock = sock;
    r->nonce = random32();
    r->nextJoin = nowUs();
    if (config.session)
        r->installIo();
    r->thread = new pf::Thread("vita_races", &Run::entry, r, pf::Thread::PriorityNormal, 64 * 1024, threadMask());
    m_run = r;
    r->thread->start();
    return 0;
}

void VitaNet::stop()
{
    Run* r = m_run;
    if (!r)
        return;
    r->quit.store(true);
    r->thread->join();
    delete r->thread;
    r->linkClose("stopped");
    if (r->cfg.menu)
        r->cfg.menu->offline();
    {
        pf::LockGuard guard(r->mutex);
        if (r->state == State::Online || r->cfg.freeRoam)
        {
            rc_shutdown(r->s(), 0);
            uint8_t b[relay::Header];
            r->backend->send(r->sock, b, relay::putLeave(b, r->token), &r->cfg.server);
        }
    }
    r->backend->close(r->sock);
    wn::release(*r->backend);
    m_run = nullptr;
    crypto_wipe(r->secret, sizeof(r->secret));
    delete r;
}

VitaNet::State VitaNet::state() const
{
    if (!m_run)
        return State::Off;
    pf::LockGuard guard(m_run->mutex);
    return m_run->state;
}

uint8_t VitaNet::refusal() const
{
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    return m_run->refusal;
}

uint8_t VitaNet::serverCaps() const
{
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    return m_run->state == State::Online ? m_run->serverCaps : 0;
}

uint8_t VitaNet::lobbyModes(uint32_t lobby) const
{
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    return m_run->modesLobby == lobby ? m_run->modes : 0;
}

bool VitaNet::lanUp() const
{
    return m_run && m_run->linkBound.load();
}

uint32_t VitaNet::vip() const
{
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    return m_run->vip;
}

void VitaNet::name(char out[relay::NameMax + 1]) const
{
    out[0] = 0;
    if (!m_run)
        return;
    pf::LockGuard guard(m_run->mutex);
    snprintf(out, relay::NameMax + 1, "%s", m_run->cfg.name);
}

uint32_t VitaNet::roomKey(char out[relay::RoomNameMax + 1]) const
{
    out[0] = 0;
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    snprintf(out, relay::RoomNameMax + 1, "%s", m_run->roomKey);
    return m_run->welcomes;
}

uint64_t VitaNet::lanDropped() const
{
    return m_run ? m_run->lanDropped.load() : 0;
}

void VitaNet::lock()
{
    if (m_run)
        m_run->mutex.lock();
}

void VitaNet::unlock()
{
    if (m_run)
        m_run->mutex.unlock();
}

rc_session* VitaNet::session()
{
    return m_run && m_run->state == State::Online ? m_run->s() : nullptr;
}

}
