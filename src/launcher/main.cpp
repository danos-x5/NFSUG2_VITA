// eboot.bin: starts the game (app0:game.bin) through sceAppMgrLoadExec, after the start-up online check, or, opened
// from a LiveArea item, runs Settings, drawn by the CPU.

#include "cfgui.h"
#include "mode.h"
#include "../mods/carpack/carpack.h"
#include "../updater/power_lock.h"
#ifdef NFSU_UPDATER
#include "../updater/session.h"
#endif
#include "default_cfg.h"
#include "game_folder.h"
#include "mods_edit.h"
#include "notice.h"
#ifdef NFSU_MOD_DOWNLOAD
#include "mods_download.h"
#endif
#ifdef NFSU_LAUNCHER_NET
#include "account_net.h"
#include "net.h"
#include "net_names.h"
#include "net_name.h"
#include "online_worker.h"
#endif
#include "online_packs.h"
#include "online_set.h"
#ifdef DEV_TOOLS
#include "shots.h"
#endif
#ifdef NFSU_REMOTE
#include "remote.h"
#endif
#include "save.h"
#ifdef NFSU_XYZ_ACCOUNTS
#include "cloud_start.h"
#endif
#include "usernames.h"
#include "vita_keyboard.h"
#include <overlay.h>
#include <platform/cfgfile.h>
#include <platform/log.h>
#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <sys/stat.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

namespace
{

using namespace ug2;

const char* const Game = "app0:game.bin";
const uint32_t FrameBytes = 2 * 1024 * 1024;    // 960 x 544 x 4 rounded up to the 256 KB CDRAM granule
bool s_logging = false;

void startLog()
{
    if (!s_logging)
        pf::logInit((ug2::gameFolder() + "/launcher.log").c_str());
    s_logging = true;
}

// LiveArea taps while a tool runs only resume it.
void logLiveAreaEvents()
{
    SceAppUtilAppEventParam event;
    memset(&event, 0, sizeof(event));
    if (sceAppUtilReceiveAppEvent(&event) < 0 || event.type != 0x05)
        return;
    char buffer[2048];
    memset(buffer, 0, sizeof(buffer));
    sceAppUtilAppEventParseLiveArea(&event, buffer);
    pf::logInfo("launcher: LiveArea item \"%s\" while running, ignored", buffer);
}

uint32_t buttons(const SceCtrlData& pad)
{
    static const struct { uint32_t sce, ui; } Map[] = {
        { SCE_CTRL_UP, cfgui::BtnUp }, { SCE_CTRL_DOWN, cfgui::BtnDown }, { SCE_CTRL_LEFT, cfgui::BtnLeft },
        { SCE_CTRL_RIGHT, cfgui::BtnRight }, { SCE_CTRL_CROSS, cfgui::BtnCross }, { SCE_CTRL_CIRCLE, cfgui::BtnCircle },
        { SCE_CTRL_SQUARE, cfgui::BtnSquare }, { SCE_CTRL_TRIANGLE, cfgui::BtnTriangle },
        { SCE_CTRL_LTRIGGER, cfgui::BtnL }, { SCE_CTRL_RTRIGGER, cfgui::BtnR }, { SCE_CTRL_START, cfgui::BtnStart },
        { SCE_CTRL_SELECT, cfgui::BtnSelect },
    };
    uint32_t result = 0;
    for (const auto& m : Map)
        result |= (pad.buttons & m.sce) ? m.ui : 0;
    return result;
}

cfgui::Input readInput()
{
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositive(0, &pad, 1);
    cfgui::Input input;
    input.buttons = buttons(pad);
    input.stickX = pad.lx;
    input.stickY = pad.ly;
    input.rightY = pad.ry;
    SceTouchData touch;
    memset(&touch, 0, sizeof(touch));
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) >= 0 && touch.reportNum > 0)
    {
        input.touch = true;
        input.touchX = touch.report[0].x / 2;
        input.touchY = touch.report[0].y / 2;
    }
#ifdef NFSU_REMOTE
    launcher::remote::merge(&input, sceKernelGetProcessTimeWide());
#endif
    return input;
}

// Two CDRAM framebuffers and a canvas drawn in main memory.
class Screen
{
public:
    bool open()
    {
        if (m_font)
            return true;
        m_block = sceKernelAllocMemBlock("launcher", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2 * FrameBytes, nullptr);
        void* base = nullptr;
        m_pixels = static_cast<uint32_t*>(malloc(size_t(cfgui::Width) * cfgui::Height * 4));
        if (m_block < 0 || sceKernelGetMemBlockBase(m_block, &base) < 0 || !m_pixels)
            return false;
        m_frames[0] = static_cast<uint32_t*>(base);
        m_frames[1] = m_frames[0] + FrameBytes / 4;
        const cfgui::Font* system = cfgui::openSystemFont();
        m_font = system ? system : &cfgui::bundledFont();
        sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
        sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
        return true;
    }

    cfgui::Canvas canvas() { return cfgui::Canvas{ m_pixels, cfgui::Width, cfgui::Height, cfgui::Width }; }
    const cfgui::Font& font() const { return *m_font; }

    void present()
    {
#ifdef NFSU_REMOTE
        launcher::remote::presented(canvas());
#endif
        uint32_t* target = m_frames[m_next];
        m_next ^= 1;
        memcpy(target, m_pixels, size_t(cfgui::Width) * cfgui::Height * 4);
        SceDisplayFrameBuf frame;
        memset(&frame, 0, sizeof(frame));
        frame.size = sizeof(frame);
        frame.base = target;
        frame.pitch = cfgui::Width;
        frame.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
        frame.width = cfgui::Width;
        frame.height = cfgui::Height;
        sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
        if ((++m_count & 63) == 0)
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        logLiveAreaEvents();
    }

private:
    SceUID m_block = -1;
    uint32_t* m_pixels = nullptr;
    uint32_t* m_frames[2] = {};
    const cfgui::Font* m_font = nullptr;
    int m_next = 0;
    unsigned m_count = 0;
};

// Shown when the game cannot be started; any button closes the launcher.
[[noreturn]] void fail(Screen& screen, const std::string& line)
{
    pf::logError("launcher: %s", line.c_str());
#ifdef NFSU_REMOTE
    launcher::remote::setScreen("failed");
#endif
    if (screen.open())
    {
        uint32_t previous = ~0u;
        for (;;)
        {
            cfgui::Canvas canvas = screen.canvas();
            cfgui::drawMessage(canvas, screen.font(), { "The game could not be started.", line,
                                                         "Reinstall the VPK. Press any button to close." });
            screen.present();
            const uint32_t held = readInput().buttons;
            if (held & ~previous)
                break;
            previous = held;
        }
    }
    pf::logShutdown();
    sceKernelExitProcess(0);
    for (;;)
    {
    }
}

[[noreturn]] void exitToLiveArea()
{
    pf::logInfo("launcher: back to the LiveArea");
    pf::logShutdown();
    sceKernelExitProcess(0);
    for (;;)
    {
    }
}

[[noreturn]] void startGame(Screen& screen)
{
    struct stat info;
    if (stat(Game, &info) != 0)
    {
        startLog();
        fail(screen, std::string(Game) + " is missing.");
    }
    overlay::repairAll(ug2::gameFolder());
#ifdef NFSU_UPDATER
    if (update::helperInstalled())
    {
        power_lock_init();
        PowerHold hold;
        update::removeHelper();
    }
#endif
    sceAppUtilShutdown();
#ifdef NFSU_REMOTE
    launcher::remote::stop();
#endif
    if (s_logging)
    {
        pf::logInfo("launcher: starting the game");
        pf::logShutdown();
        s_logging = false;
    }
    const int result = sceAppMgrLoadExec(Game, nullptr, nullptr);
    while (result >= 0)
    {
        // Vita3K returns and switches to the game a moment later; the Vita does not return at all.
        sceKernelDelayThread(100000);
    }
    startLog();
    char line[64];
    snprintf(line, sizeof(line), "sceAppMgrLoadExec returned 0x%08x.", unsigned(result));
    fail(screen, line);
}

std::string readSmall(const std::string& path)
{
    std::string text;
    return pf::cfgfile::readText(path.c_str(), &text) == pf::cfgfile::FileState::Readable ? text : std::string();
}

online::Published publishedNow()
{
    return online::choose(readSmall(ug2::gameFolder() + "/" + online::FileName), readSmall(online::ShippedPath));
}

// A Bool key's value when found and valid, else otherwise.
bool boolOf(bool found, const std::string& value, bool otherwise)
{
    bool on = otherwise;
    return found && pf::cfgfile::parseBool(value.c_str(), &on) ? on : otherwise;
}

struct OnlineKeys
{
    bool check, features, dismissed;
};

OnlineKeys onlineKeys(const std::string& text)
{
    std::string check, features, dismissed;
    return OnlineKeys{ boolOf(pf::cfgfile::find(text, "startup_update_check", &check), check, true),
                       boolOf(pf::cfgfile::find(text, "online_features", &features), features, true),
                       boolOf(pf::cfgfile::find(text, "online_prompt_dismissed", &dismissed), dismissed, false) };
}

std::string onlineServer(const std::string& text)
{
    std::string value = online::DefaultUsServer;
#ifdef DEV_SETTINGS
    pf::cfgfile::find(text, "online_server_us", &value);
#else
    (void)text;
#endif
    return value == online::PlaceholderUsServer ? std::string() : value;
}

void wipeKey(uint8_t* key, size_t bytes)
{
    volatile uint8_t* p = key;
    while (bytes--)
        *p++ = 0;
}

// Free roam and names on our server (network=vita, the default), else nfsu2.xyz (network=revived).
bool ownServer(const std::string& text)
{
    std::string network = "vita";
#ifdef DEV_SETTINGS
    pf::cfgfile::find(text, "network", &network);
#else
    (void)text;
#endif
    return network == "vita" && !onlineServer(text).empty();
}

// This Vita's key for our server (the cfg's online_races_key), made and saved when there is none: the game proves its
// joins with the same one.
bool raceKey(const std::string& configPath, uint8_t seed[identity::SeedBytes])
{
    std::string text;
    if (pf::cfgfile::readText(configPath.c_str(), &text) != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    std::string value;
    if (pf::cfgfile::find(text, identity::RaceKeyName, &value) && identity::parseRaceKey(value, seed))
        return true;
    identity::systemRandom(seed, identity::SeedBytes);
    const std::string saved = pf::cfgfile::apply(text, { { identity::RaceKeyName, identity::raceKeyText(seed), false } });
    if (!pf::cfgfile::writeFile(configPath.c_str(), saved))
    {
        pf::logError("launcher: the key for our server is not saved in the cfg");
        return false;
    }
    return true;
}

// Which server the texts name; true: ours.
bool pickServer(const std::string& configPath)
{
    std::string text;
    if (pf::cfgfile::readText(configPath.c_str(), &text) != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    const bool own = ownServer(text);
    cfgui::ServerName = own ? cfgui::ServerOwn : launcher::DefaultServer;
    return own;
}

#ifdef NFSU_LAUNCHER_NET
const bool NameNetwork = true;
#else
const bool NameNetwork = false;
#endif

// The nfsu2.xyz web server: name checks (and accounts where built).
ug2::xyzweb::Server xyzServer(const std::string& configPath)
{
    ug2::xyzweb::Server server;
    std::string text = DefaultSettingsFile, value;
#ifdef DEV_SETTINGS
    if (pf::cfgfile::readText(configPath.c_str(), &text) == pf::cfgfile::FileState::Readable &&
        pf::cfgfile::find(text, "cloud_saves_server", &value) && !value.empty() && ug2::xyzweb::parseServer(value, &server))
        return server;
#else
    (void)configPath;
#endif
    ug2::xyzweb::parseServer(ug2::xyzweb::DefaultServer, &server);
    return server;
}

launcher::OnlineNames* newNames(const std::string& configPath)
{
    launcher::OnlineNames::Options o;
    o.folder = ug2::gameFolder();
    o.cfgPath = configPath;
    o.defaultCfg = DefaultSettingsFile;
    o.vitaName = identity::vitaUserName();
    o.random = &identity::systemRandom;
    o.network = NameNetwork;
#ifdef NFSU_LAUNCHER_NET
    o.pbkdf2 = &launcher::net::pbkdf2;
#endif
#if defined(NFSU_LAUNCHER_NET) && defined(NFSU_XYZ_ACCOUNTS)
    const ug2::xyzweb::Server server = xyzServer(configPath);
    o.makeAccount = [server](const std::string& phrase, const std::string& name, std::string* token) {
        std::string error;
        if (!launcher::net::start("app0:launcher/cacert.pem", !server.secure, &error))
            return launcher::Created::NoAnswer;
        return launcher::net::makeAccount(launcher::net::baseUrl(server), phrase, name, token, &identity::systemRandom);
    };
#endif
    launcher::OnlineNames* names = new launcher::OnlineNames(o);
    if (!names->ensure())
        pf::logError("launcher: %s", names->view().error.c_str());
    return names;
}

// Writes the edits before an update installs.
struct InstallSaver : cfgui::Saver
{
    const std::string& configPath;
    pf::cfgfile::FileState& state;

    InstallSaver(const std::string& path, pf::cfgfile::FileState& configState) : configPath(path), state(configState) {}
    bool save(const cfgui::Configurator& ui, std::string* error) override
    {
        pf::logInfo("launcher: saving before the update");
        if (!launcher::save(ui, configPath, state, ug2::gameFolder(), error))
            return false;
        state = pf::cfgfile::FileState::Readable;
        return true;
    }
};

// online_activate.txt: the activation goes on after the update; any content counts.
struct FileMarker : cfgui::ActivationMarker
{
    static std::string path() { return ug2::gameFolder() + "/online_activate.txt"; }
    static bool present()
    {
        struct stat info;
        return stat(path().c_str(), &info) == 0;
    }

    bool set(bool on, std::string* error) override
    {
        if (!on)
        {
            ::remove(path().c_str());
            return true;
        }
        PowerHold hold;
        if (pf::cfgfile::writeFile(path().c_str(), "nfsu2-online-activate 1\n"))
            return true;
        *error = "writing " + path() + " failed";
        return false;
    }
};

// True when Save closed it and wrote everything.
bool configure(Screen& screen, const std::string& configPath, const std::string& text, pf::cfgfile::FileState state,
               const std::string& url, cfgui::Tab tab = cfgui::Tab::Mods, bool continueActivation = false,
               const std::vector<int>& packUpdate = {})
{
    if (!screen.open())
    {
        pf::logError("launcher: no memory for the screen");
        return false;
    }
    std::string registryText;
    if (pf::cfgfile::readText((ug2::gameFolder() + "/registry.txt").c_str(), &registryText) != pf::cfgfile::FileState::Readable)
        registryText.clear();
    cfgui::Configurator ui(text, mods::views(ug2::gameFolder()), NFSU_VERSION, registryText);
    ui.setConfigFile(configPath, state, notice::cfgUnreadable(configPath));
#ifdef NFSU_MOD_DOWNLOAD
    launcher::ModDownloads::Options options;
    options.gameFolder = ug2::gameFolder();
    options.caFile = "app0:launcher/cacert.pem";
    options.lock = &launcher::systemLock();
    launcher::ModDownloads downloads(options);
    ui.setModFiles(&downloads);
#endif
    const std::unique_ptr<launcher::OnlineNames> names(newNames(configPath));
    ui.setUsernames(names.get());
    launcher::VitaKeyboard keyboard;
    ui.setKeyboard(&keyboard);
    InstallSaver saver(configPath, state);
    ui.setSaver(&saver);
    FileMarker marker;
    ui.setActivationMarker(&marker);
    ui.setPackCheck([] { return online::packUnmet(online::compiled(), online::packStack(ug2::gameFolder()), online::packSets()); });
    if (!continueActivation && FileMarker::present())
    {
        std::string ignored;
        pf::logInfo("launcher: an interrupted activation's marker is removed");
        marker.set(false, &ignored);
    }
    if (continueActivation)
    {
        pf::logInfo("launcher: activating online capabilities goes on after the update");
        ui.continueActivation();
    }
#ifdef NFSU_UPDATER
    const update::Journal journal = update::startUp();
    ui.setUpdateNotice(update::journalNotice(journal, NFSU_VERSION, update::folder()),
                       journal.outcome == update::Outcome::Succeeded);
#endif
#ifdef NFSU_LAUNCHER_NET
    uint8_t key[identity::SeedBytes];
    const bool own = pickServer(configPath) && raceKey(configPath, key);
    launcher::OnlineWorker online(onlineServer(text), launcher::DefaultServer, url, names.get(), own ? key : nullptr);
    wipeKey(key, sizeof(key));
    ui.setOnline(publishedNow(), &online);
#else
    (void)url;
    ui.setOnline(publishedNow(), nullptr);
#endif
    ui.selectTab(tab);
    ui.updatePacks(packUpdate);
    ui.begin(sceKernelGetProcessTimeWide());
#ifdef DEV_TOOLS
    launcher::shots::Requests shots(ug2::gameFolder());
#endif
#ifdef NFSU_REMOTE
    launcher::remote::setScreen("settings", [&ui] { return launcher::remote::settingsFields(ui); });
#endif
    cfgui::Outcome outcome;
    for (;;)
    {
        outcome = ui.update(readInput(), sceKernelGetProcessTimeWide());
        if (outcome != cfgui::Outcome::Running)
            break;
        cfgui::Canvas canvas = screen.canvas();
        ui.draw(canvas, screen.font());
#ifdef DEV_TOOLS
        shots.frame(canvas, sceKernelGetProcessTimeWide());
#endif
        screen.present();
    }
#ifdef NFSU_UPDATER
    if (outcome == cfgui::Outcome::Update)
    {
        pf::logShutdown();
        online.launchUpdater();
    }
#endif
    if (outcome == cfgui::Outcome::SaveAndClose)
        return launcher::save(ui, configPath, state, ug2::gameFolder());
    pf::logInfo("launcher: closed without saving");
    return false;
}

#ifdef NFSU_UPDATER
void logCheck(const update::Session& session)
{
    const update::Check& c = session.check();
    const unsigned ms = session.checkMs();
    if (c.verdict == update::Verdict::Available)
        pf::logInfo("update: version %s is available (%u ms)", update::toString(c.manifest.version).c_str(), ms);
    else if (c.verdict == update::Verdict::UpToDate)
        pf::logInfo("update: up to date, latest %s (%u ms)", update::toString(c.manifest.version).c_str(), ms);
    else
        pf::logInfo("update: check failed after %u ms: %s", ms, c.error.c_str());
}

void updated(Screen& screen)
{
    const update::Journal journal = update::startUp();
    std::string line = update::journalNotice(journal, NFSU_VERSION, update::folder());
    if (line.empty())
        line = std::string("This is version ") + NFSU_VERSION + ".";
    if (!screen.open())
        return;
#ifdef NFSU_REMOTE
    launcher::remote::setScreen("updated");
#endif
    const uint64_t until = sceKernelGetProcessTimeWide() + 2000000;
    uint32_t previous = ~0u;
    while (sceKernelGetProcessTimeWide() < until)
    {
        cfgui::Canvas canvas = screen.canvas();
        cfgui::drawMessage(canvas, screen.font(), { "NFS Underground 2", line, "Returning to the LiveArea." });
        screen.present();
        const uint32_t held = readInput().buttons;
        if (held & ~previous)
            break;
        previous = held;
    }
}
#else
void updated(Screen&)
{
}
#endif

const long StartupCheckMs = 3000;
const uint64_t StartupWaitUs = 3500000;

// The start-up update check; a slow one is left running.
void startupFetch(const std::string& url)
{
#ifdef NFSU_UPDATER
    startLog();
    update::Session* session = new update::Session();
    session->startCheck(url, StartupCheckMs);
    const uint64_t until = sceKernelGetProcessTimeWide() + StartupWaitUs;
    while (!session->checkDone() && sceKernelGetProcessTimeWide() < until)
        sceKernelDelayThread(20000);
    if (!session->checkDone())
    {
        pf::logInfo("launcher: the start-up check is still running: left to finish");
        return;
    }
    logCheck(*session);
    delete session;
#else
    (void)url;
#endif
}

// A passphrase changed since the last start: its key, before the game.
void makeKey(launcher::OnlineNames* names)
{
    if (!names || !names->pending())
        return;
    startLog();
    const uint64_t start = sceKernelGetProcessTimeWide();
    names->work(launcher::Checker());
    pf::logInfo("launcher: the passphrase's key took %u ms", unsigned((sceKernelGetProcessTimeWide() - start) / 1000));
}

// A passphrase set, its claim unconfirmed: asks nfsu2.xyz once.
void confirmAccount(launcher::OnlineNames* names, const std::string& configPath)
{
#ifdef NFSU_LAUNCHER_NET
    if (!names)
        return;
    std::string text;
    if (pf::cfgfile::readText(configPath.c_str(), &text) != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    uint8_t key[identity::SeedBytes];
    if (pickServer(configPath) && raceKey(configPath, key))
    {
        // Our server: the name is claimed for this Vita's key, as the game will join with it.
        identity::Identity id;
        memcpy(id.seed, key, sizeof(key));
        wipeKey(key, sizeof(key));
        const std::string server = onlineServer(text);
        std::string error;
        if (!launcher::net::start("app0:launcher/cacert.pem", false, &error))
            return;
        startLog();
        // The automatic name (the Vita's user name) needs no menu: one another player has is followed by another
        // automatic one (the user name and random characters), claimed at once.
        for (int tries = 0; tries < 3; ++tries)
        {
            names->verify();
            names->work([&](const std::string& name, const std::string&) {
                const launcher::Claim c = launcher::net::claimName(server, id, name, launcher::net::ClaimTimeoutMs);
                return c == launcher::Claim::Yours ? launcher::Claim::Free : c;
            });
            const cfgui::Usernames::View v = names->view();
            if (!v.automatic || (v.state != cfgui::NameState::Taken && v.state != cfgui::NameState::NotAllowed))
                break;
        }
        wipeKey(id.seed, sizeof(id.seed));
        pf::logInfo("launcher: the username at our server: %s", names->view().state == cfgui::NameState::Free ? "this Vita's"
                    : "not this Vita's");
        return;
    }
    const cfgui::Usernames::View v = names->view();
    if (cfgui::AccountsBuilt && (v.pass != cfgui::PassState::Ready || v.account || v.state != cfgui::NameState::Unknown))
        return;
    const ug2::xyzweb::Server server = xyzServer(configPath);
    std::string error;
    if (!launcher::net::start("app0:launcher/cacert.pem", !server.secure, &error))
        return;
    startLog();
    names->verify();
    names->work([&server](const std::string& name, const std::string& token) {
        return launcher::net::askName(launcher::net::baseUrl(server), name, token);
    });
    if (cfgui::AccountsBuilt)
        pf::logInfo("launcher: the nfsu2.xyz account is %s", names->view().account ? "confirmed" : "not confirmed");
#else
    (void)names;
    (void)configPath;
#endif
}

// A refused chosen username; any button goes on.
void showNameNotice(Screen& screen, const std::string& notice)
{
    pf::logInfo("launcher: the chosen username is taken or not allowed");
    if (!screen.open())
        return;
#ifdef NFSU_REMOTE
    launcher::remote::setScreen("name_notice");
#endif
    const size_t end = notice.find(". ");
    uint32_t previous = ~0u;
    for (;;)
    {
        cfgui::Canvas canvas = screen.canvas();
        cfgui::drawMessage(canvas, screen.font(), { notice.substr(0, end), end == std::string::npos ? "" : notice.substr(end + 2),
                                                     "Change it in Settings, Online. Press any button." });
        screen.present();
        const uint32_t held = readInput().buttons;
        if (held & ~previous)
            return;
        previous = held;
    }
}

std::vector<std::string> startupUnmet(launcher::OnlineNames* names)
{
    const std::string problem = names ? names->view().problem : std::string();
    const std::vector<cfgui::ModView> views = mods::views(ug2::gameFolder());
    std::vector<std::string> values;
    for (const cfgui::ModView& view : views)
        values.push_back(view.kind == cfgui::ModKind::Bool ? (view.enabled ? "1" : "0") : view.value);
    std::vector<std::string> unmet = cfgui::onlineUnmet(views, values, publishedNow(), NFSU_VERSION,
        online::packUnmet(online::compiled(), online::packStack(ug2::gameFolder()), online::packSets()));
    if (!problem.empty())
        unmet.push_back(problem);
    else if (cfgui::AccountsBuilt && names && !names->view().account)
        unmet.push_back(cfgui::AccountMissing);
    else if (!cfgui::AccountsBuilt && names && names->view().state != cfgui::NameState::Free &&
             names->view().state != cfgui::NameState::Yours)
        unmet.push_back(cfgui::NameUnchecked);
    return unmet;
}

// Name check wanted: online on, not dismissed while unmet.
bool namesWanted(const std::string& text)
{
    const OnlineKeys keys = onlineKeys(text);
    return keys.features && !(keys.dismissed && !startupUnmet(nullptr).empty());
}

// Before the game: the update check when on, then Online mode not available while something is unmet.
void startupOnline(Screen& screen, const std::string& configPath, const std::string& url)
{
    std::string text;
    pf::cfgfile::FileState state = pf::cfgfile::readText(configPath.c_str(), &text);
    if (state != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    // Left behind with a check that is still running.
    launcher::OnlineNames* names = namesWanted(text) ? newNames(configPath) : nullptr;
    makeKey(names);
    confirmAccount(names, configPath);
    if (onlineKeys(text).check)
        startupFetch(url);
    if (names && !names->view().notice.empty())
        showNameNotice(screen, names->view().notice);
    for (;;)
    {
        const std::vector<std::string> unmet = startupUnmet(names);
        const OnlineKeys keys = onlineKeys(text);
        if (!cfgui::startScreenNeeded(keys.dismissed, keys.features, unmet))
            return;
        startLog();
        for (const std::string& line : unmet)
            pf::logInfo("launcher: online mode not available: %s", line.c_str());
        if (!screen.open())
            return;
        cfgui::OnlineStartScreen ui(unmet);
        ui.begin(sceKernelGetProcessTimeWide());
#ifdef NFSU_REMOTE
        launcher::remote::setScreen("startup_online");
#endif
        cfgui::StartChoice choice;
        while ((choice = ui.update(readInput(), sceKernelGetProcessTimeWide())) == cfgui::StartChoice::Waiting)
        {
            cfgui::Canvas canvas = screen.canvas();
            ui.draw(canvas, screen.font());
            screen.present();
        }
        if (choice == cfgui::StartChoice::Offline)
        {
            pf::logInfo("launcher: play offline, the start-up screen is not shown again");
            const std::string saved = pf::cfgfile::apply(text, { { "online_prompt_dismissed", "on", false } });
            power_lock_init();
            PowerHold hold;
            if (state == pf::cfgfile::FileState::Unreadable || !pf::cfgfile::writeFile(configPath.c_str(), saved))
                pf::logError("launcher: writing %s failed", configPath.c_str());
            return;
        }
        power_lock_init();
        configure(screen, configPath, text, state, url, cfgui::Tab::Online);
        state = pf::cfgfile::readText(configPath.c_str(), &text);
        if (state != pf::cfgfile::FileState::Readable)
            text = DefaultSettingsFile;
        names = namesWanted(text) ? newNames(configPath) : nullptr;
        makeKey(names);
    }
}

#ifdef NFSU_MOD_DOWNLOAD
// Before the online start-up screen: car packs that were on but installed by another version, until updated or Later.
void startupPacks(Screen& screen, const std::string& configPath, const std::string& url)
{
    for (;;)
    {
        const carpack::Lapsed lapsed = carpack::lapsed(ug2::gameFolder());
        if (lapsed.features.empty())
            return;
        startLog();
        for (const std::string& pack : lapsed.packs)
            pf::logInfo("launcher: car pack installed by %s: %s", lapsed.by.c_str(), pack.c_str());
        if (!screen.open())
            return;
        cfgui::OnlineStartScreen ui(cfgui::packStartLines(lapsed.packs), cfgui::PackStartText);
        ui.begin(sceKernelGetProcessTimeWide());
#ifdef NFSU_REMOTE
        launcher::remote::setScreen("startup_packs");
#endif
        cfgui::StartChoice choice;
        while ((choice = ui.update(readInput(), sceKernelGetProcessTimeWide())) == cfgui::StartChoice::Waiting)
        {
            cfgui::Canvas canvas = screen.canvas();
            ui.draw(canvas, screen.font());
            screen.present();
        }
        pf::logInfo("launcher: car packs: %s", choice == cfgui::StartChoice::Offline ? "later" : "updating");
        if (choice == cfgui::StartChoice::Offline)
            return;
        power_lock_init();
        std::string text;
        const pf::cfgfile::FileState state = pf::cfgfile::readText(configPath.c_str(), &text);
        if (state != pf::cfgfile::FileState::Readable)
            text = DefaultSettingsFile;
        configure(screen, configPath, text, state, url, cfgui::Tab::Mods, false, lapsed.features);
    }
}
#endif

// A message until any button, or until untilUs when not 0.
void showLines(Screen& screen, const std::vector<std::string>& lines, uint64_t untilUs, const char* remoteName)
{
    if (!screen.open())
        return;
#ifdef NFSU_REMOTE
    launcher::remote::setScreen(remoteName);
#else
    (void)remoteName;
#endif
    uint32_t previous = ~0u;
    while (!untilUs || sceKernelGetProcessTimeWide() < untilUs)
    {
        cfgui::Canvas canvas = screen.canvas();
        cfgui::drawMessage(canvas, screen.font(), lines);
        screen.present();
        const uint32_t held = readInput().buttons;
        if (held & ~previous)
            return;
        previous = held;
    }
}

#if defined(NFSU_LAUNCHER_NET) && defined(NFSU_XYZ_ACCOUNTS)
// Waits for the sync, drawing lines; Circle cancels when cancelable.
void waitCloud(Screen& screen, launcher::CloudSync& sync, const std::vector<std::string>& lines, bool cancelable)
{
    uint32_t previous = ~0u;
    while (!sync.done())
    {
        if (!screen.open())
        {
            sceKernelDelayThread(20000);
            continue;
        }
        cfgui::Canvas canvas = screen.canvas();
        cfgui::drawMessage(canvas, screen.font(), lines);
        screen.present();
        const uint32_t held = readInput().buttons;
        if (cancelable && (held & ~previous & cfgui::BtnCircle))
            sync.cancel();
        previous = held;
    }
}

// Both changed: Cross keeps this Vita's save, Square takes the cloud's.
bool askKeepHere(Screen& screen)
{
    if (!screen.open())
        return true;
#ifdef NFSU_REMOTE
    launcher::remote::setScreen("cloud_conflict");
#endif
    uint32_t previous = ~0u;
    for (;;)
    {
        cfgui::Canvas canvas = screen.canvas();
        cfgui::drawMessage(canvas, screen.font(),
                           { "Cloud save: both changed",
                             "This Vita's save and your nfsu2.xyz cloud save both changed since they last matched.",
                             "Both are kept as copies in the cloud save folder, whichever you play.",
                             "Cross: play this Vita's save (it goes up to the cloud)",
                             "Square: play the cloud save (it replaces this Vita's)" });
        screen.present();
        const uint32_t held = readInput().buttons, pressed = held & ~previous;
        previous = held;
        if (pressed & cfgui::BtnCross)
            return true;
        if (pressed & cfgui::BtnSquare)
            return false;
    }
}
#endif

#ifdef NFSU_XYZ_ACCOUNTS
// Use Cloud Saves: the folder, synced with nfsu2.xyz before the game.
void startupCloud(Screen& screen, const std::string& configPath)
{
    std::string text;
    if (pf::cfgfile::readText(configPath.c_str(), &text) != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    std::string on;
    if (!cfgui::AccountsBuilt || !pf::cfgfile::find(text, ug2::cloud::CfgKey, &on))
    {
        ug2::cloud::removeSession(ug2::gameFolder());
        return;
    }
    const std::unique_ptr<launcher::OnlineNames> names(newNames(configPath));
    const launcher::CloudPlan plan = launcher::planCloud(ug2::gameFolder(), text, names->view().name);
    if (!plan.on)
        return;
    startLog();
    power_lock_init();
    pf::logInfo("launcher: cloud saves: on for %s, folder %s", plan.name.c_str(), plan.folder.c_str());
    if (!plan.sync)
    {
        pf::logInfo("launcher: cloud saves: not synced: %s", plan.skip.c_str());
        return;
    }
#ifdef NFSU_LAUNCHER_NET
    const ug2::xyzweb::Server server = xyzServer(configPath);
    std::string error;
    if (!launcher::net::start("app0:launcher/cacert.pem", !server.secure, &error))
        error = "no network: " + error;
    if (!error.empty())
    {
        pf::logInfo("launcher: cloud saves: not synced: %s", error.c_str());
        showLines(screen, { "Cloud save not synced", "No connection to nfsu2.xyz: the save on this Vita is played.",
                            "It goes up after your next save, or at the next start." },
                  sceKernelGetProcessTimeWide() + 3000000, "cloud_offline");
        return;
    }
    std::string phrase;
    pf::cfgfile::find(text, "revived_passphrase", &phrase);
    PowerHold hold;
    std::string usual = ug2::gameFolder() + "/save";
#ifdef DEV_SETTINGS
    std::string saveDir;
    if (pf::cfgfile::find(text, "save_dir", &saveDir) && !saveDir.empty())
        usual = saveDir;
#endif
    launcher::CloudSync sync(plan.folder, server, phrase, &identity::systemRandom, usual);
    std::fill(phrase.begin(), phrase.end(), '\0');
    std::fill(text.begin(), text.end(), '\0');
    sync.start();
    waitCloud(screen, sync, { "Cloud save", "Syncing " + plan.name + "'s save with nfsu2.xyz...",
                              "Circle: skip and play the save on this Vita" }, true);
    ug2::cloud::Report report = sync.report();
    if (report.result == ug2::cloud::Result::Conflict)
    {
        sync.resolve(askKeepHere(screen));
        waitCloud(screen, sync, { "Cloud save", "Saving your choice..." }, false);
        report = sync.report();
        showLines(screen, { report.result == ug2::cloud::Result::TookCloud ? "The cloud save is played." : "This Vita's save is played.",
                            "Both saves are kept as copies in " + plan.folder + "/kept.",
                            report.why.empty() ? "Press any button." : "Not uploaded yet (" + report.why + "): it goes up later. Press any button." },
                  0, "cloud_kept");
        return;
    }
    using ug2::cloud::Result;
    if (report.result == Result::Offline || report.result == Result::Failed)
        showLines(screen, { "Cloud save not synced", "The save on this Vita is played (" + report.why + ").",
                            report.result == Result::Offline ? "It goes up after your next save, or at the next start."
                                                             : "Press any button." },
                  report.result == Result::Offline ? sceKernelGetProcessTimeWide() + 3000000 : 0, "cloud_failed");
#else
    pf::logInfo("launcher: cloud saves: this build has no network: not synced");
#endif
}
#endif

// After Save: the pop-up would stay up through the name check and the game's loading.
void showStarting(Screen& screen)
{
    if (!screen.open())
        return;
    cfgui::Canvas canvas = screen.canvas();
    cfgui::drawMessage(canvas, screen.font(), { "Starting the game..." });
    screen.present();
}

// The start-up screens, then the game: Start on the LiveArea, and Save in Settings.
[[noreturn]] void play(Screen& screen, const std::string& configPath, const std::string& url)
{
#ifdef NFSU_MOD_DOWNLOAD
    startupPacks(screen, configPath, url);
#endif
    startupOnline(screen, configPath, url);
#ifdef NFSU_XYZ_ACCOUNTS
    startupCloud(screen, configPath);
#endif
    startGame(screen);
}

// Which LiveArea item opened the app; AppUtil stays up.
launcher::Mode launchMode(std::string* detail)
{
    SceAppUtilInitParam init;
    SceAppUtilBootParam boot;
    memset(&init, 0, sizeof(init));
    memset(&boot, 0, sizeof(boot));
    sceAppUtilInit(&init, &boot);
    SceAppUtilAppEventParam event;
    memset(&event, 0, sizeof(event));
    std::string liveArea;
    if (sceAppUtilReceiveAppEvent(&event) >= 0 && event.type == 0x05)
    {
        char buffer[2048];
        memset(buffer, 0, sizeof(buffer));
        sceAppUtilAppEventParseLiveArea(&event, buffer);
        liveArea = buffer;
    }
    char param[1024];
    memset(param, 0, sizeof(param));
    std::string uri;
    if (sceAppMgrGetAppParam(param) >= 0)
        uri = param;
    *detail = "LiveArea \"" + liveArea + "\", param \"" + uri + "\"";
    return launcher::parseMode(liveArea, uri);
}

}

int main()
{
    std::string detail;
    const launcher::Mode mode = launchMode(&detail);
    Screen screen;
    const std::string configPath = ug2::gameFolder() + "/NeedForSpeedUnderground2.cfg";
    std::string url;
#ifdef NFSU_UPDATER
    url = update::ManifestUrl;
#endif
    overlay::repairAll(ug2::gameFolder());
    overlay::start(ug2::gameFolder());
#ifdef NFSU_REMOTE
    {
        std::string cfg;
        if (pf::cfgfile::readText(configPath.c_str(), &cfg) == pf::cfgfile::FileState::Readable)
            launcher::remote::start(cfg);
    }
#endif
    if (mode == launcher::Mode::Game || mode == launcher::Mode::Unknown)
    {
#ifdef DEV_SETTINGS
        std::string cfg, value;
        if (pf::cfgfile::readText(configPath.c_str(), &cfg) == pf::cfgfile::FileState::Readable &&
            pf::cfgfile::find(cfg, "update_url", &value) && !value.empty())
            url = value;
#endif
        play(screen, configPath, url);
    }
    startLog();
    power_lock_init();
    pf::logInfo("launcher: %s (%s)", launcher::modeName(mode), detail.c_str());
    std::string text;
    const pf::cfgfile::FileState state = pf::cfgfile::readText(configPath.c_str(), &text);
    if (state != pf::cfgfile::FileState::Readable)
        text = DefaultSettingsFile;
    if (state == pf::cfgfile::FileState::Unreadable)
        pf::logError("launcher: %s", notice::cfgUnreadable(configPath).c_str());
#ifdef DEV_SETTINGS
    std::string value;
    if (pf::cfgfile::find(text, "update_url", &value) && !value.empty())
        url = value;
#endif
    switch (mode)
    {
    case launcher::Mode::Config:
    case launcher::Mode::Mods:
    case launcher::Mode::Update:
        if (configure(screen, configPath, text, state, url, launcher::settingsTab(mode)))
        {
            showStarting(screen);
            play(screen, configPath, url);
        }
        break;
    case launcher::Mode::Updated:
        if (FileMarker::present())
        {
            if (configure(screen, configPath, text, state, url, cfgui::Tab::Online, true))
            {
                showStarting(screen);
                play(screen, configPath, url);
            }
        }
        else
            updated(screen);
        break;
    case launcher::Mode::Game:
    case launcher::Mode::Unknown:
        break;
    }
    exitToLiveArea();
}
