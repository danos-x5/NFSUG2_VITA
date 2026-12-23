#include "carwork.h"

#include <platform/cores.h>
#include <platform/sync.h>
#include <platform/switches.h>
#include <platform/time.h>

#include <atomic>

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif

namespace roam { namespace work
{

namespace
{

struct Worker
{
    pf::Mutex   mutex{"car_work"};
    pf::CondVar asked{"car_work", mutex};
    pf::CondVar ended{"car_work_end", mutex};
    pf::Thread  thread{"car_work", &entry, this, pf::Thread::PriorityLow, 32 * 1024,
                       NFSU_ROAM_CORE == 2 ? pf::cores::mask(pf::cores::Io)
                                           : int(pf::Thread::Cpu0) << pf::cores::roamCore(NFSU_ROAM_CORE)};
    Job*        first = nullptr;            // under mutex
    Job*        last = nullptr;
    std::atomic<int> kind{-1}, waiting{0};

    static int entry(void* self)
    {
        static_cast<Worker*>(self)->run();
        return 0;
    }

    void run()
    {
        for (;;)
        {
            Job* job;
            {
                pf::LockGuard guard(mutex);
                while (!first)
                    asked.wait();
                job = first;
                first = job->next;
            }
            waiting.fetch_sub(1, std::memory_order_relaxed);
            kind.store(job->kind, std::memory_order_relaxed);
            testDelay();
            job->started = pf::ticksUs();
            job->begun.store(true, std::memory_order_release);
            job->make(job);
            job->ended = pf::ticksUs();
            kind.store(-1, std::memory_order_relaxed);
            pf::LockGuard guard(mutex);
            job->done.store(true, std::memory_order_release);
            ended.signal();
        }
    }
};

Worker* s_worker;

}

void post(Job* job)
{
    if (!s_worker)
    {
        s_worker = new Worker();
        s_worker->thread.start();
    }
    job->posted = pf::ticksUs();
    s_worker->waiting.fetch_add(1, std::memory_order_relaxed);
    pf::LockGuard guard(s_worker->mutex);
    (s_worker->first ? s_worker->last->next : s_worker->first) = job;
    s_worker->last = job;
    s_worker->asked.signal();
}

#ifdef DEV_TOOLS
void testDelay()
{
    static const int s_ms = NFSU_DEV_INT("free_roam_test_work_ms", 0);
    static std::atomic<uint32_t> s_seed{0x2545f491u};
    if (s_ms <= 0)
        return;
    const uint32_t r = s_seed.fetch_add(0x9e3779b9u, std::memory_order_relaxed) * 0x85ebca6bu;
    if ((r >> 28) < 6)
        pf::sleepMs((r >> 8) % uint32_t(s_ms + 1));
}
#endif

uint32_t wait(Job* job)
{
    if (ended(job))
        return 0;
    const uint64_t start = pf::ticksUs();
    pf::LockGuard guard(s_worker->mutex);
    while (!job->done.load(std::memory_order_relaxed))
        s_worker->ended.wait();
    return uint32_t(pf::ticksUs() - start);
}

int running(int* waiting)
{
    *waiting = s_worker ? s_worker->waiting.load(std::memory_order_relaxed) : 0;
    return s_worker ? s_worker->kind.load(std::memory_order_relaxed) : -1;
}

void state(const Job* job, RoamJob* out)
{
    *out = RoamJob();
    if (!job)
        return;
    out->posted = int64_t(job->posted);
    out->state = ended(job) ? ROAM_JOB_DONE : job->begun.load(std::memory_order_acquire) ? ROAM_JOB_RUNNING : ROAM_JOB_QUEUED;
    if (out->state >= ROAM_JOB_RUNNING)
        out->started = int64_t(job->started);
    if (out->state == ROAM_JOB_DONE)
        out->ended = int64_t(job->ended);
}

}}

