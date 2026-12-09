// Free roam's network thread: the nfsu2.xyz link, the roam_core session's datagrams (switch kind 1) and timers, and
// the virtual LAN's frames (kinds 3 to 5). Game-thread sends are queued; only this thread touches the socket.
#include "net.h"

#include "relay.h"
#include "txqueue.h"
#include "vlan.h"

#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <winapi/netbackend.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#else
#include <cstdlib>
#include <ctime>
#endif

namespace roam
{

namespace wn = win32::net;

namespace
{

const int64_t  TickEveryUs = 10000;
const uint32_t TurnMs = 4;              // the switch gathers a player's frames for 4 ms
const size_t   ControlMax = 64;
const int64_t  StatsEveryUs = 30000000;

int64_t nowUs()
{
    return int64_t(pf::ticksUs());
}

uint32_t random32()
{
    uint32_t v = 0;
    while (!v)
    {
#ifdef __vita__
        sceKernelGetRandomNumber(&v, sizeof(v));
#else
        arc4random_buf(&v, sizeof(v));
#endif
    }
    return v;
}

int threadMask()
{
#ifdef __vita__
    const int core = NFSU_ROAM_CORE == 3 ? (pf::cores::hasCore3() ? 3 : 2) : NFSU_ROAM_CORE;
    return pf::Thread::Cpu0 << core;
#else
    return pf::Thread::CpuDefault;
#endif
}

// The calling thread's CPU time (us).
uint64_t threadCpuUs()
{
#ifdef __vita__
    SceKernelThreadInfo info;
    info.size = sizeof(info);
    return sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) < 0 ? 0 : info.runClocks;
#else
    timespec t;
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) ? 0 : uint64_t(t.tv_sec) * 1000000u + uint64_t(t.tv_nsec) / 1000u;
#endif
}

// Two frames the same but for their destination (bytes 8-11).
bool sameBut(const uint8_t* a, const uint8_t* b, size_t n)
{
    return !memcmp(a, b, 8) && !memcmp(a + 12, b + 12, n - 12);
}

}

struct Net::Run : VirtualLan::Link, xyz::Link::Sink
{
    Run() : mutex("roam_net"), txMutex("roam_net_tx") {}

    std::unique_ptr<rc_session> session;    // ours, when the game has none
    NetConfig          cfg;
    std::unique_ptr<xyz::Link> link;
    pf::Mutex          mutex;               // the session's (roam_plat_lock)
    pf::Mutex          txMutex;             // the queues below and the status copy; taken last
    pf::Thread*        thread = nullptr;
    std::atomic<bool>  quit{false};
    std::atomic<bool>  up{false};
    std::atomic<uint32_t> liveVip{0};
    State              state = State::Joining;
    uint8_t            refusal = 0;
    bool               everOnline = false;
    int64_t            nextTick = 0;
    TxQueue            tx;
    uint64_t           dropsTold = 0, snapsWas = 0;
    int64_t            nextDropNote = 0;
    std::deque<std::string> controlOut, controlIn;
    xyz::Link::Status  status;
    struct Spent { uint64_t receive = 0, lock = 0, tick = 0, send = 0, cpu = 0; } spent, spentWas;
    xyz::Link::Traffic trafficWas;
    int64_t            statsAt = 0;
    std::vector<uint8_t> bundle;
    std::vector<uint8_t> rx;                // a turn's datagrams, each after its two-byte length, for one take of the lock

    // The turn's datagrams into the session, one lock.
    void received()
    {
        if (rx.empty())
            return;
        const int64_t t0 = nowUs();
        pf::LockGuard guard(mutex);
        const int64_t t1 = nowUs();
        for (size_t at = 0; at + 2 <= rx.size() && state == State::Online;)
        {
            const size_t n = size_t(rx[at]) << 8 | rx[at + 1];
            xyz::Head h;
            xyz::getHead(rx.data() + at + 2, int(n), &h);
            rc_receive(s(), h.src, h.srcPort, rx.data() + at + 2 + xyz::Header, int(n) - xyz::Header, t1);
            at += 2 + n;
        }
        rx.clear();
        spent.lock += uint64_t(t1 - t0);
        spent.receive += uint64_t(nowUs() - t1);
    }

    rc_session* s() { return cfg.external ? cfg.external : session.get(); }

    static int entry(void* argument)
    {
        static_cast<Run*>(argument)->loop();
        return 0;
    }

    bool queue(const uint8_t* frame, int size, bool stream)
    {
        if (!up.load() || size < xyz::Header || size > xyz::MaxFrame)
            return false;
        bool ok, tell = false;
        TxQueue::Drops d;
        {
            pf::LockGuard guard(txMutex);
            ok = tx.push(frame, size_t(size), stream);
            d = tx.drops();
            const int64_t now = nowUs();
            if (d.others + d.lan != dropsTold && now >= nextDropNote)
            {
                dropsTold = d.others + d.lan;
                nextDropNote = now + 1000000;
                tell = true;
            }
        }
        if (tell)
            pf::logInfo("roam net: the link's queue was full: %llu LAN frames and %llu free-roam frames other than car "
                        "states dropped so far (%llu car states)", (unsigned long long)d.lan, (unsigned long long)d.others,
                        (unsigned long long)d.snaps);
        return ok;
    }

    // VirtualLan::Link
    void datagram(const uint8_t* frame, int size) override { queue(frame, size, false); }
    bool stream(const uint8_t* frame, int size) override { return queue(frame, size, true); }

    static void ioSend(void* user, uint32_t ip, uint16_t port, const uint8_t* buf, int len)
    {
        Run* r = static_cast<Run*>(user);
        if (len <= 0 || len > xyz::MaxPayload)
            return;
        uint8_t f[xyz::MaxFrame];
        xyz::Head h;
        h.kind = xyz::Udp;
        h.src = r->liveVip.load();
        h.dst = ip;
        h.srcPort = r->s()->conf.port;
        h.dstPort = port;
        xyz::putHead(f, h);
        memcpy(f + xyz::Header, buf, size_t(len));
        r->queue(f, xyz::Header + len, false);
    }

    static void ioEvent(void* user, int ev, int peer, const char* text)
    {
        Run* r = static_cast<Run*>(user);
        if (r->cfg.event)
            r->cfg.event(r, ev, peer, text);
        else
            pf::logInfo("roam: %s", text);
    }

    void installIo()
    {
        rc_io io;
        memset(&io, 0, sizeof(io));
        io.user = this;
        io.send = &ioSend;
        io.event = &ioEvent;
        s()->io = io;
    }

    // xyz::Link::Sink, on this thread inside link->turn.
    void online_(uint32_t vip, uint32_t mask)
    {
        {
            pf::LockGuard guard(mutex);
            if (cfg.external)
            {
                rc_session* x = cfg.external;
                x->conf.hub_ip = xyz::HubIp;
                x->conf.hub_port = xyz::HubPort;
                x->conf.max_players = cfg.maxPlayers;
                x->conf.discovery = 0;
            }
            else if (!everOnline)
            {
                rc_config c;
                memset(&c, 0, sizeof(c));
                c.self_id = cfg.selfId ? cfg.selfId : random32();
                c.port = RC_DEFAULT_PORT;
                c.room = cfg.room;
                snprintf(c.name, sizeof(c.name), "%s", cfg.link.name.c_str());
                c.platform = RC_PLAT_VITA;
                c.max_players = cfg.maxPlayers;
                c.rate_hz = 20;
                c.snap_states = 1;
                c.hub_ip = xyz::HubIp;
                c.hub_port = xyz::HubPort;
                c.links = cfg.links;
                c.lobbies = cfg.lobbies;
                rc_io io;
                memset(&io, 0, sizeof(io));
                io.user = this;
                io.send = &ioSend;
                io.event = &ioEvent;
                rc_session_init(session.get(), &c, &io);
            }
            liveVip.store(vip);
            up.store(true);
            state = State::Online;
            everOnline = true;
            nextTick = nowUs();
        }
        if (cfg.lan)
            cfg.lan->attach(this, vip, mask);
    }

    void online(uint32_t vip, uint32_t mask, bool) override { online_(vip, mask); }

    void offline() override
    {
        up.store(false);
        if (cfg.lan)
            cfg.lan->detach();
        {
            pf::LockGuard guard(txMutex);
            tx.clear();
        }
        pf::LockGuard guard(mutex);
        if (state == State::Online)
            state = State::Joining;
    }

    void frame(const uint8_t* f, size_t size) override
    {
        xyz::Head h;
        if (!xyz::getHead(f, int(size), &h))
            return;
        if (h.kind == xyz::Udp)
        {
            if (h.dst != liveVip.load())
                return;
            rx.push_back(uint8_t(size >> 8));
            rx.push_back(uint8_t(size));
            rx.insert(rx.end(), f, f + size);
            return;
        }
        if (cfg.lan && (h.kind == xyz::LanUdp || h.kind == xyz::LanTcp || h.kind == xyz::LanIcmp))
            cfg.lan->receive(f, int(size));
    }

    void peerGone(uint32_t vip) override
    {
        if (cfg.lan)
            cfg.lan->playerGone(vip);
    }

    void control(const json::Value&, const std::string& raw) override
    {
        pf::LockGuard guard(txMutex);
        if (controlIn.size() >= ControlMax)
            controlIn.pop_front();
        controlIn.push_back(raw);
    }

    void drain()
    {
        std::vector<uint8_t> out;
        std::deque<std::string> texts;
        {
            pf::LockGuard guard(txMutex);
            tx.swap(out);
            if (up.load())
                texts.swap(controlOut);
        }
        const int64_t t0 = nowUs();
        link->hold();
        for (const std::string& t : texts)
            link->sendText(t);
        if (link->bundles())
            sendBundled(out);
        else
            for (size_t at = 0; at + 2 <= out.size();)
            {
                const size_t n = size_t(out[at]) << 8 | out[at + 1];
                link->sendBinary(out.data() + at + 2, n);
                at += 2 + n;
            }
        link->flush();
        spent.send += uint64_t(nowUs() - t0);
    }

    // th0mk's TxBundle: same datagrams share an entry; one frame alone.
    void sendBundled(const std::vector<uint8_t>& out)
    {
        struct Entry { size_t at, n; std::vector<uint32_t> dst; };
        std::vector<Entry> e;
        std::map<uint32_t, size_t> last;
        for (size_t at = 0; at + 2 <= out.size();)
        {
            const size_t n = size_t(out[at]) << 8 | out[at + 1];
            const uint8_t* f = out.data() + at + 2;
            const uint32_t dst = xyz::get32(f + 8);
            bool joined = false;
            if (f[0] == xyz::Udp && dst != xyz::Broadcast)
            {
                auto l = last.find(dst);
                for (size_t i = l == last.end() ? 0 : l->second + 1; i < e.size() && !joined; ++i)
                {
                    Entry& x = e[i];
                    const uint8_t* g = out.data() + x.at;
                    if (x.n == n && g[0] == xyz::Udp && x.dst[0] != xyz::Broadcast && int(x.dst.size()) < xyz::BundleDests && sameBut(g, f, n))
                    {
                        x.dst.push_back(dst);
                        last[dst] = i;
                        joined = true;
                    }
                }
            }
            if (!joined)
            {
                last[dst] = e.size();
                e.push_back({ at + 2, n, { dst } });
            }
            at += 2 + n;
        }
        if (e.size() == 1 && e[0].dst.size() == 1)
        {
            link->sendBinary(out.data() + e[0].at, e[0].n);
            return;
        }
        unsigned frames = 0;
        bundle.assign({ xyz::Bundle, 0, 0, 0 });
        for (const Entry& x : e)
        {
            const size_t k = x.dst.size() > 1 ? x.dst.size() : 0, need = 4 + 4 * k + x.n;
            if (bundle.size() > 4 && bundle.size() + need > xyz::BundleMax)
            {
                link->sendBinary(bundle.data(), bundle.size(), frames);
                bundle.assign({ xyz::Bundle, 0, 0, 0 });
                frames = 0;
            }
            const uint8_t head[4] = { uint8_t(k), 0, uint8_t(x.n >> 8), uint8_t(x.n) };
            bundle.insert(bundle.end(), head, head + 4);
            for (size_t j = 0; j < k; ++j)
            {
                uint8_t d[4];
                xyz::put32(d, x.dst[j]);
                bundle.insert(bundle.end(), d, d + 4);
            }
            bundle.insert(bundle.end(), out.data() + x.at, out.data() + x.at + x.n);
            frames += unsigned(x.dst.size());
        }
        if (bundle.size() > 4)
            link->sendBinary(bundle.data(), bundle.size(), frames);
    }

    // Every 30 s: this thread's time and the link's traffic.
    void stats(int64_t now)
    {
        if (!statsAt)
        {
            statsAt = now;
            spent.cpu = threadCpuUs();
            spentWas = spent;
            trafficWas = link->traffic();
            return;
        }
        if (now - statsAt < StatsEveryUs)
            return;
        spent.cpu = threadCpuUs();
        const xyz::Link::Traffic& t = link->traffic();
        const double s = double(now - statsAt) / 1e6, ms = 1e-3;
        const Spent d = { spent.receive - spentWas.receive, spent.lock - spentWas.lock, spent.tick - spentWas.tick,
                          spent.send - spentWas.send, spent.cpu - spentWas.cpu };
        const uint64_t rest = d.cpu > d.receive + d.tick + d.send ? d.cpu - d.receive - d.tick - d.send : 0;
        pf::logInfo("roam net: %.0f s: cpu %.0f ms (%.1f %% of one core): datagrams decoded %.0f ms, the session's lock waited "
                    "%.0f ms, ticks %.0f ms, sends %.0f ms, the rest (reads, TLS, polls) %.0f ms; in %.0f messages/s (%.0f bundles), "
                    "%.0f frames/s, %.1f KB/s; out %.0f messages/s (%.0f bundles), %.0f frames/s, %.1f KB/s", s, d.cpu * ms,
                    d.cpu / s / 1e4, d.receive * ms, d.lock * ms, d.tick * ms, d.send * ms, rest * ms,
                    (t.msgsIn - trafficWas.msgsIn) / s, (t.bundlesIn - trafficWas.bundlesIn) / s, (t.framesIn - trafficWas.framesIn) / s,
                    (t.bytesIn - trafficWas.bytesIn) / s / 1024, (t.msgsOut - trafficWas.msgsOut) / s,
                    (t.bundlesOut - trafficWas.bundlesOut) / s, (t.framesOut - trafficWas.framesOut) / s,
                    (t.bytesOut - trafficWas.bytesOut) / s / 1024);
        uint64_t snaps;
        {
            pf::LockGuard guard(txMutex);
            snaps = tx.drops().snaps;
        }
        if (snaps != snapsWas)
            pf::logInfo("roam net: %llu old car states dropped from the link's full queue in %.0f s",
                        (unsigned long long)(snaps - snapsWas), s);
        snapsWas = snaps;
        statsAt = now;
        spentWas = spent;
        trafficWas = t;
    }

    // Test aid: free_roam_test_net_stall "P,S" stalls S ms each P.
    void stall()
    {
#ifdef DEV_TOOLS
        static int period = -1, length = 0;
        static int64_t next = 0;
        if (period < 0 && sscanf(NFSU_DEV_STRING("free_roam_test_net_stall", ""), "%d,%d", &period, &length) != 2)
            period = 0;
        if (period <= 0 || length <= 0 || nowUs() < next)
            return;
        next = nowUs() + int64_t(period) * 1000;
        pf::sleepMs(uint32_t(length));
#endif
    }

    void loop()
    {
        while (!quit.load())
        {
            stall();
            if (cfg.lan)
                link->setLan(cfg.lan->lanOpen(), cfg.lan->udpPorts());
            link->turn(TurnMs);
            received();
            drain();
            const int64_t now = nowUs();
            {
                pf::LockGuard guard(mutex);
                if (state == State::Online && now >= nextTick)
                {
                    rc_tick(s(), now);
                    nextTick = now + TickEveryUs;
                    spent.tick += uint64_t(nowUs() - now);
                }
                const xyz::Link::Status& st = link->status();
                if (st.phase == xyz::Phase::Removed && state != State::Refused)
                {
                    state = State::Refused;
                    refusal = st.closeCode == xyz::CloseKicked ? relay::Kicked
                            : st.closeCode == xyz::CloseBanned ? relay::Banned : relay::BadName;
                }
                else if (!everOnline && st.failures >= unsigned(cfg.failAfter) && state == State::Joining)
                {
                    state = State::Failed;
                    pf::logInfo("roam: no link to %s after %u tries", cfg.link.host.c_str(), st.failures);
                }
            }
            drain();
            if (cfg.lan)
                cfg.lan->tick(nowUs());
            if (state == State::Online)
                stats(nowUs());
            pf::LockGuard guard(txMutex);
            status = link->status();
        }
    }
};

int Net::start(const NetConfig& config)
{
    if (m_run)
        return -wn::wsa::Already;
    if (const int r = wn::acquire(wn::platformBackend()))
        return r;
    Run* r = new Run();
    r->cfg = config;
    if (!config.external)
        r->session.reset(new rc_session());
    else
        r->installIo();
    r->link.reset(new xyz::Link(config.link, r));
    r->link->setAbort(&r->quit);
    r->thread = new pf::Thread("roam_net", &Run::entry, r, pf::Thread::PriorityNormal, 256 * 1024, threadMask());
    m_run = r;
    pf::logInfo("roam: free roam's link to %s%s as \"%s\"%s", config.link.host.c_str(),
                config.link.secure ? "" : " (no TLS)", config.link.name.c_str(),
                config.link.claim.empty() ? "" : ", with its claimed name's passphrase");
    r->thread->start();
    return 0;
}

void Net::stop()
{
    Run* r = m_run;
    if (!r)
        return;
    r->quit.store(true);
    r->link->interrupt();
    r->thread->join();
    delete r->thread;
    {
        pf::LockGuard guard(r->mutex);
        if (r->state == State::Online || r->cfg.external)
            rc_shutdown(r->s(), 0);
    }
    r->drain();
    r->link->close("closed");
    if (r->cfg.lan)
        r->cfg.lan->detach();
    wn::release(wn::platformBackend());
    m_run = nullptr;
    delete r;
}

State Net::state() const
{
    if (!m_run)
        return State::Off;
    pf::LockGuard guard(m_run->mutex);
    return m_run->state;
}

uint8_t Net::refusal() const
{
    if (!m_run)
        return 0;
    pf::LockGuard guard(m_run->mutex);
    return m_run->refusal;
}

xyz::Link::Status Net::linkStatus() const
{
    if (!m_run)
        return xyz::Link::Status();
    pf::LockGuard guard(m_run->txMutex);
    return m_run->status;
}

bool Net::lanUp() const
{
    return m_run && m_run->up.load() && m_run->cfg.lan;
}

uint32_t Net::vip() const
{
    return m_run && m_run->up.load() ? m_run->liveVip.load() : 0;
}

void Net::sendControl(const std::string& json)
{
    if (!m_run)
        return;
    pf::LockGuard guard(m_run->txMutex);
    if (m_run->controlOut.size() < ControlMax)
        m_run->controlOut.push_back(json);
}

std::vector<std::string> Net::takeControl()
{
    std::vector<std::string> out;
    if (!m_run)
        return out;
    pf::LockGuard guard(m_run->txMutex);
    out.assign(m_run->controlIn.begin(), m_run->controlIn.end());
    m_run->controlIn.clear();
    return out;
}

void Net::lock()
{
    if (m_run)
        m_run->mutex.lock();
}

void Net::unlock()
{
    if (m_run)
        m_run->mutex.unlock();
}

rc_session* Net::session()
{
    return m_run && m_run->state == State::Online ? m_run->s() : nullptr;
}

}
