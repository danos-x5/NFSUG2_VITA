// PS Vita Alive's self-update flow (source/update/update_checker.cpp, MIT, see THIRD_PARTY.md): download, extract to a
// shallow staging folder, install the helper title from app0:updater/, then launch it from the main thread.

#include "session.h"
#include "net.h"
#include "promote.h"
#include "unzip.h"
#include "power_lock.h"
#include "pubkey.h"
#include "game_folder.h"
#include "online_set.h"
#include <platform/log.h>
#include <psp2/appmgr.h>
#include <psp2/io/devctl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ug2 { namespace update {

std::string folder()
{
    return ug2::gameFolder() + "/update";
}

namespace
{

const char CaFile[] = "app0:launcher/cacert.pem";
const std::string VpkPath = folder() + "/NFSU2VITA.vpk";
const std::string JournalPath = folder() + "/updater.log";
const std::string LastJournalPath = folder() + "/updater.last.log";
const std::string OfferedPath = folder() + "/offered.txt";
const char PROMOTE_DIR[] = "ux0:data/nfsu2_vpk";
const char UPDATER_PKG_DIR[] = "ux0:data/nfsu2_updt";
const char UPDATER_EBOOT_SRC[] = "app0:updater/eboot.bin";
const char UPDATER_SFO_SRC[] = "app0:updater/param.sfo";
const uint64_t ExtractMaxBytes = 512ull * 1024 * 1024;
const SceUInt JoinTimeoutUs = 10000000;

void promoteLog(const char* line)
{
    pf::logInfo("update: %s", line);
}

bool fileExists(const std::string& path)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    return sceIoGetstat(path.c_str(), &st) >= 0;
}

std::string readSmallFile(const char* path)
{
    std::string text;
    FILE* f = fopen(path, "rb");
    if (!f)
        return text;
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0 && text.size() < 64 * 1024)
        text.append(buffer, n);
    fclose(f);
    return text;
}

bool removeTree(const std::string& path)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(path.c_str(), &st) < 0)
        return true;
    if (!SCE_S_ISDIR(st.st_mode))
        return sceIoRemove(path.c_str()) >= 0;
    SceUID uid = sceIoDopen(path.c_str());
    if (uid < 0)
        return false;
    bool ok = true;
    SceIoDirent ent;
    while (sceIoDread(uid, &ent) > 0)
    {
        if (strcmp(ent.d_name, ".") == 0 || strcmp(ent.d_name, "..") == 0)
            continue;
        if (!removeTree(path + "/" + ent.d_name))
        {
            ok = false;
            break;
        }
    }
    sceIoDclose(uid);
    return ok && sceIoRmdir(path.c_str()) >= 0;
}

void makeDirs(const std::string& path)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1))
        sceIoMkdir(path.substr(0, at).c_str(), 0777);
    sceIoMkdir(path.c_str(), 0777);
}

bool freeSpace(uint64_t* bytes)
{
    struct
    {
        uint64_t max_size;
        uint64_t free_size;
        uint32_t cluster_size;
        void* unk;
    } info{};
    if (sceIoDevctl("ux0:", 0x3001, nullptr, 0, &info, sizeof(info)) < 0)
        return false;
    *bytes = info.free_size;
    return true;
}

bool extract(const char* vpk, const std::string& dir, const std::atomic<bool>& abort, std::atomic<uint64_t>& done,
             std::atomic<uint64_t>& totalOut, std::string* error)
{
    std::vector<ZipEntry> entries;
    if (!listZip(vpk, ExtractMaxBytes, &entries, error))
        return false;
    uint64_t total = 0, room = 0;
    for (const ZipEntry& e : entries)
        total += e.size;
    totalOut.store(total);
    if (!freeSpace(&room) || room < total + 8 * 1024 * 1024)
    {
        *error = "not enough free space on ux0: to unpack the update";
        return false;
    }
    return unzip(vpk, entries, dir, abort, done, error);
}

// PS Vita Alive's copyFileSimple.
bool copyFileSimple(const std::string& src, const std::string& dst) {
    const SceUID in = sceIoOpen(src.c_str(), SCE_O_RDONLY, 0);
    if (in < 0) return false;
    const SceUID out = sceIoOpen(dst.c_str(), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (out < 0) {
        sceIoClose(in);
        return false;
    }
    char buf[8 * 1024];
    bool ok = true;
    while (true) {
        const int n = sceIoRead(in, buf, sizeof(buf));
        if (n < 0) { ok = false; break; }
        if (n == 0) break;
        if (sceIoWrite(out, buf, static_cast<SceSize>(n)) != n) { ok = false; break; }
    }
    sceIoClose(out);
    sceIoClose(in);
    return ok;
}

// PS Vita Alive's installUpdaterHelper: the helper title from app0:updater/, promoted from a staging folder.
bool installUpdaterHelper(std::string* error) {
    removeTree(UPDATER_PKG_DIR);
    makeDirs(std::string(UPDATER_PKG_DIR) + "/sce_sys");
    if (!fileExists(UPDATER_EBOOT_SRC) || !fileExists(UPDATER_SFO_SRC)) {
        *error = "the updater is missing from app0:updater/";
        return false;
    }
    if (!copyFileSimple(UPDATER_EBOOT_SRC, std::string(UPDATER_PKG_DIR) + "/eboot.bin") ||
        !copyFileSimple(UPDATER_SFO_SRC, std::string(UPDATER_PKG_DIR) + "/sce_sys/param.sfo")) {
        *error = "copying the updater failed";
        return false;
    }
    const int r = promote_package(UPDATER_PKG_DIR, 0);
    if (r < 0) {
        char text[64];
        sceClibSnprintf(text, sizeof(text), "installing the updater failed (0x%08X)", (unsigned)r);
        *error = text;
        removeTree(UPDATER_PKG_DIR);
        return false;
    }
    sceKernelDelayThread(300 * 1000);
    removeTree(UPDATER_PKG_DIR);
    if (!fileExists(std::string("ux0:app/") + HelperTitleId + "/eboot.bin")) {
        *error = "the updater was not installed (no ux0:app/" + std::string(HelperTitleId) + ")";
        return false;
    }
    pf::logInfo("update: updater helper installed (%s)", HelperTitleId);
    return true;
}

}

bool helperInstalled()
{
    return fileExists(std::string("ux0:app/") + HelperTitleId);
}

void removeHelper()
{
    promote_log = promoteLog;
    sceAppMgrDestroyOtherApp();
    const int r = promote_delete_title(HelperTitleId, 1);
    pf::logInfo("update: removed the %s title: 0x%08x", HelperTitleId, unsigned(r));
}

Journal startUp()
{
    PowerHold hold;
    promote_log = promoteLog;
    const std::string log = readSmallFile(JournalPath.c_str());
    const Journal journal = parseJournal(log);
    if (!log.empty())
    {
        sceIoRemove(LastJournalPath.c_str());
        sceIoRename(JournalPath.c_str(), LastJournalPath.c_str());
        pf::logInfo("update: the updater's journal says %s", journal.outcome == Outcome::Succeeded ? "success"
                    : journal.outcome == Outcome::Failed ? journal.message.c_str() : "it did not finish");
    }
    if (journal.outcome == Outcome::Succeeded)
        sceIoRemove(VpkPath.c_str());
    if (helperInstalled())
        removeHelper();
    return journal;
}

std::string readOffered()
{
    return readSmallFile(OfferedPath.c_str());
}

void writeOffered(const Version& version)
{
    makeDirs(folder());
    FILE* f = fopen(OfferedPath.c_str(), "wb");
    if (!f)
        return;
    const std::string text = toString(version) + "\n";
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

int Session::checkEntry(unsigned, void* argp)
{
    (*static_cast<Session**>(argp))->runCheck();
    return sceKernelExitThread(0);
}

int Session::applyEntry(unsigned, void* argp)
{
    (*static_cast<Session**>(argp))->runApply();
    return sceKernelExitThread(0);
}

void Session::startCheck(const std::string& url, long timeoutMs)
{
    m_used = true;
    m_timeoutMs = timeoutMs;
    if (PublicKeyIsTestKey)
        pf::logInfo("update: this build accepts manifests signed with the TEST key");
    m_url = url;
    Session* self = this;
    m_checkThread = sceKernelCreateThread("update_check", &checkEntry,
                                          0x10000100, 512 * 1024, 0, 0, nullptr);
    if (m_checkThread < 0 || sceKernelStartThread(m_checkThread, sizeof(self), &self) < 0)
    {
        m_check.error = "no thread for the check";
        m_checkThread = -1;
        m_checkDone.store(true);
    }
}

namespace
{

void saveOnline(const Manifest& manifest)
{
    if (manifest.onlineMin.empty() || !manifest.onlineSet)
        return;
    const std::string path = ug2::gameFolder() + "/" + online::FileName, part = path + ".tmp";
    const std::string text = online::publishedText(online::Published{ manifest.onlineMin, manifest.onlineSet });
    FILE* f = fopen(part.c_str(), "wb");
    if (!f)
        return;
    const bool written = fwrite(text.data(), 1, text.size(), f) == text.size();
    if (fclose(f) != 0 || !written)
        return;
    sceIoRemove(path.c_str());
    if (sceIoRename(part.c_str(), path.c_str()) >= 0)
        pf::logInfo("update: online needs %s, set %d (saved)", manifest.onlineMin.c_str(), manifest.onlineSet);
}

}

Check checkNow(const std::string& url, long timeoutMs, const std::atomic<bool>* abort)
{
    Check check;
    std::string body;
    const bool plain = url.compare(0, 7, "http://") == 0;
    if (net::start(CaFile, plain, &check.error) &&
        net::fetch(url, ManifestMaxBytes, abort, &body, &check.error, timeoutMs) == net::Result::Ok)
        check = evaluate(body, NFSU_VERSION, PublicKey);
    if (check.verdict != Verdict::Invalid)
        saveOnline(check.manifest);
    return check;
}

void Session::runCheck()
{
    const SceUInt64 start = sceKernelGetProcessTimeWide();
    m_check = checkNow(m_url, m_timeoutMs, &m_abort);
    m_checkMs = unsigned((sceKernelGetProcessTimeWide() - start) / 1000);
    m_checkDone.store(true);
}

void Session::startApply(const std::string& url, const Check& check)
{
    join(m_applyThread);
    m_used = true;
    m_url = url;
    m_check = check;
    m_abort.store(false);
    m_done.store(0);
    m_total.store(m_check.manifest.vpkSize);
    m_stage.store(int(Stage::Download));
    Session* self = this;
    m_applyThread = sceKernelCreateThread("update_apply", &applyEntry,
                                          0x10000100, 512 * 1024, 0, 0, nullptr);
    if (m_applyThread < 0 || sceKernelStartThread(m_applyThread, sizeof(self), &self) < 0)
    {
        m_applyError = "no thread for the update";
        m_applyThread = -1;
        m_stage.store(int(Stage::Failed));
    }
}

void Session::runApply()
{
    const Manifest& m = m_check.manifest;
    pf::logInfo("update: installing %s from %s (%llu bytes)", toString(m.version).c_str(), m.vpkUrl.c_str(),
                (unsigned long long)m.vpkSize);
    auto fail = [&](const std::string& error, Stage stage = Stage::Failed) {
        m_applyError = error;
        if (m_abort.load() || stage == Stage::Cancelled)
            pf::logInfo("update: cancelled after %llu bytes", (unsigned long long)m_done.load());
        else
            pf::logError("update: %s", error.c_str());
        m_stage.store(int(m_abort.load() ? Stage::Cancelled : stage));
    };
    removeTree(PROMOTE_DIR);
    removeTree(UPDATER_PKG_DIR);
    makeDirs(folder());
    uint64_t room = 0;
    if (!freeSpace(&room) || room < 3 * m.vpkSize + 16 * 1024 * 1024)
        return fail("not enough free space on ux0: for the update");
    std::string error;
    if (!net::start(CaFile, plainHttp(), &error))
        return fail(error);
    const net::Result got = net::fetchVpk(m, VpkPath, &m_abort, &m_done, &error);
    if (got != net::Result::Ok)
        return fail(error, got == net::Result::Cancelled ? Stage::Cancelled : Stage::Failed);
    m_done.store(0);
    m_stage.store(int(Stage::Extract));
    if (!extract(VpkPath.c_str(), PROMOTE_DIR, m_abort, m_done, m_total, &error))
    {
        removeTree(PROMOTE_DIR);
        return fail(error);
    }
    char titleId[16];
    if (promote_sfo_string((std::string(PROMOTE_DIR) + "/sce_sys/param.sfo").c_str(), "TITLE_ID", titleId,
                           sizeof(titleId)) != 1 || strcmp(titleId, TitleId) != 0)
    {
        removeTree(PROMOTE_DIR);
        return fail("the update is not a NFSU2VITA package");
    }
    if (promote_prepare_head(PROMOTE_DIR) < 0)
    {
        removeTree(PROMOTE_DIR);
        return fail("preparing the package failed");
    }
    m_stage.store(int(Stage::Helper));
    if (!installUpdaterHelper(&error))
        return fail(error);
    m_stage.store(int(Stage::Ready));
}

void Session::cancel()
{
    m_abort.store(true);
}

void Session::join(int& thread)
{
    if (thread < 0)
        return;
    SceUInt timeout = JoinTimeoutUs;
    int status = 0;
    const int r = sceKernelWaitThreadEnd(thread, &status, &timeout);
    if (r < 0)
    {
        pf::logError("update: a worker did not stop (0x%08x)", unsigned(r));
        thread = -2;
        return;
    }
    sceKernelDeleteThread(thread);
    thread = -1;
}

void Session::finish()
{
    m_abort.store(true);
    join(m_checkThread);
    join(m_applyThread);
    if (m_used && m_checkThread == -1 && m_applyThread == -1)
        net::stop();
}

void Session::launchHelper()
{
    net::stop();
    char uri[48];
    sceClibSnprintf(uri, sizeof(uri), "psgm:play?titleid=%s", HelperTitleId);
    pf::logInfo("update: launching %s", uri);
    const int launchR = sceAppMgrLaunchAppByUri(0xFFFFF, uri);
    pf::logInfo("update: LaunchAppByUri -> 0x%08x", unsigned(launchR));
    sceKernelExitProcess(0);
    for (;;)
        sceKernelDelayThread(1000000);
}

}}
