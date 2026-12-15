// Native sub_512c00 (cdecl, chunk), the GCareer chunk loader: the translated loader, its car unlock records kept, then
// a car set's unlocked cars.

#include "../carorder.h"
#include "../unlimiter.h"
#include <native/common.h>

namespace ug2
{

void sub_512c00_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

// Port: the records as loaded, for the car lists' unlock order.
void keepUnlocks()
{
    const x86::reg32 table = rc::ld32(unlimiter::CarUnlocks);
    const int32_t count = int32_t(rc::ld32(unlimiter::CarUnlockCount));
    if (!table || count <= 0 || count > 4096)
        return;
    std::vector<carorder::Unlock>& kept = carorder::loadedUnlocks();
    std::vector<carorder::Unlock> now;
    for (int32_t i = 0; i < count; ++i)
    {
        const x86::reg32 record = table + x86::reg32(i) * unlimiter::CarUnlockSize;
        carorder::Unlock u;
        u.car = rc::ld32(record);
        u.events[0] = rc::ld32(record + 4);
        u.events[1] = rc::ld32(record + 8);
        // The loader runs again over records careerLoaded cleared: keep their events as first loaded.
        for (const carorder::Unlock& k : kept)
            if (k.car == u.car && !u.events[0] && !u.events[1])
            {
                u.events[0] = k.events[0];
                u.events[1] = k.events[1];
            }
        now.push_back(u);
    }
    kept.swap(now);
}

}

void sub_512c00(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 id = rc::ld32(argument(cpu, 0));
    sub_512c00_guest(app, cpu);
    if (!cpu.terminate && id == 0x80034a10)
    {
        keepUnlocks();
        unlimiter::careerLoaded();
    }
}

}

}
