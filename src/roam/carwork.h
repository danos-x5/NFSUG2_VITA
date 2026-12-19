#ifndef ROAM_CARWORK_H_
#define ROAM_CARWORK_H_

// One thread for other players' cars' buffer work (core 2, or core 3 where that is open): jobs in the order posted.
// A job writes buffers of its own only: no guest registers, globals, allocator or lock, and no logging. The ride job
// (ridework.cpp) also reads the part database and constant game data, which nothing changes while it runs.

#include "cartimeline.h"

#include <atomic>
#include <cstdint>

namespace roam { namespace work
{

struct Job
{
    void (*make)(Job*);
    Job* next = nullptr;
    uint64_t posted = 0, started = 0, ended = 0;    // pf::ticksUs
    std::atomic<bool> begun{false}, done{false};
    int kind = 0;                                   // ROAM_WORK_* (cartimeline.h)

    explicit Job(void (*f)(Job*), int k = 0) : make(f), kind(k) {}
    uint32_t us() const { return uint32_t(ended - started); }
    uint32_t queued() const { return uint32_t(started - posted); }
};

// Game thread.
void post(Job* job);
inline bool ended(const Job* job) { return job->done.load(std::memory_order_acquire); }
// The time waited (us).
uint32_t wait(Job* job);
// The running job's kind, -1 none; jobs waiting.
int running(int* waiting);
// A job's ROAM_JOB_* state and times.
void state(const Job* job, RoamJob* out);

#ifdef DEV_TOOLS
// free_roam_test_work_ms: a random sleep, as on starved core 2.
void testDelay();
#else
inline void testDelay() {}
#endif

}}

#endif
