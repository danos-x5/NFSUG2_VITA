// Bayview Forever 0.2.9's call of Career_OnEnterShop (0x54CAF0, thiscall(g_Career, shop record), ret 4) at 0x499497,
// where MOD_SWITCHES redirects it: the features' hooks around the game's own.

#include "../bvf.h"
#include <native/common.h>

namespace ug2
{

void sub_54caf0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void bvfEnterShop(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 shop = argument(cpu, 0);
    bvf::enterShopBefore(app, cpu, shop);
    if (cpu.terminate)
        return;
    sub_54caf0(app, cpu);
    if (cpu.terminate)
        return;
    bvf::enterShopAfter(app, cpu, shop);
}

}

}
