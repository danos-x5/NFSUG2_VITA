// Frame rate by scene: see scene_rate.h.

#include "scene_rate.h"

#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/log.h>
#include <recomp.h>
#include <winapi/d3d9_native.h>

namespace ug2 { namespace scenerate {

namespace
{

const x86::reg32 QueryPerformanceCounterSlot = 0x0078311C;
const x86::reg32 FrameMin = 0x00865558;         // read only by the frame timing 0x57EAD0
const x86::reg32 FrameMaxSixtieths = 0x007FB714;

int s_menuRate = MenuDefault;
int s_gameRate = GameDefault;
int s_lastRate = -1;
Limiter s_game = {};
win32::MethodPtr s_queryPerformanceCounter = nullptr;

int currentRate()
{
    return rateFor(rc::ld32(GameFlow), s_menuRate, s_gameRate);
}

// Frame open, game thread.
uint32_t frameVblanks()
{
    const uint32_t flow = rc::ld32(GameFlow);
    const int rate = rateFor(flow, s_menuRate, s_gameRate);
    if (rate != s_lastRate)
    {
        pf::logInfo("frame rate: game flow %u (%s): %s, %u vblank%s a frame", unsigned(flow),
                    flow == Gameplay ? "game" : "menus", rate ? (rate >= 60 ? "60 fps" : "30 fps") : "unlocked",
                    unsigned(vblanksFor(rate)), vblanksFor(rate) == 1 ? "" : "s");
        s_lastRate = rate;
    }
    return vblanksFor(rate);
}

// The game's frame limiter wait is off only while the scene's rate is 0.
void clockHook(win32::WinApplication* app, x86::CPU& cpu)
{
    s_queryPerformanceCounter(app, cpu);
    const Limiter now = limit({ rc::ldf32(FrameMin), rc::ldf32(FrameMaxSixtieths) }, currentRate() == 0, &s_game);
    rc::stf32(FrameMin, now.min);
    rc::stf32(FrameMaxSixtieths, now.max);
}

}

void configure(win32::WinApplication& app, bool hookClock)
{
    s_gameRate = pf::Config::getInt("frame_rate", 30);
    s_menuRate = pf::Config::getInt("menu_frame_rate", 60);
    win32::d3d9::bridge::setVblanksHook(frameVblanks);
    pf::logInfo("frame rate: menus %d, game %d (0 is unlocked)", s_menuRate, s_gameRate);
    if (!hookClock || (s_menuRate != 0 && s_gameRate != 0))
        return;
    s_game = { rc::ldf32(FrameMin), rc::ldf32(FrameMaxSixtieths) };
    s_queryPerformanceCounter = app.replaceMethod(rc::ld32(QueryPerformanceCounterSlot), clockHook);
    pf::logInfo("frame rate: the game's frame limiter wait is off while the rate is 0");
}

}}
