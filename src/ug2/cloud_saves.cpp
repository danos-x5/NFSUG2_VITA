// The game's cloud saves (cloud_saves.h).

#include "cloud_saves.h"
#include "../cloud/folder.h"
#include <lib/file.h>
#include <platform/config.h>
#include <platform/log.h>
#ifdef NFSU_CLOUD_UPLOAD
#include "../cloud/uploader.h"
#include "../roam/xyzphrase.h"
#include "online_identity.h"
#include <platform/cores.h>
#include <platform/switches.h>
#include <winapi/netbackend.h>
#endif

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif

namespace ug2 { namespace cloud {

namespace
{

#ifdef NFSU_CLOUD_UPLOAD
Uploader* s_uploader = nullptr;

void committed()
{
    s_uploader->saved();
}

bool netUp()
{
    return win32::net::acquire(win32::net::platformBackend()) == 0;
}

void netDown()
{
    win32::net::release(win32::net::platformBackend());
}

// Free roam's network core.
int cpuMask()
{
#ifdef __vita__
    const int core = NFSU_ROAM_CORE == 3 ? (pf::cores::hasCore3() ? 3 : 2) : NFSU_ROAM_CORE;
    return pf::Thread::Cpu0 << core;
#else
    return pf::Thread::CpuDefault;
#endif
}

void startUploads(const std::string& folder)
{
    if (!pf::Config::getBool("online_features", true))
    {
        pf::logInfo("cloud saves: online features are off: saves are not uploaded this run");
        return;
    }
    Uploader::Options o;
    o.passphrase = pf::Config::getString("revived_passphrase", "");
    if (roam::xyz::phrase(o.passphrase).empty())
    {
        pf::logInfo("cloud saves: no passphrase: saves are not uploaded this run");
        return;
    }
    if (!parseServer(NFSU_DEV_STRING("cloud_saves_server", "nfsu2.xyz"), &o.server))
    {
        pf::logError("cloud saves: %s is no server: saves are not uploaded this run", ServerKey);
        return;
    }
    o.folder = folder;
    o.userAgent = "NFSU2VITA/" NFSU_VERSION;
    o.cpuMask = cpuMask();
    o.random = &identity::systemRandom;
    o.netUp = &netUp;
    o.netDown = &netDown;
    s_uploader = new Uploader(std::move(o));
    s_uploader->start();
    win32::File::s_saveCommitted = &committed;
    pf::logInfo("cloud saves: each save goes up in the background");
}
#endif

}

void configureGame(const std::string& dataFolder)
{
#ifndef NFSU_XYZ_ACCOUNTS
    (void)dataFolder;
    return;
#endif
    if (!pf::Config::getBool("cloud_saves", false))
        return;
    Session session;
    if (!readSession(dataFolder, &session))
    {
        pf::logError("cloud saves: on, but the launcher named no folder for this run: the usual save folder is used and "
                     "nothing is uploaded");
        return;
    }
    const std::string folder = dataFolder + "/" + RootName + "/" + session.folder;
    makeFolders(folder + "/");
    win32::File::setSaveDirectory((folder + "/").c_str());
    pf::logInfo("cloud saves: on for %s: the save folder is %s", session.name.c_str(), folder.c_str());
#ifdef NFSU_CLOUD_UPLOAD
    startUploads(folder);
#else
    pf::logInfo("cloud saves: this build has no TLS: saves go up at the next start");
#endif
}

}}
