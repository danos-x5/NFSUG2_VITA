// The race trip's cover: the Revived fork's (MIT), composed when its lines change and drawn over every frame while
// mprace.c drives the game's menus and loads.

#include "tripcover.h"
#include "tripcover_glue.h"
#include "tripcoverpicture.h"
#include "tripcovertext.h"
#include "../ug2/ownscreens.h"

#include <platform/config.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/overlay.h>
#include <platform/switches.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <recomp.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" const char* language_name(void);

namespace roam { namespace tripcover {

namespace
{

using x86::reg32;

const reg32 FEng = 0x008384c4, GameFlow = 0x008654a4;
const reg32 IsPushed = 0x0052cf60;      // cdecl (package name) -> al
const reg32 HidePopup = 0x004ac9b0;     // cdecl (its argument's slot is written)
const reg32 PackageNext = 0x04, PackagePrev = 0x08, PackageName = 0x0c, PackagePriority = 0x18;
const reg32 TopPriority = 0x7fff;     // the list is kept sorted by priority: dialogs got 4 and were re-sorted over us
const reg32 ListHead = 0xe4, ListTail = 0xe8;  // the active packages, drawn and offered keys from the head
const reg32 FlowMenus = 3;

bool s_installed = false;
std::atomic<bool> s_shown{false};
reg32 s_raised = 0, s_raisedPriority = 0;   // the game's loading screen, during a draw
reg32 s_loading = 0, s_worldLoading = 0, s_popupMenus = 0, s_popupWorld = 0;
std::string s_lines;
pf::LwMutex s_lock{"trip_cover"};   // the picture and its texture, with the frame's submit
Picture s_picture;
uint32_t s_version = 0, s_uploaded = 0;
pf::render::TextureStorage* s_texture = nullptr;

reg32 call(win32::WinApplication* app, x86::CPU& cpu, reg32 address, std::initializer_list<reg32> args, reg32 self = 0)
{
    const x86::CPU saved = cpu;
    reg32 sp = cpu.esp;
    for (const reg32* it = args.end(); it != args.begin();)
    {
        --it;
        sp -= 4;
        rc::st32(sp, *it);
    }
    sp -= 4;
    rc::st32(sp, 0);
    cpu.esp = sp;
    cpu.ecx = self;
    app->dynamic_call(address, cpu);
    const reg32 result = cpu.eax;
    cpu = saved;
    return result;
}

bool pushed(win32::WinApplication* app, x86::CPU& cpu, reg32 name)
{
    return (call(app, cpu, IsPushed, { name }) & 0xff) != 0;
}

std::string guestString(reg32 at)
{
    std::string s;
    for (int i = 0; at && i < 64; ++i)
    {
        const char c = char(rc::ld8(at + reg32(i)));
        if (!c)
            break;
        s += c;
    }
    return s;
}

// A package to the list's end: drawn over dialogs and banners.
bool toEnd(reg32 ours)
{
    const reg32 fe = rc::ld32(FEng), mg = fe ? rc::ld32(fe + 8) : 0;
    const reg32 tail = mg ? rc::ld32(mg + ListTail) : 0;
    if (!mg || !ours || !tail || tail == ours)
        return false;
    const reg32 next = rc::ld32(ours + PackageNext), prev = rc::ld32(ours + PackagePrev);
    if (prev)
        rc::st32(prev + PackageNext, next);
    else
        rc::st32(mg + ListHead, next);
    if (next)
        rc::st32(next + PackagePrev, prev);
    rc::st32(tail + PackageNext, ours);
    rc::st32(ours + PackagePrev, tail);
    rc::st32(ours + PackageNext, 0);
    rc::st32(mg + ListTail, ours);
    return true;
}

// From the list's end to its priority's place.
void toPlace(reg32 p)
{
    const reg32 fe = rc::ld32(FEng), mg = fe ? rc::ld32(fe + 8) : 0;
    if (!mg || rc::ld32(mg + ListTail) != p)
        return;
    reg32 next = rc::ld32(mg + ListHead);
    while (next != p && int32_t(rc::ld32(next + PackagePriority)) <= int32_t(rc::ld32(p + PackagePriority)))
        next = rc::ld32(next + PackageNext);
    if (next == p)
        return;
    const reg32 last = rc::ld32(p + PackagePrev), prev = rc::ld32(next + PackagePrev);
    rc::st32(last + PackageNext, 0);
    rc::st32(mg + ListTail, last);
    rc::st32(p + PackageNext, next);
    rc::st32(p + PackagePrev, prev);
    rc::st32(next + PackagePrev, p);
    if (prev)
        rc::st32(prev + PackageNext, p);
    else
        rc::st32(mg + ListHead, p);
}

bool named(reg32 at, const char* name)
{
    size_t i = 0;
    while (at && name[i] && char(rc::ld8(at + reg32(i))) == name[i])
        ++i;
    return at && !name[i] && !rc::ld8(at + reg32(i));
}

// The game's loading screen in the active list, or 0.
reg32 gameLoading()
{
    const reg32 fe = rc::ld32(FEng), mg = fe ? rc::ld32(fe + 8) : 0;
    reg32 p = mg ? rc::ld32(mg + ListHead) : 0;
    for (int k = 0; p && k < 64; ++k, p = rc::ld32(p + PackageNext))
    {
        const reg32 name = rc::ld32(p + PackageName);
        if (named(name, "PC_Loading.fng") || named(name, "HUD_World_Loading.fng"))
            return p;
    }
    return 0;
}

bool devLog()
{
#ifdef DEV_TOOLS
    return true;
#else
    return NFSU_DEV_BOOL("pad_log", false);
#endif
}

#ifdef DEV_TOOLS
// A trip's draw order, each change of it.
void logDraw()
{
    static std::string s_last;
    static unsigned s_draw;
    ++s_draw;
    const reg32 fe = rc::ld32(FEng), mg = fe ? rc::ld32(fe + 8) : 0;
    std::vector<std::pair<int32_t, std::string>> list;
    for (reg32 p = mg ? rc::ld32(mg + ListHead) : 0; p && list.size() < 64; p = rc::ld32(p + PackageNext))
        list.emplace_back(int32_t(rc::ld32(p + PackagePriority)), guestString(rc::ld32(p + PackageName)));
    std::stable_sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first < b.first; });
    std::string text;
    for (auto& p : list)
        text += " " + p.second + "(" + std::to_string(p.first) + ")";
    if (text != s_last)
        pf::logInfo("tripcover: draw %u flow %u:%s", s_draw, unsigned(rc::ld32(GameFlow)), text.c_str());
    s_last = text;
}

// trip_cover_test="N,M": sample texts from front-end frame N.
bool testState(TripCoverState* s)
{
    static const char* const spec = NFSU_DEV_STRING("trip_cover_test", "");
    static long frames = 0;
    if (!spec[0])
        return false;
    const long at = atol(spec), hold = strchr(spec, ',') ? atol(strchr(spec, ',') + 1) : 1200;
    if (rc::ld32(GameFlow) == FlowMenus || frames > at)
        ++frames;
    if (frames < at || frames >= at + hold)
        return false;
    memset(s, 0, sizeof *s);
    s->kind = "URL race";
    s->step = (frames - at) / 600 % 2 ? "Back to free roam" : "Waiting for the others";
    s->stage = 3;
    s->heats = 3;
    s->heat = 2;
    snprintf(s->track, sizeof s->track, "Market Street");
    s->me = 1;
    const char* const names[6] = { "Ann", "Bob", "Cyra", "Dee", "Eli", "Fox" };
    for (int i = 0; i < 6; ++i)
    {
        snprintf(s->names[i], 32, "%s", names[i]);
        snprintf(s->stand[i].name, 32, "%s", names[5 - i]);
        s->stand[i].points = 20 - 3 * i;
        if ((frames - at) / 600 % 2)
        {
            snprintf(s->res[i].name, 32, "%s", names[i]);
            s->res[i].finished = i < 5;
            s->res[i].time = 95.5f + 2.25f * float(i);
            s->res[i].ours = i == 1;
        }
    }
    s->nplayers = s->nstand = 6;
    s->nres = (frames - at) / 600 % 2 ? 6 : 0;
    s->counts = 2;
    s->prize = 300;
    return true;
}
#endif

bool wanted()
{
    return s_shown.load(std::memory_order_acquire);
}

// The picture, then this moment's spinner frame over its place.
bool draw(pf::render::Frame& frame, uint32_t width, uint32_t height, uint16_t viewport, pf::render::DrawCall* out)
{
    pf::LwLockGuard lock(s_lock);
    if (s_picture.pixels.empty())
        return false;
    pf::gxm::Device& gpu = pf::gxm::Device::get();
    if (!s_texture)
    {
        const pf::texmem::Tag ui{ pf::texmem::OwnerUi, -1 };
        s_texture = gpu.createTexture({ pf::texture::FormatARGB8888, 1, false, false, uint16_t(Width),
                                        uint16_t(s_picture.rows), true }, &ui);
        if (!s_texture)
            return false;
    }
    if (s_uploaded != s_version)
    {
        gpu.writeTexture(s_texture, 0, 0, s_picture.pixels.data(), Width * 4);
        s_uploaded = s_version;
    }
    const float rows = float(s_picture.rows), image = float(Height) / rows;
    pf::render::OverlayQuad quads[2] = { { 0.0f, 0.0f, float(Width), float(Height), 0.0f, 0.0f, 1.0f, image, 0xffffffffu } };
    uint32_t count = 1;
    if (const int d = s_picture.spinSize)
    {
        const int k = int(pf::ticksUs() % SpinTurnUs * SpinFrames / SpinTurnUs);
        const float x = float(s_picture.spinX), y = float(s_picture.spinY);
        quads[count++] = { x, y, x + float(d), y + float(d), float(k * d) / float(Width), image,
                           float((k + 1) * d) / float(Width), (float(Height) + float(d)) / rows, 0xffffffffu };
    }
    return pf::render::overlayDraw(frame, s_texture, quads, count, width, height, viewport, out);
}

const pf::render::OverlaySource CoverSource = { wanted, draw };

// The fork's set(): composes on change; empty hides it.
void show(const std::string& lines)
{
    if (lines == s_lines)
        return;
    s_lines = lines;
    if (lines.empty())
    {
        s_shown.store(false, std::memory_order_release);
        pf::LwLockGuard lock(s_lock);
        if (s_texture)
            pf::gxm::Device::get().release(s_texture);
        s_texture = nullptr;
        Picture().pixels.swap(s_picture.pixels);
        if (devLog())
            pf::logInfo("tripcover: off");
        return;
    }
    const uint64_t start = pf::ticksUs();
    Picture next;
    compose(lines, &next);
    {
        pf::LwLockGuard lock(s_lock);
        std::swap(s_picture, next);
        ++s_version;
    }
    if (devLog())
        pf::logInfo("tripcover: %s in %u us: %s", s_shown.load() ? "new lines" : "on", unsigned(pf::ticksUs() - start),
                    lines.substr(lines.rfind('>') + 1, lines.size() - lines.rfind('>') - 2).c_str());
    s_shown.store(true, std::memory_order_release);
}

}

void install()
{
    if (s_installed)
        return;
    s_installed = true;
    s_loading = ug2::ownscreens::guestName("PC_Loading.fng");
    s_worldLoading = ug2::ownscreens::guestName("HUD_World_Loading.fng");
    s_popupMenus = ug2::ownscreens::guestName("Chyron_FE.fng");
    s_popupWorld = ug2::ownscreens::guestName("Chyron_IG.fng");
    pf::render::g_coverSource = &CoverSource;
}

bool up()
{
    return s_shown.load(std::memory_order_relaxed);
}

bool loading(win32::WinApplication* app, x86::CPU& cpu)
{
    return s_installed && rc::ld32(FEng) && (pushed(app, cpu, s_loading) || pushed(app, cpu, s_worldLoading));
}

// Each package change renumbers all priorities.
void beforeDraw(bool last)
{
    s_raised = up() || !last ? 0 : gameLoading();
    if (s_raised)
    {
        s_raisedPriority = rc::ld32(s_raised + PackagePriority);
        rc::st32(s_raised + PackagePriority, TopPriority);
        toEnd(s_raised);
    }
#ifdef DEV_TOOLS
    logDraw();
#endif
}

void afterDraw()
{
    if (!s_raised)
        return;
    rc::st32(s_raised + PackagePriority, s_raisedPriority);
    toPlace(s_raised);
    s_raised = 0;
}

void hidePopup(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!s_installed || !rc::ld32(FEng))
        return;
    const reg32 name = rc::ld32(GameFlow) == FlowMenus ? s_popupMenus : s_popupWorld;
    if (!pushed(app, cpu, name))
        return;
    call(app, cpu, HidePopup, { 0 });
    if (devLog())
        pf::logInfo("tripcover: the EA Trax pop-up taken down (%s)", guestString(name).c_str());
}

void frame(win32::WinApplication*, x86::CPU&)
{
    if (!s_installed)
        return;
    TripCoverState s;
    bool covered = roam_trip_cover_state(&s) != 0;
#ifdef DEV_TOOLS
    covered = testState(&s) || covered;
#endif
    if (!covered && !up())
        return;
    show(covered ? lines(s, languageOf(language_name())) : std::string());
}

}}
