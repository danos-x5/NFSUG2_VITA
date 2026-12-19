// How many play in each world: nfsu2.xyz's /players?rooms=, one GET at a time on its own thread.
#include "worldcounts.h"

#include "worlds.h"

#include <platform/log.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <platform/tls.h>

#include <atomic>

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif

namespace roam { namespace xyz
{

namespace
{

const size_t AnswerMax = 16384;

int threadMask()
{
#ifdef __vita__
    return NFSU_ROAM_CORE == 1 ? pf::Thread::CpuAll : pf::Thread::Cpu2;
#else
    return pf::Thread::CpuDefault;
#endif
}

}

bool fetchCounts(const CountsServer& server, const std::vector<uint32_t>& rooms, std::vector<int>* counts, std::string* why)
{
    const uint64_t until = pf::ticksUs() / 1000 + server.timeoutMs;
    pf::tls::Stream s;
    if (!s.open(server.host.c_str(), server.port, server.secure, server.timeoutMs, *why))
        return false;
    const std::string ask = worlds::countsRequest(server.host, server.port, server.secure, worlds::countsPath(rooms), server.userAgent);
    if (!s.write(ask.data(), ask.size(), server.timeoutMs))
    {
        *why = "the request was not sent";
        return false;
    }
    std::string in, body;
    int status = 0;
    char buf[2048];
    for (;;)
    {
        const uint64_t now = pf::ticksUs() / 1000;
        if (now >= until)
        {
            *why = "no answer in time";
            return false;
        }
        const int n = s.read(buf, sizeof(buf));
        if (n > 0)
            in.append(buf, size_t(n));
        const int whole = worlds::httpAnswer(in, n < 0, &status, &body);
        if (whole < 0 || in.size() > AnswerMax)
        {
            *why = "a broken answer";
            return false;
        }
        if (whole > 0)
            break;
        if (n == 0)
            s.waitReadable(uint32_t(until - now));
    }
    if (status != 200)
    {
        *why = "HTTP " + std::to_string(status);
        return false;
    }
    if (!worlds::countsOf(body, rooms.size(), counts))
    {
        *why = "no counts in the answer";
        return false;
    }
    return true;
}

struct WorldCounts::Impl
{
    Impl() : mutex("world_counts") {}

    pf::Mutex mutex;
    pf::Thread* thread = nullptr;
    std::atomic<bool> running{false};
    CountsServer server;
    std::vector<uint32_t> asked, rooms;
    std::vector<int> counts;
    uint32_t answers = 0;

    static int entry(void* argument)
    {
        static_cast<Impl*>(argument)->run();
        return 0;
    }

    void run()
    {
        std::vector<int> got;
        std::string why;
        const int64_t t0 = int64_t(pf::ticksUs());
        if (fetchCounts(server, asked, &got, &why))
        {
            pf::LockGuard guard(mutex);
            rooms = asked;
            counts = got;
            ++answers;
            pf::logInfo("roam: world counts from %s in %d ms", server.host.c_str(), int((int64_t(pf::ticksUs()) - t0) / 1000));
        }
        else
            pf::logInfo("roam: no world counts from %s: %s", server.host.c_str(), why.c_str());
        running.store(false);
    }

    void reap()
    {
        if (!thread)
            return;
        thread->join();
        delete thread;
        thread = nullptr;
    }
};

WorldCounts::WorldCounts() : m_impl(new Impl()) {}

WorldCounts::~WorldCounts()
{
    finish();
    delete m_impl;
}

bool WorldCounts::ask(const CountsServer& server, const std::vector<uint32_t>& rooms)
{
    if (m_impl->running.load() || server.host.empty() || rooms.empty())
        return false;
    m_impl->reap();
    m_impl->server = server;
    m_impl->asked = rooms;
    m_impl->running.store(true);
    m_impl->thread = new pf::Thread("roam_worlds", &Impl::entry, m_impl, pf::Thread::PriorityLow, 128 * 1024, threadMask());
    m_impl->thread->start();
    return true;
}

uint32_t WorldCounts::last(std::vector<uint32_t>* rooms, std::vector<int>* counts)
{
    pf::LockGuard guard(m_impl->mutex);
    *rooms = m_impl->rooms;
    *counts = m_impl->counts;
    return m_impl->answers;
}

bool WorldCounts::busy()
{
    return m_impl->running.load();
}

void WorldCounts::finish()
{
    m_impl->reap();
}

}}
