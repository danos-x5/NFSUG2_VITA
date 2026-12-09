#ifndef CLOUD_UPLOADER_H_
#define CLOUD_UPLOADER_H_

// The game's cloud uploads: a save marks the folder pending, then it goes up from a thread of its own once saves
// are quiet, retried while offline.

#include "vault.h"
#include <platform/sync.h>
#include <atomic>
#include <memory>

namespace ug2 { namespace cloud {

class Uploader
{
public:
    struct Options
    {
        std::string folder;
        std::string passphrase;         // as typed; wiped once the keys are made
        Server server;
        std::string userAgent = "NFSU2VITA";
        uint32_t quietMs = 3000;        // after the last save before the upload
        uint32_t firstRetryMs = 30000;  // doubled after each failure, up to maxRetryMs
        uint32_t maxRetryMs = 300000;
        uint32_t startRetryMs = 20000;  // a pending upload from before this run is tried this long after start
        int cpuMask = 0;
        int priority = 160;
        Random random = nullptr;
        bool (*netUp)() = nullptr;      // null: the network needs no start
        void (*netDown)() = nullptr;
        std::unique_ptr<Transport> transport;   // null: StreamTransport to server
    };

    explicit Uploader(Options options);
    ~Uploader();
    void start();
    // Any thread, at once: a save file was committed.
    void saved();
    void stop();

    unsigned attempts() const { return m_attempts.load(); }
    Result last() const { return Result(m_last.load()); }
    bool blocked() const { return m_blocked.load(); }

private:
    static int entry(void* self);
    int run();
    void attempt();
    bool drain();

    Options m_o;
    pf::Semaphore m_wake;
    std::unique_ptr<pf::Thread> m_thread;
    std::atomic<bool> m_stop{false};
    std::atomic<unsigned> m_attempts{0};
    std::atomic<int> m_last{int(Result::InSync)};
    std::atomic<bool> m_blocked{false};
    std::unique_ptr<Keys> m_keys;
    uint32_t m_retryMs = 0;             // 0: no retry due
    uint32_t m_backoffMs = 0;
};

}}

#endif
