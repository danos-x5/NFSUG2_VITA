// Car render 0x620AE0 (thiscall, ret 0x30): others' online cars and crowded races start at model B;
// DEV_TOOLS dev_car_model raises every car's least model.

#include "../../roam/game.h"
#include <native/common.h>
#include <platform/switches.h>

namespace ug2
{

void sub_620ae0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

// The least models: arguments 11 and 12, 0 the full one.
const x86::reg32 LeastModels[] = { 0x2c, 0x30 };

const x86::reg32 PlayersByNumber = 0x8900ac;     // Player*; +4 its car
const x86::reg32 RaceType = 0x89e7b0;            // race parameters, set once per race: 0 free roam or the menus
const x86::reg32 RaceUrl = 0x89e7e1;             // byte: SetupURL 0x53FA40, the LAN setup 0x5322E0
const x86::reg32 RaceDrivers = 0x89e814;         // the grid: humans, AI and LAN players (AddDriver 0x601600)
const x86::sreg32 CrowdedDrivers = 5;

bool crowdedRace()
{
    return rc::ld32(RaceType) != 0 && !rc::ld8(RaceUrl) && x86::sreg32(rc::ld32(RaceDrivers)) >= CrowdedDrivers;
}

bool playersCar(x86::reg32 car)
{
    const x86::reg32 player = rc::ld32(PlayersByNumber);
    return !car || !player || car == rc::ld32(player + 4);
}

void startFrom(x86::CPU& cpu, x86::reg32 model)
{
    for (x86::reg32 at : LeastModels)
        if (rc::ld32(cpu.esp + at) < model)
            rc::st32(cpu.esp + at, model);
}

}

void sub_620ae0(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 car = rc::ld32(cpu.ecx);
    if ((roam::game::on() && NFSU_DEV_BOOL_CACHED("online_cars_medium", true) && roam::game::otherPlayer(car))
        || (NFSU_DEV_BOOL_CACHED("crowded_race_model_b", true) && crowdedRace() && !playersCar(car)))
        startFrom(cpu, 1);
#ifdef DEV_TOOLS
    const int model = NFSU_DEV_INT_CACHED("dev_car_model", -1);
    if (model >= 0)
        startFrom(cpu, x86::reg32(model));
#endif
    sub_620ae0_guest(app, cpu);
}

}}
