// Settings' worker: a relay ping and the update manifest when asked, and the install of the update it offers.

#include "online_worker.h"
#include <cstring>
#include "net_name.h"
#include "net.h"
#include "net_names.h"
#include "net_ping.h"
#ifdef NFSU_UPDATER
#include "../updater/session.h"
#endif
#include <platform/log.h>
#include <psp2/kernel/threadmgr.h>

namespace ug2 { namespace launcher {

namespace
{

const char CaFile[] = "app0:launcher/cacert.pem";
const int PingTimeoutMs = 2000;
const long XyzPingTimeoutMs = 6000;
#ifdef NFSU_UPDATER
const long CheckTimeoutMs = 8000;
#endif

}

struct OnlineWorker::Thread
{
    OnlineWorker* self;
    SceUID id = -1;

    static int entry(unsigned, void* argp)
    {
        (*static_cast<Thread**>(argp))->self->run();
        return sceKernelExitThread(0);
    }
};

OnlineWorker::OnlineWorker(const std::string& server, const std::string& namesServer, const std::string& manifestUrl,
                           OnlineNames* names, const uint8_t* raceKey)
    : m_server(server), m_namesServer(namesServer), m_url(manifestUrl), m_names(names)
{
    m_own = raceKey && !m_server.empty();
    if (m_own)
        memcpy(m_key.seed, raceKey, sizeof(m_key.seed));
    m_status.xyz = m_server.empty();
    m_thread = new Thread{ this };
    m_thread->id = sceKernelCreateThread("online_worker", &Thread::entry, 0x10000100, 256 * 1024, 0, 0, nullptr);
    if (m_thread->id < 0 || sceKernelStartThread(m_thread->id, sizeof(Thread*), &m_thread) < 0)
    {
        pf::logError("launcher: the online worker did not start (0x%08x)", unsigned(m_thread->id));
        if (m_thread->id >= 0)
            sceKernelDeleteThread(m_thread->id);
        m_thread->id = -1;
    }
}

OnlineWorker::~OnlineWorker()
{
    m_quit.store(true);
    if (m_thread->id >= 0)
    {
        SceUInt timeout = 12000000;
        if (sceKernelWaitThreadEnd(m_thread->id, nullptr, &timeout) >= 0)
            sceKernelDeleteThread(m_thread->id);
        else
            pf::logError("launcher: the online worker did not stop");
    }
    delete m_thread;
}

cfgui::OnlineNet::Status OnlineWorker::status()
{
    std::lock_guard<std::mutex> hold(m_lock);
    return m_status;
}

void OnlineWorker::install()
{
    m_cancelAsked.store(false);
    m_wantInstall.store(true);
}

void OnlineWorker::cancelInstall()
{
    m_cancelAsked.store(true);
#ifdef NFSU_UPDATER
    m_session.cancel();
#endif
}

cfgui::OnlineNet::Install OnlineWorker::installStatus()
{
    Install install;
#ifndef NFSU_UPDATER
    install.stage = cfgui::UpdateStage::Failed;
    install.error = "this build has no updater";
    return install;
#else
    if (m_wantInstall.load())
        return install;
    install.done = m_session.done();
    install.total = m_session.total();
    switch (m_session.stage())
    {
    case update::Stage::Idle:
    case update::Stage::Download:
        break;
    case update::Stage::Extract:
        install.stage = cfgui::UpdateStage::Extract;
        break;
    case update::Stage::Helper:
        install.stage = cfgui::UpdateStage::Helper;
        break;
    case update::Stage::Ready:
        install.stage = cfgui::UpdateStage::Ready;
        break;
    case update::Stage::Failed:
        install.stage = cfgui::UpdateStage::Failed;
        install.error = m_session.applyError();
        break;
    case update::Stage::Cancelled:
        install.stage = cfgui::UpdateStage::Cancelled;
        break;
    }
    return install;
#endif
}

void OnlineWorker::run()
{
    while (!m_quit.load())
    {
#ifdef NFSU_UPDATER
        if (m_wantInstall.load())
        {
            update::Check check;
            {
                std::lock_guard<std::mutex> hold(m_lock);
                check = m_good;
            }
            m_installing.store(true);
            m_session.startApply(m_url, check);
            m_wantInstall.store(false);
            if (m_cancelAsked.load())
                m_session.cancel();
        }
        if (m_installing.load())
        {
            const update::Stage stage = m_session.stage();
            if (stage != update::Stage::Failed && stage != update::Stage::Cancelled)
            {
                sceKernelDelayThread(20000);
                continue;
            }
            m_installing.store(false);
        }
#endif
        if (m_names->pending())
        {
            m_names->work([&](const std::string& name, const std::string& token) {
                std::string error;
                if (m_quit.load() || !net::start(CaFile, false, &error))
                    return Claim::NoAnswer;
                if (m_own)                  // our server: the name is this Vita's from now on
                {
                    const Claim c = net::claimName(m_server, m_key, name, net::ClaimTimeoutMs);
                    return c == Claim::Yours ? Claim::Free : c;
                }
                return net::checkName(m_namesServer, name, token);
            });
        }
        if (m_wantPing.exchange(false))
        {
            std::string error;
            int ms = 0;
            const bool up = net::start(CaFile, false, &error) &&
                            (m_server.empty() ? net::pingServer(m_namesServer, XyzPingTimeoutMs, &ms)
                                              : net::ping(m_server, PingTimeoutMs, &ms, &error));
            std::lock_guard<std::mutex> hold(m_lock);
            ++m_status.pings;
            m_status.reachable = up;
            m_status.pingMs = ms;
        }
#ifdef NFSU_UPDATER
        if (m_wantCheck.exchange(false))
        {
            const update::Check check = update::checkNow(m_url, CheckTimeoutMs, &m_quit);
            pf::logInfo("launcher: Online tab update check: %s", check.verdict == update::Verdict::Invalid ? check.error.c_str()
                        : check.verdict == update::Verdict::Available ? "an update is available" : "up to date");
            std::lock_guard<std::mutex> hold(m_lock);
            ++m_status.checks;
            m_status.checkError = check.verdict == update::Verdict::Invalid ? check.error : std::string();
            if (check.verdict != update::Verdict::Invalid)
            {
                m_good = check;
                m_status.available = check.verdict == update::Verdict::Available;
                m_status.latest = update::toString(check.manifest.version);
                m_status.notes = check.manifest.notes;
            }
            if (check.verdict != update::Verdict::Invalid && check.manifest.onlineSet && !check.manifest.onlineMin.empty())
            {
                m_status.published = true;
                m_status.values = online::Published{ check.manifest.onlineMin, check.manifest.onlineSet };
            }
        }
#endif
        sceKernelDelayThread(20000);
    }
}

}}
