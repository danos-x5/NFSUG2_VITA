// Bayview Forever 0.2.9 Racer AI fixes: the calls MOD_SWITCHES redirects to AI_FindCarToBlock (0x414130) and
// AIBrain_FindEntry (0x60C120); src/ug2/bvf_game.cpp sets the switches.

#include "../bvf.h"
#include "../bvf_game.h"
#include <lib/timer.h>
#include <native/common.h>
#include <platform/log.h>
#include <cstring>

namespace ug2
{

void sub_414130(win32::WinApplication* app, x86::CPU& cpu);
void sub_60c120(win32::WinApplication* app, x86::CPU& cpu);

namespace bvf { namespace raceai {

namespace
{

typedef x86::reg32 reg32;

const reg32 GameClock = 0x86518c;           // int, 4000 ticks per second
const int TicksPerSecond = 4000;
const int MaxAi = 16;

struct Ai
{
    reg32 ai;
    int firstSeen, lastSeen;                // the player as its block target in this stretch; 0 none
    bool heldLogged, blockLogged, refusedLogged, startLogged;
    float loggedBoost;
};

struct Race
{
    Ai ai[MaxAi];
    int count = 0, number = 0, start = 0, lastClock = 0, nextSummary = 0;
    reg32 lastReal = 0;
    Counts counts;
};

Race s_race;
int s_lines = 0;
const int MaxLines = 4000;

// The mod's event lines, at most MaxLines a run.
template <typename... A> void event(const char* format, A... args)
{
    if (s_lines >= MaxLines)
        return;
    if (++s_lines == MaxLines)
        pf::logInfo("bvf: race AI: event log limit reached");
    else
        pf::logInfo(format, args...);
}

float seconds(int ticks)
{
    return float(ticks) / float(TicksPerSecond);
}

// WorldObj_IsHumanRacer 0x614880: [[obj+0x1C]+0x14]+4 == 1.
bool human(reg32 obj)
{
    const reg32 driver = obj ? rc::ld32(obj + 0x1c) : 0;
    const reg32 info = driver ? rc::ld32(driver + 0x14) : 0;
    return info && int32_t(rc::ld32(info + 4)) == 1;
}

void logSummary(const char* when)
{
    const Counts& c = s_race.counts;
    pf::logInfo("bvf: race AI, race %d (%s): %d searches, %d found a car: %d blocks on you, %d held back, %d refused "
                "(BlockPlayer), %d refused at the start, %d on AIs; passing you %d frames, %d held wide; catch-up boost "
                "at most x%.3f", s_race.number, when, c.searches, c.found, c.playerBlocks, c.held, c.refused,
                c.startRefused, c.aiBlocks, c.passFrames, c.passHeld, c.maxBoost);
}

// Logs the AI's applied catch-up boost (car+0x468) as it rises.
Ai& sample(Ai& a, int now)
{
    const reg32 vehicle = rc::ld32(a.ai);
    const reg32 controller = vehicle ? rc::ld32(vehicle + 0x2c) : 0;
    const reg32 car = controller ? rc::ld32(controller + 4) : 0;
    const float boost = car ? rc::ldf32(car + 0x468) : 0.0f;
    if (boost > s_race.counts.maxBoost)
        s_race.counts.maxBoost = boost;
    if (boost > 1.001f && boost >= a.loggedBoost + 0.02f)
    {
        event("bvf: race AI: catch-up: AI %08x speed boost x%.3f at %.1f s", unsigned(a.ai), boost, seconds(now));
        a.loggedBoost = boost;
    }
    return a;
}

// New race: the clock went back, or 60 s idle.
Ai& track(reg32 aiPointer, int now)
{
    const reg32 real = win32::timeGetTickCount();
    if (s_race.number == 0 || now + TicksPerSecond < s_race.lastClock || real - s_race.lastReal > 60000)
    {
        if (s_race.number)
            logSummary("end");
        s_race.number++;
        s_race.count = 0;
        s_race.start = now;
        s_race.nextSummary = now + 30 * TicksPerSecond;
        s_race.counts = Counts();
    }
    else if (now >= s_race.nextSummary)
    {
        logSummary("so far");
        s_race.nextSummary = now + 30 * TicksPerSecond;
    }
    s_race.lastClock = now;
    s_race.lastReal = real;
    for (int i = 0; i < s_race.count; ++i)
        if (s_race.ai[i].ai == aiPointer)
            return sample(s_race.ai[i], now);
    Ai& a = s_race.ai[s_race.count < MaxAi ? s_race.count++ : MaxAi - 1];
    a = Ai{ aiPointer, 0, 0, false, false, false, false, 1.0f };
    return sample(a, now);
}

int ticks(float seconds)
{
    return int(seconds * float(TicksPerSecond));
}

reg32 entryOwn(reg32 brain)
{
    const int8_t index = int8_t(rc::ld8(brain + 0x308));
    return index < 0 || index >= 16 ? 0 : brain + 8 + reg32(index) * 0x30;
}

float halfLength(reg32 entry)
{
    const float h = rc::ldf32(entry + 0xc);
    return h > 0.5f && h < 10.0f ? h : 2.25f;
}

}

const Counts& counts()
{
    return s_race.counts;
}

int raceNumber()
{
    return s_race.number;
}

}}

namespace native
{

typedef x86::reg32 reg32;

// The calls starting a block (cdecl(ai, out target)).
void bvfBlockStart(win32::WinApplication* app, x86::CPU& cpu)
{
    using namespace bvf::raceai;
    const reg32 ai = argument(cpu, 0), out = argument(cpu, 1);
    sub_414130(app, cpu);
    if (cpu.terminate)
        return;
    const bvf::Settings& s = bvf::settings();
    const int now = int32_t(rc::ld32(GameClock));
    Ai& a = track(ai, now);
    const reg32 target = out ? rc::ld32(out) : 0;
    Counts& c = s_race.counts;
    ++c.searches;
    if (int32_t(cpu.eax) == -1 || !target)
        return;
    ++c.found;
    // Bayview Forever 0.2.9 [RaceAI] BlockStartDelay: no block on anyone this early in the race
    if (now - s_race.start < ticks(s.blockStartDelay))
    {
        ++c.startRefused;
        if (!a.startLogged)
            event("bvf: race AI: start: AI %08x wanted to block %s at %.1f s, not allowed yet", unsigned(ai),
                  human(target) ? "the player" : "an AI", seconds(now - s_race.start));
        a.startLogged = true;
        rc::st32(out, 0);
        cpu.eax = reg32(-1);
        return;
    }
    if (!human(target))
    {
        ++c.aiBlocks;
        return;
    }
    if (a.firstSeen == 0 || now - a.lastSeen > TicksPerSecond)
    {
        a.firstSeen = now;
        a.heldLogged = a.blockLogged = a.refusedLogged = false;
    }
    a.lastSeen = now;
    // Bayview Forever 0.2.9 [RaceAI] BlockPlayer: never the player
    if (!s.blockPlayer)
    {
        if (!a.refusedLogged)
        {
            ++c.refused;
            event("bvf: race AI: no block: AI %08x wanted to block the player at %.1f s", unsigned(ai), seconds(now));
        }
        a.refusedLogged = true;
        rc::st32(out, 0);
        cpu.eax = reg32(-1);
        return;
    }
    // Bayview Forever 0.2.9 [RaceAI] BlockDelay: the player only after this long as its target
    if (now - a.firstSeen < ticks(s.blockDelay))
    {
        if (!a.heldLogged)
        {
            ++c.held;
            event("bvf: race AI: hold: AI %08x wants to block the player at %.1f s", unsigned(ai), seconds(now));
        }
        a.heldLogged = true;
        rc::st32(out, 0);
        cpu.eax = reg32(-1);
        return;
    }
    if (!a.blockLogged)
    {
        ++c.playerBlocks;
        event("bvf: race AI: block: AI %08x blocks the player at %.1f s (its target for %.2f s)", unsigned(ai),
              seconds(now), seconds(now - a.firstSeen));
    }
    a.blockLogged = true;
}

// Block's "still valid?" search (0x41CC55).
void bvfBlockStillValid(win32::WinApplication* app, x86::CPU& cpu)
{
    using namespace bvf::raceai;
    const reg32 ai = argument(cpu, 0), out = argument(cpu, 1);
    sub_414130(app, cpu);
    if (cpu.terminate || int32_t(cpu.eax) == -1 || !out || !rc::ld32(out))
        return;
    const int now = int32_t(rc::ld32(GameClock));
    // Bayview Forever 0.2.9 [RaceAI] BlockDelay: a running block on the player renews its stretch
    Ai& a = track(ai, now);
    if (human(rc::ld32(out)) && a.firstSeen != 0)
        a.lastSeen = now;
}

// Pass target entry (0x42B95C, thiscall(brain, object), ret 4).
void bvfPassFindEntry(win32::WinApplication* app, x86::CPU& cpu)
{
    using namespace bvf::raceai;
    const reg32 brain = cpu.ecx, object = argument(cpu, 0);
    sub_60c120(app, cpu);
    if (cpu.terminate)
        return;
    const reg32 entry = cpu.eax, own = entryOwn(brain);
    float compare = 0.0f;
    // Bayview Forever 0.2.9 [RaceAI] PassClearGap: back to the racing line once its tail is this far past your nose
    if (entry && own && human(object))
    {
        compare = -(halfLength(entry) + halfLength(own) + bvf::settings().passClearGap);
        const float gap = rc::ldf32(entry + 0x10) - rc::ldf32(own + 0x10);
        ++s_race.counts.passFrames;
        s_race.counts.passHeld += gap <= 0.0f && gap > compare;
    }
    rc::stf32(bvf::game::PassCompare, compare);
}

}

}
