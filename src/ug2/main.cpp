// Start-up of the recompiled SPEED2.EXE: folders, its built-in bytes in the guest arena, the display, the guest
// registry and file system, then the entry point.

#ifdef NFSU_XYZ_ACCOUNTS
#include "cloud_saves.h"
#endif
#include "visibility.h"
#ifdef DEV_TOOLS
#include "../dev/draw_objects.h"
#endif
#include "audio_cull.h"
#include "audio_defer.h"
#include "audio_mixer.h"
#include "audio_split.h"
#include "audio_stats.h"
#include "bankcode.h"
#include "boot.h"
#include "mods_hook.h"
#include "notice.h"
#include "movies.h"
#include "mods_runtime.h"
#include "music_decode.h"
#include "default_cfg.h"
#include "frontend.h"
#include "guestmodule.h"
#include "hitch.h"
#include "speechload.h"
#include "textures.h"
#include <lib/memlog.h>
#include "offload.h"
#ifdef DEV_TOOLS
#include "../dev/record_test.h"
#include "../dev/winsock_test.h"
#include "../dev/console.h"
#endif
#include "../roam/game.h"
#include "scenery.h"
#include "onlinemenu.h"
#include "padbind.h"
#include "textentry.h"
#include "language.h"
#include "overlay.h"
#include "unlimiter.h"
#include "native/unlimiter_strings.h"
#include "bvf_link.h"
#include "car_sound.h"
#include "carorder.h"
#include "bvf.h"
#include "bvf_game.h"
#include "game_folder.h"
#include "image.h"

#include <lib/file.h>
#include <lib/memmap.h>
#include <recomp.h>
#include <lib/registry.h>
#include <platform/config.h>
#include <platform/switches.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/limiter.h>
#include <platform/perf.h>
#include <platform/sampler.h>
#include <platform/stall.h>
#ifdef NFSU_PGO_GENERATE
#include <platform/pgo.h>
#endif
#include <platform/sha256.h>
#include <fpu.h>
#include <mmx.h>
#include <ug2.h>
#include <ug2_layout.h>
#include <winapi/d3d9_native.h>
#include <winapi/kernel32.h>
#ifdef __vita__
#include "../../tools/shadercomp/shadercomp.h"
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#else
#include <host/crash.h>
#include <unistd.h>
#endif
#include <sys/stat.h>
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(__vita__) && defined(NFSU_BOOT_PROBE)
#include <psp2/io/fcntl.h>
static void bootMark(const char* path)
{
    const SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0)
        sceIoClose(fd);
}
__attribute__((constructor(101))) static void bootProbeFirst()
{
    bootMark("ux0:data/NeedForSpeedUnderground2/probe_static.txt");
}
#endif

#ifdef __vita__
// Process parameters picked up by the VitaSDK runtime.
extern "C" {
int          _newlib_heap_size_user      = 64 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize  = 4 * 1024 * 1024;
}
#endif

namespace
{

const char* const ExeName = "SPEED2.EXE";

// Guest view of the executable and its folder.
const char* const GuestGameFolder = "C:\\";
const char* const GuestExePath = "C:\\SPEED2.EXE";
const char* const CommandLine = "\"C:\\SPEED2.EXE\"";

struct Folders
{
    std::string game;       // the game's data folders
    std::string data;       // what the port and the game write
    std::string config;
    std::string log;
};

std::string join(const std::string& folder, const char* name)
{
    return folder + "/" + name;
}

#ifdef __vita__
// The data folder is the game folder and the guest's C: drive.
Folders folders(int, char**)
{
    Folders f;
    f.game = f.data = ug2::gameFolder();
    f.config = join(f.game, "NeedForSpeedUnderground2.cfg");
    f.log = join(f.game, "NeedForSpeedUnderground2.log");
    mkdir("ux0:data", 0777);
    mkdir(f.game.c_str(), 0777);
    return f;
}
#else
std::string environment(const char* name, const std::string& fallback)
{
    const char* value = getenv(name);
    return value && *value ? std::string(value) : fallback;
}

void makeFolders(const std::string& path)
{
    for (size_t slash = path.find('/', 1); slash != std::string::npos; slash = path.find('/', slash + 1))
        mkdir(path.substr(0, slash).c_str(), 0777);
    mkdir(path.c_str(), 0777);
}

// The game folder stays read-only: the guest's writes go to the data folder.
Folders folders(int argc, char** argv)
{
    Folders f;
    f.game = environment("NFSU2_GAME_DIR", "");
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "--game-dir") && i + 1 < argc)
            f.game = argv[++i];
        else if (!strncmp(argv[i], "--game-dir=", 11))
            f.game = argv[i] + 11;
    }
    while (f.game.size() > 1 && f.game.back() == '/')
        f.game.pop_back();
    f.data = environment("NFSU2_DATA_DIR", "ug2host-data");
    makeFolders(f.data);
    char resolved[PATH_MAX];
    if (realpath(f.data.c_str(), resolved))
        f.data = resolved;
    f.config = environment("NFSU2_CONFIG", join(f.game, "NeedForSpeedUnderground2.cfg"));
    f.log = environment("NFSU2_LOG", "ug2host.log");
    return f;
}
#endif

// Developer check: the user's file instead of the built-in bytes.
bool loadExecutable(const std::string& folder, std::vector<uint8_t>& image)
{
    const std::string path = join(folder, ExeName);
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
    {
        pf::logError("%s not found (exe_from_file=on)", path.c_str());
        return false;
    }
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    image.resize(size > 0 ? size_t(size) : 0);
    const size_t read = image.empty() ? 0 : fread(image.data(), 1, image.size(), file);
    fclose(file);
    if (read != image.size() || image.empty())
    {
        pf::logError("%s: reading %u bytes failed", path.c_str(), unsigned(image.size()));
        return false;
    }
    const std::string hash = pf::sha256Hex(image.data(), image.size());
    if (image.size() != ug2::layout::exeSize || hash != ug2::layout::exeSha256)
    {
        pf::logError("%s: %u bytes, SHA-256 %s; the code was generated from %u bytes, SHA-256 %s", path.c_str(),
                     unsigned(image.size()), hash.c_str(), unsigned(ug2::layout::exeSize), ug2::layout::exeSha256);
        return false;
    }
    pf::logInfo("%s: %u bytes, SHA-256 %s (exe_from_file=on)", path.c_str(), unsigned(image.size()), hash.c_str());
    return true;
}

// A file image's headers and sections at their guest addresses.
std::vector<win32::Section> imageSections(const std::vector<uint8_t>& image)
{
    std::vector<win32::Section> sections;
    sections.push_back(win32::Section{ image.data(), ug2::layout::imageBase, ug2::layout::headerSize });
    for (const ug2::layout::ImageSection& s : ug2::layout::sections)
    {
        const x86::reg32 size = std::max(s.virtualSize, s.rawSize);
        sections.push_back(win32::Section{ image.data() + s.fileOffset, s.address, std::min(s.rawSize, size) });
        sections.push_back(win32::Section{ nullptr, s.address, size });
    }
    return sections;
}

// Inflates the built-in executable bytes into the zeroed guest arena.
bool inflateImage()
{
    if (!win32::g_guestBase)
        return true;
    std::vector<ug2::image::Range> ranges;
    for (const ug2::layout::ImageRange& r : ug2::layout::imageRanges)
        ranges.push_back(ug2::image::Range{ r.address, r.size });
    std::string error;
    if (ug2::image::inflate(win32::g_guestBase, ug2::layout::imageCompressed, ug2::layout::imageCompressedBytes,
                            ranges.data(), ranges.size(), &error))
        return true;
    pf::logError("built-in %s: %s", ExeName, error.c_str());
    return false;
}

// The guest ranges of the built-in image, already in place.
std::vector<win32::Section> bakedSections()
{
    std::vector<win32::Section> sections;
    sections.push_back(win32::Section{ nullptr, ug2::layout::imageBase, ug2::layout::headerSize });
    for (const ug2::layout::ImageSection& s : ug2::layout::sections)
        sections.push_back(win32::Section{ nullptr, s.address, std::max(s.virtualSize, s.rawSize) });
    return sections;
}

}

int main(int argc, char** argv)
{
#ifdef __vita__
#ifdef NFSU_BOOT_PROBE
    bootMark("ux0:data/NeedForSpeedUnderground2/probe_main.txt");
#endif
    // A shader compile request (tools/shadercomp/vita_compile.py) runs instead of the game.
    if (shadercomp::runIfRequested("ux0:data/NeedForSpeedUnderground2/shaders"))
        sceKernelExitProcess(0);
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
#endif
    const Folders f = folders(argc, argv);
    pf::logInit(f.log.c_str());
#ifndef __vita__
    pf::crash::install();
#endif
    pf::logInfo("NeedForSpeedUnderground2 %s starting: game folder %s, data folder %s", NFSU_VERSION, f.game.c_str(), f.data.c_str());
#ifdef __vita__
    pf::logInfo("clocks: arm %d MHz, bus %d MHz, gpu %d MHz, xbar %d MHz", scePowerGetArmClockFrequency(),
                scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
#endif
    x86::mmxSelfTest();
    x86::fpuSelfTest();
#ifdef __vita__
    const bool cfgRead = pf::Config::load(f.config.c_str(), ug2::DefaultSettingsFile);
#else
    const bool cfgRead = pf::Config::load(f.config.c_str());
#endif
#ifdef __vita__
    pf::logSetConsole(NFSU_DEV_BOOL("console_log", false));
#else
    pf::logSetConsole(NFSU_DEV_BOOL("console_log", true));
#endif
#ifdef __vita__
    pf::logSetInfo(pf::Config::getBool("log_info", false));
#else
    pf::logSetInfo(pf::Config::getBool("log_info", true));
#endif
    pf::logSetDeferred(NFSU_DEV_BOOL("log_async", true));
    ug2::overlay::start(f.game);
    const std::vector<std::string> notices = ug2::notice::collect(cfgRead, f.config, ug2::readModSettings(f.game));
    if (!notices.empty())
    {
        for (const std::string& line : notices)
            pf::logError("%s", line.c_str());
        ug2::notice::show(notices);
    }
    NFSU_DEV_SET(rc::g_promoteLo, x86::reg32(NFSU_DEV_INT("promote_lo", 0)));
    NFSU_DEV_SET(rc::g_promoteSpan, x86::reg32(NFSU_DEV_INT("promote_hi", -1)) - rc::g_promoteLo);
#ifdef DEV_SETTINGS
    pf::logInfo("build switches: native functions %d, audio fast paths %d, render fast paths %d, each key can be set "
                "in the settings file (DEV_SETTINGS)", NATIVE_FUNCTIONS, AUDIO_FAST_PATHS, RENDER_FAST_PATHS);
#else
    pf::logInfo("build switches: native functions %d, audio fast paths %d, render fast paths %d, fixed in this build",
                NATIVE_FUNCTIONS, AUDIO_FAST_PATHS, RENDER_FAST_PATHS);
#endif
    pf::cores::init();
    pf::perf::init(pf::Config::getBool("timing_log", false), ug2::hitch::enabled());
    pf::limiter::init();
#ifdef NFSU_PGO_GENERATE
    pf::pgo::start(join(f.data, pf::pgo::FileName).c_str());
#endif
    pf::sampler::start(join(f.data, "samples.bin").c_str());
    pf::stall::start();
#ifdef __vita__
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
#endif

    std::vector<uint8_t> image;
    std::vector<win32::Section> sections;
    const bool fromFile = NFSU_DEV_BOOL("exe_from_file", false);
    if (fromFile)
    {
        if (!loadExecutable(f.game, image))
            pf::fatal("%s is missing or not the build the code was generated from (see the log)", ExeName);
        sections = imageSections(image);
    }
    else
    {
        if (!inflateImage())
            pf::fatal("the copy of %s built into the game is damaged (see the log)", ExeName);
        sections = bakedSections();
#ifdef DEV_TOOLS
        ug2::image::checkJumpTables(win32::g_guestBase);
#endif
        struct stat info;
        pf::logInfo("%s: built in (%u bytes in %u ranges from %u, SHA-256 %s)%s", ExeName,
                    unsigned(ug2::layout::imageBytes), unsigned(ug2::layout::imageRangeCount),
                    unsigned(ug2::layout::imageCompressedBytes), ug2::layout::exeSha256,
                    stat(join(f.game, ExeName).c_str(), &info) == 0 ? "; the game folder's copy is not used" : "");
    }
    if (!pf::gxm::Device::get().init())
        pf::fatal("graphics initialisation failed");
    if (NFSU_DEV_BOOL("gxm_program_list", true))
        pf::gxm::Device::get().usePrograms(join(f.data, "gxm_programs.bin").c_str());

    win32::File::setDataDirectory((f.data + "/").c_str());
    win32::File::setCdDirectory((f.game + "/").c_str());
    win32::File::setOverlay(ug2::overlay::hostFiles());
#ifdef NFSU_XYZ_ACCOUNTS
    ug2::cloud::configureGame(f.data);
#endif
    win32::registry::load(join(f.data, "registry.txt").c_str());
    ug2::language::configure(f.game);
    win32::kernel32::setModulePath(GuestExePath);
    win32::kernel32::setResourceSection(ug2::layout::imageBase, ug2::layout::resourceSection);
    ug2::bankcode::install();
    pf::logInfo("ug2: not ported yet: button prompts, "
                "memory pool report, translated bank routines");
    {
        ug2::Application app(CommandLine, sections);
        std::vector<win32::Section>().swap(sections);
        std::vector<uint8_t>().swap(image);
        ug2::modrt::applyPatches(win32::g_guestBase);
        ug2::unlimiter::configure(f.game, (new win32::MemMap(ug2::unlimiter::TableBytes))->getBlockStart(),
                                  ug2::modrt::unlExtraCustomization);
        ug2::unlimiter::strings::install(app);
        ug2::carsound::configure(f.game, (new win32::MemMap(ug2::carsound::blockBytes()))->getBlockStart());
#ifdef DEV_TOOLS
        ug2::console::configure(app);
#endif
        ug2::guestmodule::install(&app, f.game);
        ug2::carorder::configure();
        ug2::bvf::configure(f.game);
        ug2::bvf::startStage6(app);
        ug2::bvf::game::install();
        ug2::mixer::configure(app);
        ug2::cull::configure(app);
        ug2::mixstats::configure(app);
        ug2::split::configure(app);
        ug2::sndq::configure(app);
        ug2::music::configure(app);
        ug2::speechload::configure(app);
        ug2::boot::configure(app);
        ug2::textentry::configure(app);
        ug2::padbind::configure(app);
        ug2::onlinemenu::configure(app);
        ug2::hitch::configure(app);
        ug2::textures::configure(app);
        win32::memlog::configure(ug2::frontend::frameCounter);
        ug2::scenery::configure();
        ug2::visibility::configure();
        ug2::offload::configure();
#ifdef DEV_TOOLS
        ug2::drawobj::configure();
        if (ug2::drawobj::baking())
            ug2::visibility::g_on = false;
        if (NFSU_DEV_BOOL("d3d_record_test", false))
            ug2::dev::recordTest();
        if (NFSU_DEV_BOOL("winsock_test", false))
            ug2::dev::winsockTest(app);
#endif
        ug2::movies::configure(app);
        roam::game::boot(f.game, &app);
        if (!win32::File::setCurrentDirectory(GuestGameFolder))
            pf::fatal("%s (the game folder) is missing", GuestGameFolder);
#ifdef DEV_TOOLS
        if (!fromFile)
        {
            ug2::image::checkUnbakedText(win32::g_guestBase);
            ug2::image::guardText(win32::g_guestBase);
        }
#endif
        app.execute();
        ug2::sndq::shutdown();
        // The deferred device calls finish before the application goes.
        win32::d3d9::bridge::drain();
    }
    pf::logInfo("NeedForSpeedUnderground2 exiting");
    pf::stall::stop();
    pf::sampler::stop();
#ifdef NFSU_PGO_GENERATE
    pf::pgo::stop();
    pf::pgo::write();
#endif
    pf::gxm::Device::get().shutdown();
    pf::logShutdown();
#ifdef __vita__
    sceKernelExitProcess(0);
#else
    // As on the Vita: no static destructors while job workers and guest threads still run.
    fflush(nullptr);
    _exit(0);
#endif
    return 0;
}
