// An install step's items made ahead by worker threads and taken in order by the calling one.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <functional>
#include <vector>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#else
#include <chrono>
#include <thread>
#endif

namespace ug2 { namespace carpack {

class Workers
{
public:
    typedef std::function<void(size_t item)> Make;
    // maker() gives each thread its own Make (files, buffers). At most window items are made ahead of done().
    Workers(size_t items, unsigned threads, size_t window, const char* name, std::function<Make()> maker)
        : m_ready(items), m_window(std::max<size_t>(1, window)), m_maker(std::move(maker))
    {
        for (unsigned i = 0; i < threads && i < items; ++i)
        {
#ifdef __vita__
            const SceUID id = sceKernelCreateThread(name, entry, 0x10000100, 512 * 1024, 0, 0, nullptr);
            Workers* self = this;
            if (id >= 0 && sceKernelStartThread(id, sizeof(self), &self) >= 0)
                m_threads.push_back(id);
            else if (id >= 0)
                sceKernelDeleteThread(id);
#else
            (void)name;
            m_threads.emplace_back([this] { work(); });
#endif
        }
    }
    ~Workers() { stop(); }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    // Until the item is made; made here when no thread started.
    void wait(size_t item)
    {
        if (m_threads.empty())
        {
            if (!m_own)
                m_own = m_maker();
            m_own(item);
            return;
        }
        while (!m_ready[item].load(std::memory_order_acquire))
            rest();
    }
    // The caller needs the items up to this one no more.
    void done(size_t item) { m_done.store(item + 1, std::memory_order_release); }
    void stop()
    {
        m_stop = true;
#ifdef __vita__
        for (SceUID id : m_threads)
        {
            sceKernelWaitThreadEnd(id, nullptr, nullptr);
            sceKernelDeleteThread(id);
        }
#else
        for (std::thread& t : m_threads)
            t.join();
#endif
        m_threads.clear();
    }

private:
    static void rest()
    {
#ifdef __vita__
        sceKernelDelayThread(200);
#else
        std::this_thread::sleep_for(std::chrono::microseconds(200));
#endif
    }
#ifdef __vita__
    static int entry(SceSize, void* argument)
    {
        (*static_cast<Workers* const*>(argument))->work();
        return 0;
    }
#endif
    void work()
    {
        const Make make = m_maker();
        for (;;)
        {
            const size_t item = m_next++;
            if (item >= m_ready.size())
                return;
            while (item >= m_done.load(std::memory_order_acquire) + m_window && !m_stop.load())
                rest();
            if (m_stop.load())
                return;
            make(item);
            m_ready[item].store(true, std::memory_order_release);
        }
    }

    std::vector<std::atomic<bool>> m_ready;
    const size_t m_window;
    std::function<Make()> m_maker;
    Make m_own;
    std::atomic<size_t> m_next{ 0 }, m_done{ 0 };
    std::atomic<bool> m_stop{ false };
#ifdef __vita__
    std::vector<SceUID> m_threads;
#else
    std::vector<std::thread> m_threads;
#endif
};

} }
