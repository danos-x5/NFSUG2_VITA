// An online trip's city: AI racers and traffic as offline (user, 24 Dec); online_ai_racers off leaves one parked challenger,
// whose record friends' cars copy, and online_traffic off no traffic.

#include "../../roam/game.h"
#include <native/common.h>
#include <platform/switches.h>

namespace ug2
{

void sub_53f000_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_500cb0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

const x86::reg32 GameMode = 0x00850078;          // 1 the career
const x86::reg32 OpponentCount = 0x0089e7c4;     // race parameters: the AI racers, as the records' index too (0x56DBE3)
const x86::reg32 Track = 0x0089e7a0;             // race parameters
const x86::reg32 TrafficLevel = 0x0089e7a8;
const x86::reg32 City = 4000;
const x86::reg32 Kept = 1;                       // roam_game.c's begin_create needs a record and its ride

bool refused()
{
    return roam::game::onlineTrip() && rc::ld32(GameMode) == 1;
}

bool racersRefused()
{
    return refused() && !NFSU_DEV_BOOL_CACHED("online_ai_racers", true);
}

}

// Free roam's challengers (cdecl count): their rides and racer records.
void sub_53f000(win32::WinApplication* app, x86::CPU& cpu)
{
    if (racersRefused() && argument(cpu, 0) > Kept)
    {
        rc::st32(OpponentCount, Kept);
        rc::st32(cpu.esp + 4, Kept);
    }
    sub_53f000_guest(app, cpu);
    if (refused() && rc::ld32(Track) == City && !NFSU_DEV_BOOL_CACHED("online_traffic", true))
        rc::st32(TrafficLevel, 0);
}

// Whether an encounter is due (thiscall): the manager's only way to racers.
void sub_500cb0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (racersRefused())
    {
        cpu.eax = 0;
        cpu.edx = 0;
        cpu.esp += 4;
        return;
    }
    sub_500cb0_guest(app, cpu);
}

}

}
