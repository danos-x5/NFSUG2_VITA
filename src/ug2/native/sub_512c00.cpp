// Native sub_512c00 (cdecl, chunk), the GCareer chunk loader: the translated loader, then a car set's unlocked cars.

#include "../unlimiter.h"
#include <native/common.h>

namespace ug2
{

void sub_512c00_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void sub_512c00(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 id = rc::ld32(argument(cpu, 0));
    sub_512c00_guest(app, cpu);
    if (!cpu.terminate && id == 0x80034a10)
        unlimiter::careerLoaded();
}

}

}
