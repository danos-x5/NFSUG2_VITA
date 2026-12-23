#ifndef LAUNCHER_ONLINE_WORKER_H_
#define LAUNCHER_ONLINE_WORKER_H_

// Settings' pings, name checks and (with NFSU_UPDATER) update checks and install off the drawing thread.

#include "cfgui.h"
#include "usernames.h"
#ifdef NFSU_UPDATER
#include "../updater/session.h"
#endif
#include <atomic>
#include <mutex>
#include <string>

namespace ug2 { namespace launcher {

class OnlineWorker : public cfgui::OnlineNet
{
public:
    // names: its key and checks between the pings, at namesServer; must outlive this. With raceKey (network=vita) the
    // names are claimed at our server, server, with that key, as the game joins with it.
    OnlineWorker(const std::string& server, const std::string& namesServer, const std::string& manifestUrl,
                 OnlineNames* names, const uint8_t* raceKey = nullptr);
    ~OnlineWorker() override;

    void ping() override { m_wantPing.store(true); }
    void checkUpdates() override { m_wantCheck.store(true); }
    Status status() override;
    void install() override;
    Install installStatus() override;
    void cancelInstall() override;
#ifdef NFSU_UPDATER
    // From the main thread once installStatus() is Ready.
    [[noreturn]] void launchUpdater() { m_session.launchHelper(); }
#endif

    struct Thread;

private:
    void run();

    std::string m_server, m_namesServer, m_url;
    bool m_own = false;
    identity::Identity m_key;               // its seed: our server's key for names
    OnlineNames* m_names;
    std::atomic<bool> m_wantPing{ false }, m_wantCheck{ false }, m_wantInstall{ false }, m_quit{ false };
    std::atomic<bool> m_installing{ false }, m_cancelAsked{ false };
    std::mutex m_lock;
    Status m_status;
#ifdef NFSU_UPDATER
    update::Check m_good;               // the last good check, what install() installs
    update::Session m_session;
#endif
    Thread* m_thread = nullptr;
};

}}

#endif
