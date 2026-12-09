// Free roam's drift mode (src/roam/drift.c): while its drift switch is ours, the drift event's own routines skip and
// the music's calls do not see the switch.

#include "../../roam/game.h"
#include <native/common.h>

namespace ug2
{

void sub_56ddd0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4c85d0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4ac120_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_482180_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_471970_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

// DriftManager's tick (no arguments): its leaderboard of the race's racers.
void sub_56ddd0(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    if (roam::game::driftOwned())
    {
        cpu.esp += 4;
        return;
    }
#endif
    sub_56ddd0_guest(app, cpu);
}

// The style points' drift branch (thiscall, one argument).
void sub_4c85d0(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    if (roam::game::driftOwned())
    {
        cpu.esp += 8;
        return;
    }
#endif
    sub_4c85d0_guest(app, cpu);
}

// FEngHud::ShowNiftyDriftyMessage (thiscall on the HUD, one argument).
void sub_4ac120(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    if (roam::game::driftMessageSkipped(cpu.ecx))
    {
        cpu.esp += 8;
        return;
    }
#endif
    sub_4ac120_guest(app, cpu);
}

// The music manager's tick.
void sub_482180(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    roam::game::withoutDrift(app, cpu, sub_482180_guest);
#else
    sub_482180_guest(app, cpu);
#endif
}

// The in-game mix.
void sub_471970(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    roam::game::withoutDrift(app, cpu, sub_471970_guest);
#else
    sub_471970_guest(app, cpu);
#endif
}

}

}
