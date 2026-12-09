// The virtual LAN. Its rules and frames are th0mk's nfsu2-web runtime/web/net_lan.c (MIT, LICENSE.nfsu2-web), written
// anew as a socket backend: Windows bind semantics (a second binder of a port needs SO_REUSEADDR), ephemeral ports
// 49152-65534, broadcast to every socket of that port on the switch including the sender's, port unreachable for a
// unicast nobody takes (a connected socket's next recv fails WSAECONNRESET), streams refused (RST: no listener, or
// backlog + 4 waiting), unreachable after 3 s, FIN and RST (linger 0), a RST for a stray segment, ICMP echo answered,
// loopback and the own address kept local. Changes: raw sockets send and receive nothing.
#include "vlan.h"

#include "xyzwire.h"

#include <platform/sync.h>
#include <platform/time.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <list>
#include <map>
#include <vector>

namespace roam
{

namespace wn = win32::net;
namespace wsa = win32::net::wsa;

namespace
{

const int      Stream = 1, Dgram = 2, Raw = 3;
const size_t   LocalCap = 1u << 20;         // a local stream's receive buffer before the writer gets WouldBlock
const size_t   RemoteCap = 16u << 20;       // a remote stream's receive buffer before it is reset
const size_t   QueueMax = 1024, QueueBytes = 1u << 20;
const int64_t  ConnectUs = 3000000;
const uint16_t EphemeralFirst = 49152, EphemeralLast = 65534;
const uint16_t RacePort = 3658;
const int      Ttl = 64;

int64_t nowUs()
{
    return int64_t(pf::ticksUs());
}

bool loopback(uint32_t ip)
{
    return (ip >> 24) == 127;
}


struct Datagram
{
    uint32_t ip;
    uint16_t port;
    std::vector<uint8_t> data;
};

struct Conn
{
    enum Phase { SynSent, Established, Refused, Failed };
    uint32_t cid = 0, lip = 0, rip = 0;
    uint16_t lport = 0, rport = 0;
    Phase    phase = SynSent;
    int      error = 0;                     // Refused / Failed: the connect's error
    bool     local = false;
    Conn*    peer = nullptr;                // local: the other end, null once it closed
    bool     rxFin = false, rxRst = false, txFin = false;
    std::deque<uint8_t> rx;
    int64_t  deadline = 0;
};

struct Sock
{
    int      type = 0;
    uint32_t bip = 0;
    uint16_t bport = 0;
    bool     bound = false, accepted = false, reuse = false, broadcast = false;
    int      linger = -1, rcvbuf = 64 * 1024, sndbuf = 64 * 1024;
    std::deque<Datagram> queue;
    size_t   queueBytes = 0;
    int      pendingError = 0;
    bool     hasPeer = false;
    uint32_t pip = 0;
    uint16_t pport = 0;
    bool     listening = false;
    int      backlog = 0;
    std::deque<Conn*> acceptQueue;
    Conn*    conn = nullptr;
};

}

struct VirtualLan::State
{
    State() : mutex("roam_vlan"), changed("roam_vlan", mutex) {}

    pf::Mutex   mutex;
    pf::CondVar changed;
    VirtualLan::Link* link = nullptr;
    uint32_t    vip = 0, mask = xyz::DefaultMask;
    bool        started = false;
    std::map<int, Sock> socks;
    std::list<Conn> conns;
    int         nextId = 1;
    uint16_t    nextPort[4] = { 0, EphemeralFirst, EphemeralFirst, EphemeralFirst };
    uint32_t    nextCid = 0x5a17;
    VirtualLan::Stats stats;
    uint16_t    runtimePort = 0;
    std::deque<Datagram> runtimeQueue;
    std::map<uint32_t, int64_t> raceHeard;      // a race peer's vip: when its last UDP 3658 datagram came

    bool attached() const { return link && vip; }
    bool local(uint32_t ip) const { return loopback(ip) || (vip && ip == vip); }
    bool broadcastAddress(uint32_t ip) const { return ip == xyz::Broadcast || (vip && ip == ((vip & mask) | ~mask)); }
    bool inLan(uint32_t ip) const { return vip && (ip & mask) == (vip & mask); }

    Sock* sock(int id)
    {
        auto i = socks.find(id);
        return i == socks.end() ? nullptr : &i->second;
    }

    void bump() { changed.broadcast(); }

    bool portUsed(int type, uint32_t ip, uint16_t port, bool reuse, const Sock* except) const
    {
        for (const auto& s : socks)
        {
            const Sock& o = s.second;
            if (&o == except || o.type != type || !o.bound || o.accepted || o.bport != port)
                continue;
            if (o.bip && ip && o.bip != ip)
                continue;
            if (!(reuse && o.reuse))
                return true;
        }
        return false;
    }

    uint16_t ephemeral(int type)
    {
        for (int k = 0; k <= EphemeralLast - EphemeralFirst; ++k)
        {
            uint16_t& next = nextPort[type];
            const uint16_t p = next;
            next = next >= EphemeralLast ? EphemeralFirst : uint16_t(next + 1);
            if (!portUsed(type, 0, p, false, nullptr))
                return p;
        }
        return 0;
    }

    int autobind(Sock& s)
    {
        if (s.bound)
            return 0;
        const uint16_t p = ephemeral(s.type == Stream ? Stream : Dgram);
        if (!p)
            return -wsa::AddrInUse;
        s.bport = p;
        s.bound = true;
        return 0;
    }

    bool sendStreamFrame(const Conn& c, uint8_t op, const uint8_t* data = nullptr, int size = 0)
    {
        if (!link)
            return false;
        uint8_t f[xyz::MaxFrame];
        xyz::Lan l;
        l.op = op;
        l.ttl = Ttl;
        l.conn = c.cid;
        return link->stream(f, xyz::lanFrame(f, xyz::LanTcp, c.rip, c.lport, c.rport, l, data, size));
    }

    // A RST for a segment of no connection, back to its sender.
    void strayReset(const xyz::Head& h, uint32_t cid)
    {
        Conn probe;
        probe.cid = cid;
        probe.rip = h.src;
        probe.rport = h.srcPort;
        probe.lport = h.dstPort;
        ++stats.strays;
        sendStreamFrame(probe, xyz::Rst);
    }

    void datagram(uint32_t dst, uint16_t srcPort, uint16_t dstPort, uint8_t op, const void* data, int size)
    {
        uint8_t f[xyz::MaxFrame];
        xyz::Lan l;
        l.op = op;
        l.ttl = Ttl;
        link->datagram(f, xyz::lanFrame(f, xyz::LanUdp, dst, srcPort, dstPort, l, data, size));
    }

    void reset(Conn& c)
    {
        if (c.phase == Conn::SynSent)
        {
            c.phase = Conn::Failed;
            c.error = wsa::HostUnreach;
        }
        c.rxRst = true;
        ++stats.resets;
    }

    Conn* findRemote(uint32_t rip, uint16_t rport, uint16_t lport, uint32_t cid)
    {
        for (Conn& c : conns)
            if (!c.local && c.rip == rip && c.rport == rport && c.lport == lport && c.cid == cid)
                return &c;
        return nullptr;
    }

    void eraseConn(Conn* c)
    {
        for (auto i = conns.begin(); i != conns.end(); ++i)
            if (&*i == c)
            {
                conns.erase(i);
                return;
            }
    }

    Sock* listener(uint16_t port, uint32_t ip)
    {
        for (auto& s : socks)
            if (s.second.type == Stream && s.second.listening && s.second.bport == port &&
                (!s.second.bip || s.second.bip == ip || (loopback(ip) && loopback(s.second.bip))))
                return &s.second;
        return nullptr;
    }

    // A datagram for the sockets of port: every one for a broadcast, else the first; false when none took it.
    bool deliver(uint32_t to, uint16_t port, uint32_t fromIp, uint16_t fromPort, const uint8_t* data, int size)
    {
        const bool all = broadcastAddress(to);
        bool taken = false;
        for (auto& e : socks)
        {
            Sock& s = e.second;
            if (s.type != Dgram || !s.bound || s.bport != port)
                continue;
            if (!all && s.bip && s.bip != to && !(loopback(s.bip) && loopback(to)))
                continue;
            if (s.hasPeer && (s.pip != fromIp || s.pport != fromPort))
                continue;
            taken = true;
            if (s.queue.size() >= QueueMax || s.queueBytes + size_t(size) > QueueBytes)
            {
                ++stats.udpQueueFull;
            }
            else
            {
                s.queue.push_back(Datagram{ fromIp, fromPort, std::vector<uint8_t>(data, data + size) });
                s.queueBytes += size_t(size);
            }
            if (!all)
                break;
        }
        if (taken)
            bump();
        return taken;
    }

    void unreachable(uint16_t port, uint32_t peerIp, uint16_t peerPort)
    {
        for (auto& e : socks)
        {
            Sock& s = e.second;
            if (s.type == Dgram && s.bport == port && s.hasPeer && s.pip == peerIp && s.pport == peerPort)
            {
                s.pendingError = wsa::ConnReset;
                bump();
            }
        }
    }

    void closeConn(Conn* c, bool abortive)
    {
        if (c->local)
        {
            if (c->peer)
            {
                c->peer->peer = nullptr;
                if (abortive)
                    c->peer->rxRst = true;
                else
                    c->peer->rxFin = true;
            }
        }
        else if (c->phase == Conn::Established && !c->rxRst)
        {
            if (abortive || !c->txFin)
                sendStreamFrame(*c, abortive ? xyz::Rst : xyz::Fin);
        }
        else if (c->phase == Conn::SynSent)
        {
            sendStreamFrame(*c, xyz::Rst);
        }
        eraseConn(c);
        bump();
    }
};

VirtualLan::VirtualLan() : m_state(new State())
{
}

VirtualLan::~VirtualLan()
{
    delete m_state;
}

void VirtualLan::attach(Link* link, uint32_t vip, uint32_t netmask)
{
    pf::LockGuard guard(m_state->mutex);
    m_state->link = link;
    m_state->vip = vip;
    m_state->mask = netmask ? netmask : xyz::DefaultMask;
    m_state->bump();
}

void VirtualLan::detach()
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    for (Conn& c : st.conns)
        if (!c.local && !c.rxRst)
            st.reset(c);
    st.link = nullptr;
    st.bump();
}

bool VirtualLan::attached() const
{
    pf::LockGuard guard(m_state->mutex);
    return m_state->attached();
}

uint32_t VirtualLan::vip() const
{
    pf::LockGuard guard(m_state->mutex);
    return m_state->vip;
}

VirtualLan::Stats VirtualLan::stats() const
{
    pf::LockGuard guard(m_state->mutex);
    return m_state->stats;
}

int VirtualLan::sockets() const
{
    pf::LockGuard guard(m_state->mutex);
    return int(m_state->socks.size());
}

void VirtualLan::receive(const uint8_t* frame, int size)
{
    if (size >= xyz::Header && frame[0] == xyz::LanTcp)
        receiveStream(frame, size);
    else
        receiveDatagram(frame, size);
}

void VirtualLan::receiveDatagram(const uint8_t* frame, int size)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    xyz::Head h;
    if (!st.attached() || !xyz::getHead(frame, size, &h) || size < xyz::Header + xyz::LanHeader)
        return;
    const bool bcast = st.broadcastAddress(h.dst);
    if (h.dst != st.vip && !bcast)
        return;
    xyz::Lan l;
    xyz::getLan(frame + xyz::Header, &l);
    const uint8_t* data = frame + xyz::Header + xyz::LanHeader;
    const int n = size - xyz::Header - xyz::LanHeader;
    if (h.kind == xyz::LanIcmp)
    {
        if (n < 8 || bcast || data[0] != 8)
            return;
        uint8_t f[xyz::MaxFrame];
        uint8_t* reply = f + xyz::Header + xyz::LanHeader;
        memcpy(reply, data, size_t(n));
        reply[0] = reply[1] = reply[2] = reply[3] = 0;
        uint32_t sum = 0;
        for (int i = 0; i + 1 < n; i += 2)
            sum += uint32_t(reply[i] << 8 | reply[i + 1]);
        if (n & 1)
            sum += uint32_t(reply[n - 1]) << 8;
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        sum = ~sum & 0xFFFF;
        reply[2] = uint8_t(sum >> 8);
        reply[3] = uint8_t(sum);
        xyz::Lan rl;
        rl.ttl = Ttl;
        xyz::lanFrame(f, xyz::LanIcmp, h.src, 0, 0, rl, nullptr, 0);
        st.link->datagram(f, xyz::Header + xyz::LanHeader + n);
        ++st.stats.echoes;
        return;
    }
    if (h.kind != xyz::LanUdp)
        return;
    if (l.op == xyz::UdpUnreach)
    {
        if (!bcast)
            st.unreachable(h.dstPort, h.src, h.srcPort);
        return;
    }
    ++st.stats.udpIn;
    if (h.dstPort == RacePort && !bcast)
        st.raceHeard[h.src] = nowUs();
    if (st.runtimePort && h.dstPort == st.runtimePort)
    {
        if (st.runtimeQueue.size() < 64)
            st.runtimeQueue.push_back(Datagram{ h.src, h.srcPort, std::vector<uint8_t>(data, data + n) });
        return;
    }
    if (!st.deliver(bcast ? xyz::Broadcast : h.dst, h.dstPort, h.src, h.srcPort, data, n) && !bcast)
    {
        ++st.stats.udpNoPort;
        st.datagram(h.src, h.dstPort, h.srcPort, xyz::UdpUnreach, nullptr, 0);
    }
}

void VirtualLan::receiveStream(const uint8_t* frame, int size)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    xyz::Head h;
    if (!st.attached() || !xyz::getHead(frame, size, &h) || h.kind != xyz::LanTcp || h.dst != st.vip ||
        size < xyz::Header + xyz::LanHeader)
        return;
    xyz::Lan l;
    xyz::getLan(frame + xyz::Header, &l);
    const uint8_t* data = frame + xyz::Header + xyz::LanHeader;
    const int n = size - xyz::Header - xyz::LanHeader;
    Conn* c = st.findRemote(h.src, h.srcPort, h.dstPort, l.conn);
    switch (l.op)
    {
    case xyz::Syn:
    {
        if (c)
            return;
        Conn probe;
        probe.cid = l.conn;
        probe.rip = h.src;
        probe.rport = h.srcPort;
        probe.lport = h.dstPort;
        Sock* lis = st.listener(h.dstPort, st.vip);
        if (!lis || int(lis->acceptQueue.size()) >= lis->backlog + 4)
        {
            ++st.stats.refused;
            st.sendStreamFrame(probe, xyz::Rst);
            return;
        }
        st.conns.push_back(probe);
        Conn& accepted = st.conns.back();
        accepted.lip = st.vip;
        accepted.phase = Conn::Established;
        lis->acceptQueue.push_back(&accepted);
        ++st.stats.streamsIn;
        st.sendStreamFrame(accepted, xyz::SynAck);
        st.bump();
        return;
    }
    case xyz::SynAck:
        if (c && c->phase == Conn::SynSent)
        {
            c->phase = Conn::Established;
            st.bump();
        }
        else if (!c || c->phase != Conn::Established)
            st.strayReset(h, l.conn);
        return;
    case xyz::Data:
        if (!c || c->phase != Conn::Established || c->rxRst)
        {
            if (!c)
                st.strayReset(h, l.conn);
            return;
        }
        if (c->rxFin)
            return;
        if (c->rx.size() + size_t(n) > RemoteCap)
        {
            st.reset(*c);
            st.sendStreamFrame(*c, xyz::Rst);
        }
        else
        {
            c->rx.insert(c->rx.end(), data, data + n);
            st.stats.bytesIn += uint64_t(n);
        }
        st.bump();
        return;
    case xyz::Fin:
        if (c)
        {
            c->rxFin = true;
            st.bump();
        }
        return;
    case xyz::Rst:
        if (!c)
            return;
        if (c->phase == Conn::SynSent)
        {
            c->phase = Conn::Refused;
            c->error = wsa::ConnRefused;
            ++st.stats.refused;
        }
        c->rxRst = true;
        c->rx.clear();
        st.bump();
        return;
    default:
        return;
    }
}

bool VirtualLan::lanOpen() const
{
    pf::LockGuard guard(m_state->mutex);
    return m_state->started;
}

uint32_t VirtualLan::udpPorts() const
{
    pf::LockGuard guard(m_state->mutex);
    uint32_t m = 0x80000000u;
    for (const auto& e : m_state->socks)
        if (e.second.type == Dgram && e.second.bound)
            m |= 1u << (e.second.bport % 31u);
    return m;
}

void VirtualLan::playerGone(uint32_t vip)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    for (Conn& c : st.conns)
        if (!c.local && c.rip == vip && !c.rxRst)
            st.reset(c);
    st.bump();
}

void VirtualLan::tick(int64_t now)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    bool any = false;
    for (Conn& c : st.conns)
        if (c.phase == Conn::SynSent && now >= c.deadline)
        {
            c.phase = Conn::Failed;
            c.error = wsa::HostUnreach;
            ++st.stats.unreachable;
            any = true;
        }
    if (any)
        st.bump();
}

void VirtualLan::setRuntimePort(uint16_t port)
{
    pf::LockGuard guard(m_state->mutex);
    m_state->runtimePort = port;
}

int VirtualLan::runtimeSend(uint16_t port, uint32_t ip, const void* data, int size)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    if (!st.attached() || size > xyz::LanData || !st.inLan(ip))
        return -wsa::NetUnreach;
    st.datagram(ip, port, port, xyz::UdpData, data, size);
    return size;
}

int VirtualLan::takeRuntime(uint8_t* data, int size, uint32_t* from)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    if (st.runtimeQueue.empty())
        return -wsa::WouldBlock;
    Datagram& d = st.runtimeQueue.front();
    const int n = std::min(size, int(d.data.size()));
    memcpy(data, d.data.data(), size_t(n));
    *from = d.ip;
    st.runtimeQueue.pop_front();
    return n;
}

int VirtualLan::racePeers(uint32_t* ips, int max, uint32_t withinMs) const
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    const int64_t now = nowUs();
    int n = 0;
    for (const auto& p : st.raceHeard)
        if (n < max && now - p.second <= int64_t(withinMs) * 1000)
            ips[n++] = p.first;
    return n;
}

int VirtualLan::start()
{
    pf::LockGuard guard(m_state->mutex);
    m_state->started = true;
    return 0;
}

void VirtualLan::stop()
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    st.started = false;
    while (!st.socks.empty())
    {
        Sock& s = st.socks.begin()->second;
        if (s.conn)
            st.closeConn(s.conn, true);
        for (Conn* c : s.acceptQueue)
            st.closeConn(c, true);
        st.socks.erase(st.socks.begin());
    }
}

int VirtualLan::open(int type, int)
{
    if (type != Stream && type != Dgram && type != Raw)
        return -wsa::SockTNoSupport;
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    const int id = st.nextId++;
    st.socks[id].type = type;
    return id;
}

int VirtualLan::close(int id)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->conn)
        st.closeConn(s->conn, s->linger == 0);
    for (Conn* c : s->acceptQueue)
        st.closeConn(c, true);
    st.socks.erase(id);
    st.bump();
    return 0;
}

int VirtualLan::bind(int id, const wn::Address& a)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->bound)
        return -wsa::Inval;
    if (a.ip && !st.local(a.ip))
        return -wsa::AddrNotAvail;
    const int kind = s->type == Stream ? Stream : Dgram;
    uint16_t port = a.port;
    if (!port)
        port = st.ephemeral(kind);
    else if (st.portUsed(kind, a.ip, port, s->reuse, s))
        return -wsa::AddrInUse;
    if (!port)
        return -wsa::AddrInUse;
    s->bip = a.ip;
    s->bport = port;
    s->bound = true;
    return 0;
}

int VirtualLan::connect(int id, const wn::Address& a)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->type != Stream)
    {
        if (!a.ip && !a.port)
        {
            s->hasPeer = false;
            return 0;
        }
        if (const int r = st.autobind(*s))
            return r;
        s->hasPeer = true;
        s->pip = a.ip;
        s->pport = a.port;
        return 0;
    }
    if (s->listening)
        return -wsa::Inval;
    if (s->conn)
        return s->conn->phase == Conn::SynSent ? -wsa::Already : -wsa::IsConn;
    if (!st.local(a.ip) && !st.attached())
        return -wsa::NetUnreach;
    if (const int r = st.autobind(*s))
        return r;
    st.conns.push_back(Conn());
    Conn& c = st.conns.back();
    c.cid = st.nextCid++ * 2654435761u | 1;
    c.rip = a.ip;
    c.rport = a.port;
    c.lport = s->bport;
    s->conn = &c;
    ++st.stats.streamsOut;
    if (st.local(a.ip))
    {
        c.local = true;
        c.lip = loopback(a.ip) ? 0x7f000001u : st.vip;
        Sock* l = st.listener(a.port, a.ip);
        if (!l || int(l->acceptQueue.size()) >= l->backlog + 4)
        {
            c.phase = Conn::Refused;
            c.error = wsa::ConnRefused;
            ++st.stats.refused;
        }
        else
        {
            st.conns.push_back(Conn());
            Conn& other = st.conns.back();
            other.local = true;
            other.cid = c.cid;
            other.lip = c.rip;
            other.lport = a.port;
            other.rip = c.lip;
            other.rport = c.lport;
            other.phase = c.phase = Conn::Established;
            other.peer = &c;
            c.peer = &other;
            l->acceptQueue.push_back(&other);
        }
        st.bump();
        return -wsa::WouldBlock;
    }
    c.lip = st.vip;
    if (!st.inLan(a.ip))
    {
        c.phase = Conn::Failed;
        c.error = wsa::HostUnreach;
        ++st.stats.unreachable;
        st.bump();
        return -wsa::WouldBlock;
    }
    c.deadline = nowUs() + ConnectUs;
    st.sendStreamFrame(c, xyz::Syn);
    return -wsa::WouldBlock;
}

int VirtualLan::listen(int id, int backlog)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->type != Stream || s->conn)
        return -wsa::OpNotSupp;
    if (const int r = st.autobind(*s))
        return r;
    s->listening = true;
    s->backlog = std::max(1, backlog);
    return 0;
}

int VirtualLan::accept(int id, wn::Address* peer)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* l = st.sock(id);
    if (!l || !l->listening)
        return l ? -wsa::Inval : -wsa::NotSock;
    if (l->acceptQueue.empty())
        return -wsa::WouldBlock;
    Conn* c = l->acceptQueue.front();
    l->acceptQueue.pop_front();
    const int nid = st.nextId++;
    Sock& s = st.socks[nid];
    s.type = Stream;
    s.bip = c->lip;
    s.bport = c->lport;
    s.bound = s.accepted = true;
    s.conn = c;
    if (peer)
    {
        peer->ip = c->rip;
        peer->port = c->rport;
    }
    return nid;
}

int VirtualLan::send(int id, const void* data, int size, const wn::Address* to)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    if (s->type == Raw)
        return size;
    if (s->type == Dgram)
    {
        if (size > xyz::LanData)
            return -wsa::MsgSize;
        const wn::Address dst = to ? *to : wn::Address{ s->pip, s->pport };
        if (!to && !s->hasPeer)
            return -wsa::NotConn;
        if (const int r = st.autobind(*s))
            return r;
        const bool bcast = st.broadcastAddress(dst.ip);
        if (bcast && !s->broadcast)
            return -wsa::Access;
        if (!st.local(dst.ip) && !bcast && !st.attached())
            return -wsa::NetUnreach;
        const uint32_t self = loopback(dst.ip) ? 0x7f000001u : st.vip;
        if (st.local(dst.ip) || bcast)
        {
            ++st.stats.udpLocal;
            if (!st.deliver(bcast ? xyz::Broadcast : dst.ip, dst.port, bcast ? st.vip : self, s->bport, p, size) &&
                !bcast)
                st.unreachable(s->bport, dst.ip, dst.port);
            if (!bcast)
                return size;
        }
        if (!st.attached())
            return size;
        if (!bcast && !st.inLan(dst.ip))
        {
            ++st.stats.udpOutside;
            return size;
        }
        st.datagram(bcast ? xyz::Broadcast : dst.ip, s->bport, dst.port, xyz::UdpData, p, size);
        ++st.stats.udpOut;
        return size;
    }
    Conn* c = s->conn;
    if (!c || c->phase != Conn::Established)
        return -wsa::NotConn;
    if (c->rxRst)
        return -wsa::ConnReset;
    if (c->txFin)
        return -wsa::Shutdown;
    if (c->local)
    {
        if (!c->peer)
            return -wsa::ConnReset;
        const size_t room = c->peer->rx.size() >= LocalCap ? 0 : LocalCap - c->peer->rx.size();
        if (!room)
            return -wsa::WouldBlock;
        const size_t n = std::min(room, size_t(size));
        c->peer->rx.insert(c->peer->rx.end(), p, p + n);
        st.bump();
        return int(n);
    }
    for (int off = 0; off < size; off += xyz::LanData)
    {
        const int n = std::min(xyz::LanData, size - off);
        if (!st.sendStreamFrame(*c, xyz::Data, p + off, n))
        {
            st.reset(*c);
            st.bump();
            return -wsa::ConnReset;
        }
    }
    st.stats.bytesOut += uint64_t(size);
    return size;
}

int VirtualLan::recv(int id, void* data, int size, wn::Address* from, bool peek, bool* truncated)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (truncated)
        *truncated = false;
    if (!s)
        return -wsa::NotSock;
    uint8_t* out = static_cast<uint8_t*>(data);
    if (s->type != Stream)
    {
        if (s->pendingError)
        {
            const int e = s->pendingError;
            s->pendingError = 0;
            return -e;
        }
        if (s->queue.empty())
            return -wsa::WouldBlock;
        Datagram& d = s->queue.front();
        const int n = std::min(size, int(d.data.size()));
        memcpy(out, d.data.data(), size_t(n));
        if (truncated)
            *truncated = int(d.data.size()) > size;
        if (from)
        {
            from->ip = d.ip;
            from->port = d.port;
        }
        if (!peek)
        {
            s->queueBytes -= d.data.size();
            s->queue.pop_front();
        }
        return n;
    }
    Conn* c = s->conn;
    if (!c || c->phase != Conn::Established)
        return c && c->rxRst ? -wsa::ConnReset : -wsa::NotConn;
    if (c->rxRst)
        return -wsa::ConnReset;
    if (c->rx.empty())
        return c->rxFin ? 0 : -wsa::WouldBlock;
    const int n = std::min(size, int(c->rx.size()));
    std::copy(c->rx.begin(), c->rx.begin() + n, out);
    if (from)
    {
        from->ip = c->rip;
        from->port = c->rport;
    }
    if (!peek)
    {
        c->rx.erase(c->rx.begin(), c->rx.begin() + n);
        if (c->local)
            st.bump();
    }
    return n;
}

int VirtualLan::shutdown(int id, int how)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    Conn* c = s->conn;
    if (s->type != Stream)
        return 0;
    if (!c || c->phase != Conn::Established)
        return -wsa::NotConn;
    if ((how == 1 || how == 2) && !c->txFin)
    {
        c->txFin = true;
        if (c->local && c->peer)
            c->peer->rxFin = true;
        else if (!c->local && !c->rxRst)
            st.sendStreamFrame(*c, xyz::Fin);
        st.bump();
    }
    return 0;
}

int VirtualLan::setOption(int id, wn::Option option, int value)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    switch (option)
    {
    case wn::Option::Broadcast: s->broadcast = value != 0; break;
    case wn::Option::ReuseAddr: s->reuse = value != 0; break;
    case wn::Option::Linger:    s->linger = value; break;
    case wn::Option::RcvBuf:    s->rcvbuf = value; break;
    case wn::Option::SndBuf:    s->sndbuf = value; break;
    default: break;
    }
    return 0;
}

int VirtualLan::getOption(int id, wn::Option option, int* value)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    switch (option)
    {
    case wn::Option::Broadcast: *value = s->broadcast; break;
    case wn::Option::ReuseAddr: *value = s->reuse; break;
    case wn::Option::Linger:    *value = s->linger; break;
    case wn::Option::RcvBuf:    *value = s->rcvbuf; break;
    case wn::Option::SndBuf:    *value = s->sndbuf; break;
    case wn::Option::Error:
        *value = 0;
        if (s->conn && (s->conn->phase == Conn::Refused || s->conn->phase == Conn::Failed))
        {
            *value = s->conn->error;
            s->conn->error = 0;
        }
        break;
    default: *value = 0; break;
    }
    return 0;
}

int VirtualLan::localName(int id, wn::Address* a)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (!s->bound)
        return -wsa::Inval;
    a->port = s->bport;
    a->ip = s->conn ? s->conn->lip : s->bip;
    if (!a->ip && s->hasPeer && !st.local(s->pip))
        a->ip = st.vip;
    return 0;
}

int VirtualLan::peerName(int id, wn::Address* a)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->conn && s->conn->phase == Conn::Established)
    {
        a->ip = s->conn->rip;
        a->port = s->conn->rport;
        return 0;
    }
    if (s->type != Stream && s->hasPeer)
    {
        a->ip = s->pip;
        a->port = s->pport;
        return 0;
    }
    return -wsa::NotConn;
}

int VirtualLan::pending(int id)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    Sock* s = st.sock(id);
    if (!s)
        return -wsa::NotSock;
    if (s->conn)
        return int(s->conn->rx.size());
    return s->queue.empty() ? 0 : int(s->queue.front().data.size());
}

int VirtualLan::poll(wn::PollEntry* entries, int count, int timeoutUs)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    const int64_t until = timeoutUs < 0 ? -1 : nowUs() + timeoutUs;
    for (;;)
    {
        int ready = 0;
        for (int i = 0; i < count; ++i)
        {
            wn::PollEntry& e = entries[i];
            e.ready = 0;
            Sock* s = st.sock(e.id);
            unsigned r = 0;
            if (!s)
                r = wn::Failed;
            else if (s->listening)
                r = s->acceptQueue.empty() ? 0 : wn::Readable;
            else if (s->type != Stream)
                r = wn::Writable | (!s->queue.empty() || s->pendingError ? wn::Readable : 0);
            else if (Conn* c = s->conn)
            {
                if (c->phase == Conn::Refused || c->phase == Conn::Failed)
                    r = wn::Failed;
                else if (c->phase == Conn::Established)
                {
                    if (!c->rx.empty() || c->rxFin || c->rxRst)
                        r |= wn::Readable;
                    if (c->rxRst)
                        r |= wn::Failed;
                    else if (!c->txFin && (!c->local || (c->peer && c->peer->rx.size() < LocalCap)))
                        r |= wn::Writable;
                }
            }
            e.ready = r & (e.want | wn::Failed);
            ready += e.ready != 0;
        }
        if (ready || timeoutUs == 0)
            return ready;
        if (until < 0)
        {
            st.changed.wait();
            continue;
        }
        const int64_t left = until - nowUs();
        if (left <= 0)
            return 0;
        st.changed.waitFor(uint32_t(std::min<int64_t>((left + 999) / 1000, 100)));
    }
}

int VirtualLan::hostName(char* name, int size)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    snprintf(name, size_t(size), "vita-%u-%u", (st.vip >> 8) & 0xff, st.vip & 0xff);
    return 0;
}

int VirtualLan::localInterface(wn::Interface* out)
{
    State& st = *m_state;
    pf::LockGuard guard(st.mutex);
    if (!st.attached())
        return -wsa::NetDown;
    out->ip = st.vip;
    out->netmask = st.mask;
    return 0;
}

}
