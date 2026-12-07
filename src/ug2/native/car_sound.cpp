// NFSU2 Car Sound Tuner 1.2.0.1337's mapping hook and the ginsu load's pool log, called where MOD_SWITCHES redirects
// a call (tools/recompiler/games/ug2.py).

#include "../car_sound.h"
#include "../unlimiter.h"
#include <native/common.h>
#include <platform/log.h>

namespace ug2
{

void sub_459240(win32::WinApplication* app, x86::CPU& cpu);
void sub_43e910(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

// The car type to sound mapping 0x459240 (cdecl: car type).
void carSoundMapping(win32::WinApplication* app, x86::CPU& cpu)
{
    const int type = int32_t(argument(cpu, 0));
    sub_459240(app, cpu);
    // NFSU2 Car Sound Tuner 1.2.0.1337 CarTypeMapping: the car's file over the game's value (the mod's 0x459240 jump)
    cpu.eax = x86::reg32(carsound::mapping(type, unlimiter::carTypeName(type), int32_t(cpu.eax)));
}

// 0x43E910's largest free block, logged for the ginsu load's file.
void carSoundPoolFree(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 bytes = cpu.edi;
    sub_43e910(app, cpu);
    pf::logInfo("carsound: ginsu file of %u bytes, sound pool's largest free block %u bytes: %s", bytes, cpu.eax,
                bytes + 0x400 <= cpu.eax ? "fits" : "does not fit, the ginsu gets no buffer");
}

}

}
