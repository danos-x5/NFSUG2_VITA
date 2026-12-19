// The Vita host of roam_game.c: guest memory and calls, options from the cfg, logs, clocks, and the hooks' entries.
// Only NFSU_ONLINE builds have free roam; a build without it gets the hooks' stand-ins at the end.
#include "game.h"
#include "menuapi_host.h"
#include "paintwork.h"
#include "carunpack.h"
#include "cartex.h"
#include "crib.h"
#include "roam_host_vita.h"
#include "carrule.h"
#include "racelobby.h"
#include "roam_core.h"
#include "relay.h"
extern "C" {
#include "roam_plat.h"
}
#include "tripcover_glue.h"
#include "tripquiet.h"
#include "vlan.h"
#include "xyzident.h"
#include "../ug2/online_game.h"
#include "../ug2/padbind.h"
#include "../ug2/racenames.h"
#include "../ug2/tripquiet.h"
#include "../dev/cartime.h"

#include <lib/audio.h>
#include <lib/file.h>
#include <lib/gamepad.h>
#include <lib/heap.h>
#include <lib/guest.h>
#include <lib/memmap.h>
#include <winapi/ws2_32.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/texmem.h>
#include <platform/time.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <thread>

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif
#define ROAM_LINKS_DEFAULT 32   // free_roam_links

#ifdef NFSU_ONLINE

extern "C"
{
uint8_t* roam_guest_base = nullptr;

void     roam_game_frame(CPU* c);
void     roam_game_hud(CPU* c);
int      roam_game_inert(uint32_t car, uint32_t mode, uint32_t from);
int      roam_game_ghost_pair(uint32_t contact);
void     roam_game_contact(CPU* c, void (*orig)(CPU*));
void     roam_game_camera_cars(CPU* c, void (*orig)(CPU*));
void     roam_game_goals(CPU* c, void (*orig)(CPU*));
uint32_t roam_game_texture(uint32_t h);
void     roam_map_events_drawn(uint32_t list);
uint32_t roam_game_pool(uint32_t name, uint32_t count);
int      roam_game_loader_release(CPU* c);
void     roam_game_extra_freed(CPU* c);
extern uint32_t roam_extra_at, roam_extra_size;
int      roam_game_pool_grow(uint32_t size);
int      roam_game_purge(CPU* c, uint32_t ret);
int      roam_game_purge_finish(CPU* c);
extern int roam_purge_pending;
int      roam_game_paint_later(uint32_t textures);
int      roam_game_read_wait(void);
int      roam_game_read_car(void);
int      roam_game_slot_held(int k);
void     roam_game_read_took(int64_t us);
void     roam_game_read_probe(int phase, int64_t us);
int      roam_game_roaming_now(void);
int      roam_vita_policy(void);
void     mprace_frame(CPU* c);
void     mpcredit_frame(CPU* c);
int      mprace_owns_input(void);
int      mprace_covered(void);
int      mprace_under_way(void);
int      mprace_phase(void);
void     mprace_quit_heard(uint8_t* m, int n, uint32_t from);
void     mprace_pause_msg_seen(CPU* c);
int      mpcredit_crib_msg(CPU* c);
void     mpcredit_profile_written(const char* path);
int      roam_game_card(CPU* c);
int      roam_remote_up(void);
int      roam_remote_open(CPU* c, uint32_t hash);
void     roam_remote_frame(CPU* c);
int      roam_remote_answer(void);
int      roam_remote_card(CPU* c);
int      roam_game_cmd(CPU* c, const char* args, long* wait_start);
int      career_fe_active(const char* name);
uint32_t roam_vita_new(uint32_t size);
int      roam_game_crib_ask(CPU* c, uint32_t from, int why);
void     roam_game_crib_go(CPU* c);
void     roam_game_ready(CPU* c);
int      roam_vita_net_state(void);
int      roam_game_trip(int online);
uint8_t  roam_vita_refusal(void);
int      roam_game_menu_state(int trip_online);
int      roam_game_shown(void);
int      roam_game_other_car(uint32_t car);
int      roam_game_race_info(uint32_t lobby, uint32_t hash, int bits, int rating, RaceInfoView* out);
void     roam_vita_join_race(uint32_t host, uint32_t lobby, uint32_t race);
int      roam_game_race_lobby(RaceLobbyView* out);
int      roam_game_race_facts(RaceFactsView* out);
int      roam_game_race_fee(void);
int      roam_game_race_on(void);
void     roam_game_race_name(char* out, unsigned size, const char* lan);
void     roam_vita_lobby_act(int act);
int      roam_game_travel(float x, float y);
int      roam_game_place(float* x, float* y);
const char* roam_game_peer_name(uint32_t id);
void     drift_frame(CPU* c, int on);
int      drift_owned(void);
int      drift_message_skipped(uint32_t hud);
int      drift_active(void);
void     roam_vita_audio_mix(int32_t* acc, unsigned frames, unsigned rate);
}

namespace roam { namespace lobbypad { uint32_t filter(uint32_t inputs, uint64_t now); } }

namespace
{

const uint32_t WakeReturn = 0x004048b6;          // the null brain's wake-up (0x404890), as roam_game_inert names it
const uint32_t ReadsQueued = 0x00864F54;         // the queued reads, 0x57EF60's result
const uint32_t LoadCheckReturn = 0x0063a2bf;     // a load step's memory check, as roam_game_purge names it
const uint32_t TrafficLevel = 0x0089e7a8;        // race parameters: traffic level (the boot race's 0x864FBC goes here)
const uint32_t TrafficMinimum = 1;
const uint32_t GameFlow = 0x008654a4;            // 3 the front end, 6 the world
const uint32_t GameMode = 0x00850078;            // 1 the career


const uint32_t ProfileName = 0x0083a9e0;        // player 1's profile name (32 bytes)
[[maybe_unused]] const uint16_t QuitPort = 3659;               // mprace.c's quit notice (his racehorn.c HORN_PORT)

bool s_booted;
bool s_activated;                                 // online features for the whole run: only boot() writes it
bool s_tripOnline;                                // this trip's answer; none is offline
bool s_tripAsked;                                 // an answer, or the boot's free roam
bool s_ready;                                     // roam_game.c's session made
uint32_t s_cribFrom;                              // the crib question's package (0x558790's from)
bool s_waiting;                                   // Online answered, the join not settled
bool s_waitStart;                                 // ...at a front-end start, not the crib

// A front-end start of career free roam held for the question: the method's call, made once answered.
struct HeldStart
{
    bool held = false;
    bool reask = false;
    roam::crib::Start which = roam::crib::ResumeItem;
    uint32_t self = 0;
    uint32_t args[5] = {};
    uint32_t from = 0;                            // the dialog's package, whose handler gets the answer
    void (*guest)(win32::WinApplication*, x86::CPU&) = nullptr;
};
HeldStart s_start;
void (*s_startGuests[roam::crib::StartCount])(win32::WinApplication*, x86::CPU&);
const uint32_t DialogUp = 0x00838974;
const uint32_t GameCareer = 0x0085ad40;          // GCareer: its flags at +0x7AFC (count), +0x7B00 (hash, byte +6)
const uint32_t CareerLoaded = 0x0083a9e0 + 0x20;
uint64_t s_waitFrom;
const uint64_t ConnectWaitUs = 10000000;          // as Net's ten joins a second apart
long s_frame;
roam::VirtualLan* s_lan;
long s_tapUntil[win32::controls::KeyCount];
unsigned s_saveCommits;
win32::WinApplication* s_app;
x86::CPU* s_cpu;
roam::game::Guest s_guest;

#ifdef DEV_TOOLS
unsigned s_testEngage;

roam::game::ConsoleFrame s_consoleFrame;

// The remote console's cmd: th0mk's test commands and "engage".
int consoleCommand(void* cpu, const char* command, long* wait)
{
    if (!strcmp(command, "engage"))
    {
        ++s_testEngage;
        return 1;
    }
    return roam_game_cmd(static_cast<CPU*>(cpu), command, wait);
}


// Test aids (Vita3K runs): free_roam_test="<frames>:<command>;..." runs th0mk's test commands (roam_game_cmd, "open
// NAME", "pull", "lobby", ...) once free roam has run that many frames, a wait command until it ends, "engage" presses Engage; free_roam_test_crib
// sends the crib's Return to Explore Mode Yes, as mprace.c's way back does.
void testAids(CPU* v)
{
    static const char* const script = NFSU_DEV_STRING("free_roam_test", "");
    static const bool crib = NFSU_DEV_BOOL("free_roam_test_crib", false);
    static long roaming, cribAt;
    static size_t next;
    static bool sent;
    if (crib)
    {
        const bool up = career_fe_active("UI_CareerCrib.fng") && !career_fe_active("MC_Main.fng");
        cribAt = up ? (cribAt ? cribAt : s_frame) : 0;
        sent = up && sent;
        if (up && !sent && s_frame - cribAt > 120)
        {
            const uint32_t name = roam_vita_new(32);
            memcpy(win32::g_guestBase + name, "UI_CareerCrib.fng", 18);
            const uint32_t args[2] = { 0x451e768eu, name };
            roam_vita_call(0x0055dda0, 0, 0, 2, args);
            sent = true;
            pf::logInfo("roam: test: the crib's Return to Explore Mode, Yes");
        }
    }
    if (!roam_game_roaming_now())
        return;
    ++roaming;
#ifdef DEV_TOOLS
    static const long badCallAt = NFSU_DEV_INT("free_roam_test_bad_call", 0);
    if (badCallAt > 0 && roaming == badCallAt)
    {
        const uint32_t args[2] = { 0x1234u, 0x5678u };
        roam_vita_call(0, 0, 0, 2, args);
    }
#endif
    const std::string text(script);
    while (next < text.size())
    {
        size_t end = text.find(';', next);
        if (end == std::string::npos)
            end = text.size();
        const std::string item = text.substr(next, end - next);
        const size_t colon = item.find(':');
        if (colon == std::string::npos || roaming < atol(item.c_str()))
            return;
        const std::string command = item.substr(colon + 1);
        static long wait = -1;
        if (wait < 0)
            pf::logInfo("roam: test: %s (free roam frame %ld)", command.c_str(), roaming);
#ifdef DEV_TOOLS
        const int menu = roam::menuapi::testCommand(command);
        if (menu == 0)
        {
            wait = 0;
            return;
        }
#else
        const int menu = -1;
#endif
        if (menu > 0)
            ;
        else if (command == "engage")
            ++s_testEngage;
        else if (!roam_game_cmd(v, command.c_str(), &wait))
            return;
        wait = -1;
        next = end + 1;
    }
}

}

extern "C" int roam_vita_test_laps(void)
{
    return NFSU_DEV_INT("free_roam_test_laps", 0);
}

namespace
{

// trip_popup_test: a pop-up every N frames.
void popupTest(bool trip)
{
    static const int every = NFSU_DEV_INT("trip_popup_test", 0);
    if (!(trip || roam_game_roaming_now()) || every <= 0 || s_frame % every != 0)
        return;
    const uint32_t song = 0x007ecd80 + 0x10 * uint32_t(s_frame / every % 27);
    roam_vita_call(0x004ac9f0, 0, 0, 1, &song);
}

// trip_race_test: an AI drives, or the player quits.
void raceTest(bool race)
{
    static const char* const spec = NFSU_DEV_STRING("trip_race_test", "");
    static const uint32_t Coordinator = 0x008900d8, Player = 0x008900ac, Control = 0x0089008c;
    static long racing, paused;
    static bool ai;
    if (!*spec)
        return;
    const uint32_t co = rc::ld32(Coordinator), player = rc::ld32(Player);
    const bool on = race && co && rc::ld32(co) == 4;
    if (!strcmp(spec, "ai"))
    {
        if (on != ai)
            rc::st32(Control, on ? 3 : 0);
        ai = on;
    }
    else if (!race)
        racing = paused = 0;
    else if (on && !paused && ++racing >= atol(spec) && player)
    {
        const uint32_t arg = rc::ld32(player + 8);
        roam_vita_call(0x005f4230, co, 0, 1, &arg);
        paused = 1;
        pf::logInfo("roam: test: the race paused");
    }
    else if (paused && career_fe_active("UI_pause.fng") && ++paused == 90)
    {
        static const uint32_t name = roam_vita_new(32);
        memcpy(win32::g_guestBase + name, "UI_Pause.fng", 13);
        const uint32_t args[2] = { 0x30ed2368u, name };
        roam_vita_call(0x0055dda0, 0, 0, 2, args);
        pf::logInfo("roam: test: the pause menu's Quit, Yes");
    }
}

// Every 10 s: the indexed traffic cars, the traffic level and the Cars pool's use.
void devStats()
{
    static long next = 300;
    if (s_frame < next)
        return;
    next = s_frame + 300;
    const uint32_t world = rc::ld32(0x00890080), n = world ? rc::ld32(world + 0x10) : 0;
    unsigned traffic = 0, cars = 0;
    for (uint32_t i = 0; i < n && i < 22; ++i)
    {
        const uint32_t car = rc::ld32(world + 0x1c + 4 * i);
        if (!car)
            continue;
        ++cars;
        traffic += rc::ld32(car + 0x24) == 4;
    }
    const uint32_t pool = rc::ld32(0x00828164);
    pf::logInfo("roam: dev f=%ld indexed cars %u, traffic %u, traffic level %u, Cars pool %u of %u KB", s_frame, cars,
                traffic, rc::ld32(TrafficLevel), pool ? rc::ld32(pool + 0x28) / 1024 : 0,
                pool ? rc::ld32(pool + 0x24) / 1024 : 0);
}

// ai_probe=N: every N frames, each world car's driver, physics mode, place and speed.
void aiProbe()
{
    static const int every = NFSU_DEV_INT("ai_probe", 0);
    static long frames;
    if (every <= 0 || ++frames % every)
        return;
    const uint32_t world = rc::ld32(0x00890080), n = world ? rc::ld32(world + 0x10) : 0;
    if (!n)
        return;
    std::string line;
    char item[96];
    for (uint32_t i = 0; i < n && i < 22; ++i)
    {
        const uint32_t car = rc::ld32(world + 0x1c + 4 * i);
        if (!car)
            continue;
        const float vx = rc::ldf32(car + 0x70), vy = rc::ldf32(car + 0x74), vz = rc::ldf32(car + 0x78);
        snprintf(item, sizeof(item), " [%u d%u p%u a%u %.0f,%.0f %.1fm/s]", unsigned(i), unsigned(rc::ld32(car + 0x24)),
                 unsigned(rc::ld32(car + 0x28)), unsigned(rc::ld8(car + 0x550)), double(rc::ldf32(car + 0x60)),
                 double(rc::ldf32(car + 0x64)), double(std::sqrt(vx * vx + vy * vy + vz * vz)));
        line += item;
    }
    const uint32_t race = rc::ld32(0x00890118);
    pf::logInfo("ai probe f=%ld flow %u mode 0x%x track %u traffic %u opponents %u racers 0x%x %u on %d roaming %d race %d:%s",
                frames, unsigned(rc::ld32(GameFlow)), unsigned(rc::ld32(GameMode)), unsigned(rc::ld32(0x0089e7a0)),
                unsigned(rc::ld32(TrafficLevel)), unsigned(rc::ld32(0x0089e7c4)), unsigned(race),
                race ? unsigned(rc::ld32(race + 0xc40)) : 0u, int(s_activated && s_tripOnline),
                s_activated ? roam_game_roaming_now() : -1, s_activated ? roam_game_race_on() : -1, line.c_str());
}
#endif

CPU view(const x86::CPU& c)
{
    CPU v;
    v.eax = c.eax;
    v.ecx = c.ecx;
    v.edx = c.edx;
    v.ebx = c.ebx;
    v.esp = c.esp;
    v.ebp = c.ebp;
    v.esi = c.esi;
    v.edi = c.edi;
    v.eip = 0;
    return v;
}

// The guest call a hook is around, for roam_game.c's orig().
void origCall(CPU*)
{
    s_guest(s_app, *s_cpu);
}

struct Current
{
    win32::WinApplication* app;
    x86::CPU* cpu;
    roam::game::Guest guest;
    Current(win32::WinApplication* a, x86::CPU& c, roam::game::Guest g = nullptr)
        : app(s_app), cpu(s_cpu), guest(s_guest)
    {
        s_app = a;
        s_cpu = &c;
        s_guest = g;
    }
    ~Current()
    {
        s_app = app;
        s_cpu = cpu;
        s_guest = guest;
    }
};

win32::controls::Key tapKey(unsigned dik)
{
    return dik == 0x01 ? win32::controls::KeyEscape : dik == 0x1c ? win32::controls::KeyEnter : dik == 0xcb ? win32::controls::KeyLeft
                                                                                               : win32::controls::KeyCount;
}

// The runtime's taps as pad buttons: the menus read the pad, not keys.
void tapKeys()
{
    namespace c = win32::controls;
    uint32_t pad = 0;
    for (int k = 0; k < c::KeyCount; ++k)
        if (s_tapUntil[k] > s_frame)
            pad |= k == c::KeyEscape ? c::bit(c::Circle) : k == c::KeyEnter ? c::bit(c::Cross) : k == c::KeyLeft ? c::bit(c::DpadLeft) : 0;
    win32::Gamepad::setRuntimePad(pad);
}

// The races' per-frame work: the trip, the career's win, the quit notices, the player's input, a profile written.
void raceFrame(CPU* v)
{
    mprace_frame(v);
    mpcredit_frame(v);
    uint8_t b[roam::relay::MaxPayload];
    uint32_t from = 0;
    for (int n; s_lan && (n = s_lan->takeRuntime(b, int(sizeof(b)), &from)) > 0;)
        mprace_quit_heard(b, n, from);
    tapKeys();
    win32::Gamepad::setPlayerMuted(mprace_owns_input() != 0);
    const unsigned commits = win32::File::saveCommits();
    if (commits != s_saveCommits)
    {
        s_saveCommits = commits;
        char name[33] = {};
        for (int i = 0; i < 32 && rc::ld8(ProfileName + i) >= 0x20; ++i)
            name[i] = char(rc::ld8(ProfileName + i));
        if (name[0])
            mpcredit_profile_written((std::string("save/NFS Underground 2/") + name).c_str());
    }
}

uint32_t menuState()
{
    return uint32_t(roam_game_menu_state(s_tripOnline));
}

roam::menuapi::NetState menuNet()
{
    return roam::menuapi::NetState(roam_vita_net_state());
}

bool menuRefusedFull()
{
    return roam_vita_refusal() == roam::relay::Full;
}

void menuRestart()
{
    roam_game_trip(0);
    roam_game_trip(1);
}

bool menuRace(const roam::MenuLink::RaceRow& row, roam::menuapi::Race* out, bool* counts, bool* side)
{
    RaceInfoView v;
    if (!roam_game_race_info(row.lobby, row.race, row.bits, row.rating, &v))
        return false;
    out->kind = roam::menuapi::raceKind(v.mode);
    out->reward = v.reward;
    out->stage = v.stage;
    out->fit = roam::menuapi::CarFit(v.fit);
    out->rating = v.rating;
    out->mine = v.mine;
    out->cap = v.cap;
    out->why = roam::menuapi::Why(v.why);
    if (out->why == roam::menuapi::Why::Said)
        out->said = row.word.text;
    out->loaner = row.ruled && rv_loaner(&row.word);
    *counts = v.counts != 0;
    *side = v.side != 0;
    return true;
}

static_assert(int(roam::menuapi::RaceState::Choosing) == RACE_STATE_CHOOSING && int(roam::menuapi::Who::Everyone) == RACE_WHO_EVERYONE
              && int(roam::menuapi::CarFit::Strong) == CAR_STRONG && int(roam::menuapi::RaceNote::Count) == RACE_NOTE_COUNT
              && int(roam::menuapi::RaceNote::Left) == RACE_NOTE_LEFT && int(roam::menuapi::Why::Said) == RACE_WHY_SAID, "racelobby.h's values are menuapi.h's");

bool menuRaceLobby(roam::menuapi::RaceLobby* out)
{
    RaceLobbyView v;
    if (!roam_game_race_lobby(&v))
        return false;
    out->lobbyId = v.id;
    out->raceHash = v.race;
    out->kind = roam::menuapi::raceKind(v.mode);
    out->state = roam::menuapi::RaceState(v.state);
    out->players = v.players;
    out->max = v.max;
    out->host = v.host;
    out->mine = v.mine != 0;
    out->canStart = v.may != 0;
    out->car = v.car;
    out->cars = v.cars;
    out->rating = v.rating;
    out->of = v.of;
    out->weak = v.weak != 0;
    out->strong = v.strong;
    out->who = roam::menuapi::Who(v.who);
    out->whoStage = v.who_stage;
    out->solo = v.solo != 0;
    out->startsIn = v.starts;
    out->awayIn = v.away;
    out->reward = v.reward;
    out->stage = v.stage;
    out->laps = v.laps;
    out->heats = v.heats;
    out->track = v.track;
    out->loaner = v.loaner;
    RaceFactsView facts;
    if (roam_game_race_facts(&facts))
        out->facts = roam::menuapi::raceFacts(facts);
    return true;
}

void menuRaceAct(roam::menuapi::RaceAct act)
{
    typedef roam::menuapi::RaceAct A;
    roam_vita_lobby_act(act == A::Start ? ROAM_LB_START : act == A::Solo ? ROAM_LB_SOLO : act == A::Car ? ROAM_LB_CAR
                        : act == A::Open ? ROAM_LB_OPEN : act == A::Who ? ROAM_LB_PRIVATE : act == A::Here ? ROAM_LB_HERE : ROAM_LB_LEAVE);
}

bool menuTravel(float x, float y)
{
    return roam_game_travel(x, y) != 0;
}

bool menuPlace(float* x, float* y)
{
    return roam_game_place(x, y) != 0;
}

bool menuRacePanel(RacePanelView* out)
{
    return roam_game_race_panel(out) != 0;
}

const roam::menuapi::Host s_menuHost = { menuState, menuNet, menuRefusedFull, menuRestart, roam_game_shown, menuRace,
                                         roam_vita_join_race, menuRaceLobby, menuRaceAct, roam_game_race_fee, menuTravel,
                                         menuPlace, roam_game_peer_name, menuRacePanel };

// NFSU2_ROAM_* as the cfg has them; null for the rest (roam_game.c's defaults).
const char* option(const char* name)
{
    static char buf[4][96];
    static int n;
    char* out = buf[n++ & 3];
    if (!strcmp(name, "NFSU2_ROAM"))
        return NFSU_DEV_BOOL("free_roam", true) ? "1" : "0";
    if (!strcmp(name, "NFSU2_ROAM_COLLIDE"))
    {
        const int k = roam::menuapi::solid();
        return k == 1 ? "1" : k == 2 ? "none" : "0";
    }
    if (!strcmp(name, "NFSU2_ROAM_MAX_CARS"))
    {
        snprintf(out, sizeof(buf[0]), "%d", NFSU_DEV_INT("free_roam_shown", ROAM_VITA_SHOWN));
        return out;
    }
    if (!strcmp(name, "NFSU2_ROAM_LINKS"))
    {
        snprintf(out, sizeof(buf[0]), "%d", NFSU_DEV_INT("free_roam_links", ROAM_LINKS_DEFAULT));
        return out;
    }
    if (!strcmp(name, "NFSU2_ROAM_NO_SMOKE"))
        return NFSU_DEV_BOOL("online_cars_no_smoke", true) ? "1" : "0";
    if (!strcmp(name, "NFSU2_ROAM_NAME"))
    {
        const char* test = NFSU_DEV_STRING("free_roam_name", "");
        snprintf(out, sizeof(buf[0]), "%s", *test ? test : roam::xyz::name().c_str());
        return out;
    }
    if (!strcmp(name, "NFSU2_ROAM_ROOM"))
    {
        snprintf(out, sizeof(buf[0]), "%s", pf::Config::getString("free_roam_room", ""));
        return out;
    }
#ifdef DEV_TOOLS
    if (!strcmp(name, "NFSU2_MPRACE_GRIP"))
        return NFSU_DEV_STRING("trip_grip_test", "");
    if (!strcmp(name, "NFSU2_ROAM_TEST_DRIVE"))
    {
        snprintf(out, sizeof(buf[0]), "%s", NFSU_DEV_STRING("free_roam_test_drive", ""));
        return *out ? out : nullptr;
    }
    if (!strncmp(name, "NFSU2_ROAM_TEST_", 16) && strlen(name) < 64)
    {
        char key[80] = "free_roam_test_";
        for (size_t i = 15, j = 16; name[j]; ++i, ++j)
            key[i] = char(tolower(name[j]));
        snprintf(out, sizeof(buf[0]), "%s", pf::Config::getString(key, ""));
        return *out ? out : nullptr;
    }
#endif
    if (!strcmp(name, "NFSU2_ROAM_SHOW_FLAGS"))
        return NFSU_DEV_BOOL("free_roam_flags", true) ? "1" : "0";
    if (!strcmp(name, "NFSU2_ROAM_FLAG"))
    {
        snprintf(out, sizeof(buf[0]), "%s", NFSU_DEV_BOOL("free_roam_flags", true) ? NFSU_DEV_STRING("free_roam_flag", "") : "");
        return out;
    }
    if (!strcmp(name, "NFSU2_ROAM_DUELS"))
        return NFSU_DEV_BOOL("free_roam_outruns", true) ? "1" : "0";
    if (!strcmp(name, "NFSU2_ROAM_CARSFX"))
        return NFSU_DEV_BOOL("free_roam_engine_sounds", true) ? "1" : "0";
    if (!strcmp(name, "NFSU2_ROAM_DISCOVERY"))
        return "0";
    if (!strcmp(name, "NFSU2_ROAM_NEAR") || !strcmp(name, "NFSU2_ROAM_MAP_MAX"))
        return "15";
    return nullptr;
}

}

extern "C"
{

int roam_vita_committed(uint32_t a)
{
    return a >= 0x1000 && win32::MemMap::isGuestRange(a, 1);
}

void* roam_vita_app(void)
{
    return s_app;
}

int roam_vita_trip_online(void)
{
    return s_tripOnline;
}

uint32_t roam_vita_call(uint32_t fn, uint32_t ecx, uint32_t edx, int n, const uint32_t* args)
{
    x86::CPU& c = *s_cpu;
    const x86::CPU save = c;
    c.esp = (c.esp - 1024u) & ~15u;
    for (int i = n - 1; i >= 0; --i)
    {
        c.esp -= 4;
        rc::st32(c.esp, args[i]);
    }
    c.ecx = ecx;
    c.edx = edx;
    {
        dev::CarTime t(fn);
        native::callGuest(s_app, c, fn);
    }
    const uint32_t r = c.eax;
    c = save;
    return r;
}

void roam_vita_unpack_prepare(void)
{
    roam::unpack::prepare(s_app, *s_cpu);
}

int roam_vita_read_part(void)
{
    return roam::unpack::endPart(s_app, *s_cpu) ? 1 : 0;
}

uint32_t roam_vita_levels_write(uint32_t most)
{
    return roam::cartex::write(s_app, *s_cpu, most);
}

void roam_vita_levels_flush(void)
{
    roam::cartex::flush(s_app, *s_cpu, roam::cartex::WhyWorld);
}

void roam_vita_levels_at_once(int on)
{
    roam::cartex::g_atOnce = on != 0;
    if (on)
        roam::cartex::flush(s_app, *s_cpu, roam::cartex::WhyWorld);
}

const char* roam_vita_opt(const char* name)
{
    return option(name);
}

void roam_vita_log(const char* fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    size_t n = strlen(line);
    while (n && line[n - 1] == '\n')
        line[--n] = 0;
    pf::logInfo("%s", line);
}

int roam_vita_drift_presses(void)
{
    return win32::controls::takeDriftPresses();
}

long roam_vita_frame_no(void)
{
    return s_frame;
}

uint64_t roam_vita_ns(void)
{
    return pf::ticksUs() * 1000u;
}

// stderr and stdout lines of mprace.c and mpcredit.c into the log.
int roam_vita_fprintf(FILE* f, const char* fmt, ...)
{
    static char line[1024];
    static size_t used;
    va_list ap;
    va_start(ap, fmt);
    if (f != stderr && f != stdout)
    {
        const int r = vfprintf(f, fmt, ap);
        va_end(ap);
        return r;
    }
    const int r = vsnprintf(line + used, sizeof(line) - used, fmt, ap);
    va_end(ap);
    used = r < 0 ? used : std::min(sizeof(line) - 1, used + size_t(r));
    for (char* nl; (nl = static_cast<char*>(memchr(line, '\n', used)));)
    {
        *nl = 0;
        pf::logInfo("%s", line);
        used -= size_t(nl + 1 - line);
        memmove(line, nl + 1, used);
    }
    if (used == sizeof(line) - 1)
    {
        line[used] = 0;
        pf::logInfo("%s", line);
        used = 0;
    }
    return r;
}

int roam_vita_fputc(int ch, FILE* f)
{
    if (f != stderr && f != stdout)
        return fputc(ch, f);
    roam_vita_fprintf(f, "%c", ch);
    return ch;
}

void roam_vita_tap(unsigned dik, long frames)
{
    const win32::controls::Key k = tapKey(dik);
    if (k == win32::controls::KeyCount)
        return;
    s_tapUntil[k] = s_frame + (frames > 0 ? frames : 1);
    tapKeys();
}

uint32_t roam_vita_new(uint32_t size)
{
    return roam_vita_call(0x00575620, 0, 0, 1, &size);
}

// mpcredit.c's file beside a profile: the host path of the save folder's file (C:\save\<win>), 1 when it is there.
int fileio_resolve_save(const char* win, char* out, size_t n)
{
    const std::string path = win32::File::hostPath((std::string("C:\\save\\") + win).c_str());
    struct stat st;
    snprintf(out, n, "%s", path.c_str());
    return stat(path.c_str(), &st) == 0;
}

// ...where it goes: 1 when its folder is there.
int fileio_resolve_save_w(const char* win, char* out, size_t n)
{
    const std::string path = win32::File::hostPath((std::string("C:\\save\\") + win).c_str());
    const size_t slash = path.find_last_of('/');
    struct stat st;
    out[0] = 0;
    if (slash == std::string::npos || stat(path.substr(0, slash).c_str(), &st) != 0)
        return 0;
    snprintf(out, n, "%s", path.c_str());
    return 1;
}

int vlan_rt_send(uint16_t port, uint32_t ip, const void* p, int n)
{
    return s_lan ? s_lan->runtimeSend(port, ip, p, n) : -1;
}

int vlan_race_peers(uint32_t* ip, int max, uint32_t withinMs)
{
    return s_lan ? s_lan->racePeers(ip, max, withinMs) : 0;
}

unsigned roam_vita_touches(void)
{
    return win32::Gamepad::frontTouches();
}

unsigned roam_vita_engage_taps(void)
{
#ifdef DEV_TOOLS
    return ug2::padbind::engageTaps() + s_testEngage;
#else
    return ug2::padbind::engageTaps();
#endif
}

}

namespace roam { namespace game
{

template< int I >
void startHook(win32::WinApplication* app, x86::CPU& cpu)
{
    careerStart(app, cpu, I, s_startGuests[I]);
}

void boot(const std::string& gameFolder, win32::WinApplication* app)
{
    if (s_booted)
        return;
    s_booted = true;
    if (!NFSU_DEV_BOOL("free_roam", true))
        return;
    std::vector<std::string> why;
    if (!ug2::online::gameAvailable(gameFolder, &why))
    {
        for (const std::string& line : why)
            pf::logInfo("roam: online play is not available: %s", line.c_str());
        pf::logInfo("roam: free roam off");
        return;
    }
    roam_guest_base = win32::g_guestBase;
    pf::texmem::setSlotKinds(&roam_game_slot_held);
    if (!roam_game_vita_alloc())
    {
        pf::logError("roam: no memory for free roam: off");
        return;
    }
    s_activated = true;
    s_tripAsked = NFSU_DEV_BOOL("boot_race", false) && NFSU_DEV_STRING("boot_mode", "race") == std::string("freeroam");
    s_tripOnline = s_tripAsked;
    if (app)
    {
        static const win32::MethodPtr hooks[roam::crib::StartCount] = { &startHook<0>, &startHook<1>, &startHook<2> };
        for (int i = 0; i < roam::crib::StartCount; ++i)
            s_startGuests[i] = app->replaceMethod(roam::crib::StartMethods[i], hooks[i]);
    }
    g_texture = &texture;
    g_packageList = &packageList;
    s_lan = new roam::VirtualLan();
    s_lan->setRuntimePort(QuitPort);
    win32::ws2_32::setBackend(s_lan);
    win32::Gamepad::setPadFilter(&roam::lobbypad::filter);
    roam::menuapi::attach(&s_menuHost);
    roam::tripcover::install();
    if (NFSU_DEV_BOOL("free_roam_engine_sounds", true))
        win32::setAudioExtraMix(&roam_vita_audio_mix);
    win32::controls::setDriftChord(NFSU_DEV_BOOL("free_roam_drift", true));
    pf::logInfo("roam: free roam on; the game's LAN is the virtual LAN of its room; the trip %s",
                s_tripOnline ? "online (the boot's free roam)" : "offline until Online is answered");
}

bool activated()
{
    return s_activated;
}

bool on()
{
    return s_activated && s_tripOnline;
}

bool onlineTrip()
{
    return on() && s_tripAsked;
}

bool otherPlayer(uint32_t car)
{
    return on() && roam_game_other_car(car) != 0;
}

VirtualLan* lan()
{
    return s_lan;
}


static bool s_seenWorld;

static bool quietTrips()
{
    return NFSU_DEV_BOOL_CACHED("trip_quiet", true);
}

static tripquiet::View tripView(win32::WinApplication* app, x86::CPU& cpu)
{
    tripquiet::View v = {};
    v.trip = mprace_under_way() != 0;
    if (!v.trip)
        return v;
    v.covered = mprace_covered() != 0;
    v.loading = tripcover::loading(app, cpu);
    v.cover = tripcover::up();
    v.flow = rc::ld32(GameFlow);
    v.seen = s_seenWorld;
    return v;
}

static void quiet(win32::WinApplication* app, x86::CPU& cpu, bool silent)
{
#ifdef DEV_TOOLS
    static bool s_was;
    if (silent != s_was)
        pf::logInfo("roam: trip sound %s f=%ld t=%u ms flow %u phase %d loading %d", silent ? "off" : "on", s_frame,
                    unsigned(pf::ticksMs()), unsigned(rc::ld32(GameFlow)), mprace_phase(), int(tripcover::loading(app, cpu)));
    s_was = silent;
#endif
    win32::AudioDevice::setSilent(silent && quietTrips());
}

static void tripFrame(win32::WinApplication* app, x86::CPU& cpu)
{
    const tripquiet::View v = tripView(app, cpu);
    const bool silent = tripquiet::silent(v);
    s_seenWorld = tripquiet::seenWorld(v);
    ug2::tripquiet::set(v.trip);
    quiet(app, cpu, silent);
#ifdef DEV_TOOLS
    popupTest(v.trip);
    raceTest(mprace_phase() == 3);
#endif
    if ((silent || v.loading) && quietTrips())
        tripcover::hidePopup(app, cpu);
}

// The race's unload takes a second after its last draw.
void tripDraw(win32::WinApplication* app, x86::CPU& cpu)
{
    const uint32_t flow = rc::ld32(GameFlow);
    if (flow != tripquiet::Menus && flow != tripquiet::World && tripquiet::silent(tripView(app, cpu)))
        quiet(app, cpu, true);
    tripcover::beforeDraw(quietTrips());
}

void tripDrawn()
{
    tripcover::afterDraw();
}

bool driftOn()
{
    static const bool on = NFSU_DEV_BOOL("free_roam_drift", true);
    return on;
}

int s_gameThread;

bool driftOwned()
{
    return activated() && drift_owned();
}

bool driftMessageSkipped(uint32_t hud)
{
    return activated() && drift_message_skipped(hud);
}

// The game thread only: the car's physics read the switch meanwhile.
void withoutDrift(win32::WinApplication* app, x86::CPU& cpu, Guest guest)
{
    const uint32_t ForceDrift = 0x00890104;
    if (!activated() || !drift_owned() || pf::Thread::currentId() != s_gameThread)
    {
        guest(app, cpu);
        return;
    }
    const uint32_t was = rc::ld32(ForceDrift);
    rc::st32(ForceDrift, 0);
    guest(app, cpu);
    if (!rc::ld32(ForceDrift))
        rc::st32(ForceDrift, was);
}

bool tripPopup(win32::WinApplication* app, x86::CPU& cpu)
{
    const tripquiet::View v = tripView(app, cpu);
    const bool held = tripquiet::popupHeld(v) && quietTrips();
#ifdef DEV_TOOLS
    pf::logInfo("roam: trip pop-up %s f=%ld flow %u covered %d loading %d cover %d", held ? "held" : "shown", s_frame, v.flow,
                int(v.covered), int(v.loading), int(v.cover));
#endif
    return held;
}

#ifdef DEV_TOOLS
void setConsoleFrame(ConsoleFrame frame)
{
    s_consoleFrame = frame;
}
#endif

void frame(win32::WinApplication* app, x86::CPU& cpu)
{
    s_gameThread = pf::Thread::currentId();
#ifdef DEV_TOOLS
    aiProbe();
#endif
    careerFrame(app, cpu);
    if (!on())
    {
        ug2::racenames::set(false);
        ug2::tripquiet::set(false);
        quiet(app, cpu, false);
        if (activated() && drift_active())
        {
            const Current cur(app, cpu);
            CPU v = view(cpu);
            drift_frame(&v, 0);
        }
        return;
    }
    ++s_frame;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    roam_game_frame(&v);
    drift_frame(&v, driftOn());
    remoteFrame(app, cpu);
    raceFrame(&v);
    ug2::racenames::set(roam_game_race_on() != 0);
    roam::menuapi::frame(int64_t(pf::ticksUs()));
    roam::tripcover::frame(app, cpu);
    tripFrame(app, cpu);
    cribFrame(app, cpu);
    // The front end's load resets the race parameters (0x57FF10 -> 0x5ED5F0: traffic 3) and free roam's world is
    // built from them (0x5404A0 leaves the traffic): the minimum goes in while the career's front end is up.
    const bool frontEnd = rc::ld32(GameFlow) == 3 && (rc::ld32(GameMode) & 1);
    if ((roam_vita_policy() & roam::relay::TrafficMinimum) && (roam_game_roaming_now() || frontEnd))
    {
        const uint32_t level = rc::ld32(TrafficLevel);
        if (level > TrafficMinimum)
        {
            rc::st32(TrafficLevel, TrafficMinimum);
            pf::logInfo("roam: free-roam traffic level %u -> %u (the server's policy)", level, TrafficMinimum);
        }
    }
#ifdef DEV_TOOLS
    devStats();
    testAids(&v);
    if (s_consoleFrame)
        s_consoleFrame(&v, consoleCommand);
#endif
}

void hud(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!on())
        return;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    roam_game_hud(&v);
}

bool refusePhysicsMode(x86::CPU& cpu, bool wakeUp)
{
    return on() && roam_game_inert(cpu.ecx, rc::ld32(cpu.esp + 4), wakeUp ? WakeReturn : 0);
}

int contact(win32::WinApplication* app, x86::CPU& cpu, Guest guest)
{
    if (!on())
        return 0;
    if (roam_game_ghost_pair(cpu.ecx))
        return 1;
    const Current cur(app, cpu, guest);
    CPU v = view(cpu);
    roam_game_contact(&v, &origCall);
    return 2;
}

void cameraCars(win32::WinApplication* app, x86::CPU& cpu, Guest guest)
{
    if (!on())
    {
        guest(app, cpu);
        return;
    }
    const Current cur(app, cpu, guest);
    CPU v = view(cpu);
    roam_game_camera_cars(&v, &origCall);
}

void goals(win32::WinApplication* app, x86::CPU& cpu, Guest guest)
{
    if (!on())
    {
        guest(app, cpu);
        return;
    }
    const Current cur(app, cpu, guest);
    CPU v = view(cpu);
    roam_game_goals(&v, &origCall);
}

void packageList(uint32_t list)
{
    if (on())
        roam_map_events_drawn(list);
}

uint32_t texture(uint32_t hash)
{
    return on() ? roam_game_texture(hash) : 0;
}

uint32_t pool(uint32_t name, uint32_t count)
{
    return activated() ? roam_game_pool(name, count) : count;
}

static std::thread::id s_loaderThread;

bool loaderRelease(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!activated())
        return true;
    s_loaderThread = std::this_thread::get_id();
    const Current cur(app, cpu);
    CPU v = view(cpu);
    return roam_game_loader_release(&v) != 0;
}

bool poolGrow(uint32_t size)
{
    if (!activated())
        return true;
    const uint32_t base = rc::ld32(0x008a3288 + 0x68);
    win32::heap::reserveAgain(size > base ? size - base + 64 * 1024 : 0);
    return roam_game_pool_grow(size);
}

bool extraHeld(uint32_t block)
{
    return roam_extra_size && block - roam_extra_at < roam_extra_size && std::this_thread::get_id() == s_loaderThread;
}

void extraFreed(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 regs[8] = { cpu.eax, cpu.ecx, cpu.edx, cpu.ebx, cpu.esp, cpu.ebp, cpu.esi, cpu.edi };
    {
        const Current cur(app, cpu);
        CPU v = view(cpu);
        roam_game_extra_freed(&v);
    }
    cpu.eax = regs[0]; cpu.ecx = regs[1]; cpu.edx = regs[2]; cpu.ebx = regs[3];
    cpu.esp = regs[4]; cpu.ebp = regs[5]; cpu.esi = regs[6]; cpu.edi = regs[7];
}

bool card(win32::WinApplication* app, x86::CPU& cpu)
{
    const bool remote = remoteUp();
    if (!on() && !remote)
        return false;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    if (remote && roam_remote_card(&v))
        return true;
    return on() && roam_game_card(&v) != 0;
}

bool remoteUp()
{
    return roam_remote_up() != 0;
}

int remoteOpen(win32::WinApplication* app, x86::CPU& cpu, uint32_t raceHash)
{
    roam_guest_base = win32::g_guestBase;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    return roam_remote_open(&v, raceHash);
}

void remoteFrame(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!remoteUp())
        return;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    roam_remote_frame(&v);
}

int remoteAnswer()
{
    return roam_remote_answer();
}

void raceName(const char* lan, char* out, unsigned size)
{
    roam_game_race_name(out, size, lan);
}

void pauseMessage(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!on())
        return;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    mprace_pause_msg_seen(&v);
}

static void trip(bool online)
{
    s_tripOnline = online;
    s_tripAsked = true;
    const bool up = roam_game_trip(online) != 0;
    pf::logInfo("roam: this trip %s", online ? (up ? "online" : "online, no network yet") : "offline: the game's own");
}

bool cribDialog(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!activated() || !roam::crib::question(rc::ld32(cpu.esp + 20), rc::ld32(cpu.esp + 24), rc::ld32(cpu.esp + 36)))
        return false;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    s_waiting = false;
    s_waitStart = false;
    s_cribFrom = rc::ld32(cpu.esp + 4);
    const roam::crib::Why why = roam::crib::refusalWhy(roam_vita_refusal());
    if (!roam_game_crib_ask(&v, s_cribFrom, why))
        return false;
    pf::logInfo("roam: the crib asks %s", why ? "the server's refusal: Offline or Cancel" : "Online or Offline Free Roam?");
    return true;
}

static void startGo(win32::WinApplication* app, x86::CPU& cpu);
static const char* const AttemptWhat[] = { "", "no connection", "a newer version needed", "another online set needed",
                                           "the username is taken", "the username is not allowed" };

void cribFrame(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!s_waiting || !on())
        return;
    const roam::crib::Attempt a = roam::crib::attempt(roam_vita_net_state(), roam_vita_refusal(),
                                                      pf::ticksUs() - s_waitFrom >= ConnectWaitUs);
    if (!a.done)
        return;
    s_waiting = false;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    if (s_waitStart)
    {
        s_waitStart = false;
        if (!s_start.held || !career_fe_active(roam::crib::StartScreens[s_start.which]))
        {
            s_start.held = false;
            pf::logInfo("roam: the Online attempt %s, but the start's screen is gone", a.online ? "joined" : "failed");
            return;
        }
        if (a.online)
        {
            startGo(app, cpu);
            return;
        }
        pf::logInfo("roam: the Online attempt failed: %s", AttemptWhat[a.why]);
        roam_game_crib_ask(&v, s_start.from, a.why);
        return;
    }
    if (!career_fe_active("UI_CareerCrib.fng"))
    {
        pf::logInfo("roam: the Online attempt %s, but the crib is gone", a.online ? "joined" : "failed");
        return;
    }
    if (a.online)
    {
        roam_game_crib_go(&v);
        return;
    }
    pf::logInfo("roam: the Online attempt failed: %s", AttemptWhat[a.why]);
    roam_game_crib_ask(&v, s_cribFrom, a.why);
}

bool cribMessage(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!activated())
        return false;
    const roam::crib::Answer answer = roam::crib::answer(rc::ld32(cpu.esp + 4));
    if (answer.ours)
    {
        rc::st32(cpu.esp + 4, answer.message);
        pf::logInfo("roam: the crib's answer: %s", answer.offline ? "Offline" : "Online");
        trip(!answer.offline);
        if (!answer.offline && !roam::crib::attempt(roam_vita_net_state(), roam_vita_refusal(), false).online)
        {
            s_waiting = true;
            s_waitStart = false;
            s_waitFrom = pf::ticksUs();
            pf::logInfo("roam: the crib waits for the join");
            return true;
        }
    }
    if (!on())
        return false;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    return mpcredit_crib_msg(&v) != 0;
}

// Ends the trip: offline, the next start asks.
static void tripEnd(const char* where)
{
    if (s_tripOnline)
        roam_game_trip(0);
    s_tripOnline = false;
    s_tripAsked = false;
    s_waiting = false;
    s_start = HeldStart();
    pf::logInfo("roam: %s: the trip ends, offline until Online is answered", where);
}

// GCareer's flag (0x500B80): set and on.
static bool careerFlag(uint32_t hash)
{
    const uint32_t n = rc::ld32(GameCareer + 0x7afc);
    for (uint32_t i = 0; i < n && i < 1024; ++i)
        if (rc::ld32(GameCareer + 0x7b00 + 8 * i) == hash)
            return rc::ld8(GameCareer + 0x7b00 + 8 * i + 6) == 1;
    return false;
}

static bool startAsk(win32::WinApplication* app, x86::CPU& cpu)
{
    const Current cur(app, cpu);
    CPU v = view(cpu);
    return roam_game_crib_ask(&v, s_start.from, roam::crib::refusalWhy(roam_vita_refusal())) != 0;
}

// The held start, as the game called it.
static void startGo(win32::WinApplication* app, x86::CPU& cpu)
{
    const HeldStart h = s_start;
    s_start = HeldStart();
    const uint32_t words = roam::crib::startWords(h.which);
    x86::CPU c = cpu;
    c.esp = (c.esp - 1024u) & ~15u;
    for (uint32_t i = words; i-- > 0;)
    {
        c.esp -= 4;
        rc::st32(c.esp, h.args[i]);
    }
    c.esp -= 4;
    rc::st32(c.esp, 0);
    c.ecx = h.self;
    c.ip = roam::crib::StartMethods[h.which];
    pf::logInfo("roam: on to free roam from %s, this trip %s", roam::crib::StartScreens[h.which],
                s_tripOnline ? "online" : "offline");
    h.guest(app, c);
}

static void startAnswered(win32::WinApplication* app, x86::CPU& cpu, roam::crib::StartAct act)
{
    using namespace roam::crib;
    switch (act)
    {
    case GoOffline:
        pf::logInfo("roam: the start's answer: Offline");
        trip(false);
        startGo(app, cpu);
        break;
    case GoOnline:
        pf::logInfo("roam: the start's answer: Online");
        trip(true);
        if (attempt(roam_vita_net_state(), roam_vita_refusal(), false).online)
        {
            startGo(app, cpu);
            break;
        }
        s_waiting = true;
        s_waitStart = true;
        s_waitFrom = pf::ticksUs();
        pf::logInfo("roam: the start waits for the join");
        break;
    case Stay:
        tripEnd("Cancel at the start's question");
        break;
    case AskAgain:
        s_start.reask = true;
        pf::logInfo("roam: Cancel at %s's question: no way back, asked again", roam::crib::StartScreens[s_start.which]);
        break;
    default:
        break;
    }
}

void careerStart(win32::WinApplication* app, x86::CPU& cpu, int which, Guest guest)
{
    using namespace roam::crib;
    if (!activated())
    {
        guest(app, cpu);
        return;
    }
    const Start s = Start(which);
    const uint32_t message = rc::ld32(cpu.esp + startMessageAt(s));
    const uint32_t pop = 4 + 4 * startWords(s);
    if (s_start.held && s != ResumeItem)
    {
        const StartAct act = startAnswer(s_start.which, message);
        if (act != NotOurs)
        {
            startAnswered(app, cpu, act);
            cpu.esp += pop;
            return;
        }
    }
    if (!startsWorld(s, message, rc::ld8(CareerLoaded) != 0))
    {
        guest(app, cpu);
        return;
    }
    if (s_start.held)
    {
        pf::logInfo("roam: %s starts free roam again while the question's start is held: dropped", StartScreens[s]);
        cpu.esp += pop;
        return;
    }
    StartView v;
    v.activated = true;
    v.asked = s_tripAsked;
    v.raceTrip = on() && mprace_under_way();
    v.cribUnlocked = careerFlag(CribUnlocked);
    if (!startAsks(s, message, true, v))
    {
        pf::logInfo("roam: %s starts free roam: %s", StartScreens[s],
                    v.asked ? (s_tripOnline ? "the trip online as answered" : "the trip offline as answered")
                    : v.raceTrip ? "a lobby race's way back" : "by way of the crib, which asks");
        guest(app, cpu);
        return;
    }
    s_start = HeldStart();
    s_start.held = true;
    s_start.which = s;
    s_start.self = cpu.ecx;
    for (uint32_t i = 0; i < startWords(s); ++i)
        s_start.args[i] = rc::ld32(cpu.esp + 4 + 4 * i);
    s_start.from = s == ResumeItem ? s_start.args[0] : rc::ld32(cpu.ecx + 4);
    s_start.guest = guest;
    if (!startAsk(app, cpu))
    {
        s_start = HeldStart();
        pf::logInfo("roam: %s starts free roam: no dialog, the game's own (offline)", StartScreens[s]);
        guest(app, cpu);
        return;
    }
    pf::logInfo("roam: %s asks Online or Offline Free Roam?", StartScreens[s]);
    cpu.esp += pop;
}

// Each frame: session, re-ask, trip's end at the main menu.
void careerFrame(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!activated())
        return;
    if (!s_ready && !on())
    {
        s_ready = true;
        const Current cur(app, cpu);
        CPU v = view(cpu);
        roam_game_ready(&v);
    }
    if (s_start.reask && !rc::ld32(DialogUp))
    {
        s_start.reask = false;
        if (!career_fe_active(roam::crib::StartScreens[s_start.which]))
            s_start = HeldStart();
        else if (!startAsk(app, cpu))
        {
            pf::logInfo("roam: no dialog for the question again: offline");
            trip(false);
            startGo(app, cpu);
        }
    }
    if ((s_tripAsked || s_tripOnline) && !s_waiting && !s_start.held && rc::ld32(GameFlow) == 3 &&
        !(on() && mprace_under_way()) && career_fe_active("UI_Main.fng"))
        tripEnd("the main menu");
}

void loaderUse(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!roam_purge_pending)
        return;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    roam_game_purge_finish(&v);
}

bool purge(win32::WinApplication* app, x86::CPU& cpu, bool fromLoadCheck)
{
    if (!activated() || !rc::ld8(cpu.esp + 4))
        return false;
    const Current cur(app, cpu);
    CPU v = view(cpu);
    return roam_game_purge(&v, fromLoadCheck ? LoadCheckReturn : 0) != 0;
}

bool paintLater(uint32_t textures)
{
    if (roam_game_paint_later(textures))
        return true;
    paint::finish(true);
    unpack::publish(true);
    return false;
}

bool paintSkin(uint32_t job)
{
    if (!paint::taking())
        return false;
    if (paint::takeSkin(job) && !paint::checking())
        return true;
    paint::leave();
    return false;
}

bool paintTimed() { return paint::g_timed; }
void paintTook(uint32_t us) { paint::timed(us); }

bool paintRim(uint32_t target, uint32_t source, uint32_t mask, uint32_t colour)
{
    if (!paint::taking())
        return false;
    if (paint::takeRim(target, source, mask, colour) && !paint::checking())
        return true;
    paint::leave();
    return false;
}

void readService(win32::WinApplication* app, x86::CPU& cpu, Guest guest)
{
    if (roam_game_read_wait())
    {
        cpu.eax = rc::ld32(ReadsQueued);
        cpu.esp += 4;
        return;
    }
    const bool car = roam_game_read_car() != 0;
    if ((car && unpack::ahead(app, cpu)) || (!car && unpack::busy()))
    {
#ifdef DEV_TOOLS
        roam_game_read_probe(2, 0);
#endif
        cpu.eax = rc::ld32(ReadsQueued);
        cpu.esp += 4;
        return;
    }
#ifdef DEV_TOOLS
    roam_game_read_probe(0, 0);
#endif
    const uint64_t start = pf::ticksUs();
    const bool timed = car && roam_car_step < 0;
    if (timed)
        roam_cartime_begin(ROAM_CARTIME_GAME_READ);
    unpack::begin(car);
    {
        const cartex::Read read(car);
        guest(app, cpu);
    }
    unpack::end();
    if (timed)
    {
        if (pf::ticksUs() - start >= 150)
            roam_cartime_end();
        else
            roam_cartime_drop();
    }
    roam_game_read_took(int64_t(pf::ticksUs() - start));
#ifdef DEV_TOOLS
    roam_game_read_probe(1, int64_t(pf::ticksUs() - start));
#endif
}

}}

#else

// A release build: free roam is off as a constant (game.h), and none of its code is compiled in.
namespace roam { namespace game
{

void boot(const std::string&, win32::WinApplication*) {}
VirtualLan* lan() { return nullptr; }
void frame(win32::WinApplication*, x86::CPU&) {}
void hud(win32::WinApplication*, x86::CPU&) {}
bool refusePhysicsMode(x86::CPU&, bool) { return false; }
int contact(win32::WinApplication*, x86::CPU&, Guest) { return 0; }
void cameraCars(win32::WinApplication* app, x86::CPU& cpu, Guest guest) { guest(app, cpu); }
void goals(win32::WinApplication* app, x86::CPU& cpu, Guest guest) { guest(app, cpu); }
uint32_t texture(uint32_t) { return 0; }
uint32_t pool(uint32_t, uint32_t count) { return count; }
bool loaderRelease(win32::WinApplication*, x86::CPU&) { return true; }
bool poolGrow(uint32_t) { return true; }
bool extraHeld(uint32_t) { return false; }
void extraFreed(win32::WinApplication*, x86::CPU&) {}
void loaderUse(win32::WinApplication*, x86::CPU&) {}
bool purge(win32::WinApplication*, x86::CPU&, bool) { return false; }
bool paintLater(uint32_t) { return false; }
bool paintSkin(uint32_t) { return false; }
bool paintRim(uint32_t, uint32_t, uint32_t, uint32_t) { return false; }
bool paintTimed() { return false; }
void paintTook(uint32_t) {}
void readService(win32::WinApplication* app, x86::CPU& cpu, Guest guest) { guest(app, cpu); }
bool card(win32::WinApplication*, x86::CPU&) { return false; }
void pauseMessage(win32::WinApplication*, x86::CPU&) {}
bool cribMessage(win32::WinApplication*, x86::CPU&) { return false; }
bool cribDialog(win32::WinApplication*, x86::CPU&) { return false; }
void cribFrame(win32::WinApplication*, x86::CPU&) {}

}}

#endif
