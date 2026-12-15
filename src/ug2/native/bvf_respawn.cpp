// Bayview Forever 0.2.9 Respawn at Garage: the calls MOD_SWITCHES redirects to Career_LoadFromBuffer (0x529230) and
// the pause menu's quit (0x4A7CF0), and the hook after Career_OnEnterShop.

#include "../bvf.h"
#include "../bvf_game.h"
#include <native/common.h>
#include <platform/log.h>
#include <cstring>

namespace ug2
{

void sub_529230(win32::WinApplication* app, x86::CPU& cpu);
void sub_4a7cf0(win32::WinApplication* app, x86::CPU& cpu);

namespace bvf { namespace garage {

void set(const Spot& spot);

namespace
{

typedef x86::reg32 reg32;

const reg32 Career = 0x85ad40;
const reg32 SpotSaved = Career + 0x8744, SpotPos = Career + 0x8750, SpotHeading = Career + 0x8760;
const reg32 CareerCarBought = Career + 0x873d;
const reg32 GameMode = 0x850078;            // 1: career
const reg32 ShopType = 0x50;                // 0: the garage, CRIB_1

bool careerCar()
{
    return rc::ld8(CareerCarBought) != 0;
}

// Free roam starts at the garage; needs a career car.
bool startAtGarage()
{
    if (!spot().known || !careerCar())
        return false;
    rc::st8(SpotSaved, 1);
    for (int i = 0; i < 4; ++i)
        rc::stf32(SpotPos + 4 * i, spot().pos[i]);
    rc::st16(SpotHeading, spot().heading);
    return true;
}

}

}

namespace game
{

// After Career_OnEnterShop: the garage's spot is remembered.
void afterShop(win32::WinApplication*, x86::CPU&, uint32_t shop)
{
    // Bayview Forever 0.2.9 [Features] RespawnAtGarage: the garage's own spot, kept in garage-spot.txt
    using namespace garage;
    if (!shop || rc::ld8(shop + ShopType) != 0 || !rc::ld8(SpotSaved))
        return;
    Spot s;
    s.known = true;
    for (int i = 0; i < 4; ++i)
        s.pos[i] = rc::ldf32(SpotPos + 4 * i);
    s.heading = rc::ld16(SpotHeading);
    const Spot& old = spot();
    if (old.known && !memcmp(s.pos, old.pos, sizeof s.pos) && s.heading == old.heading)
        return;
    set(s);
    const bool saved = garage::save(dataPath("garage-spot.txt"), s);
    pf::logInfo("bvf: drove into the garage at %.2f %.2f %.2f, heading %u: the start spot%s", s.pos[0], s.pos[1],
                s.pos[2], unsigned(s.heading), saved ? "" : " (garage-spot.txt not written)");
}

}

}

namespace native
{

typedef x86::reg32 reg32;

// Career_LoadFromBuffer's one call (0x53450F, thiscall(g_Career, buffer, size), ret 8).
void bvfCareerLoad(win32::WinApplication* app, x86::CPU& cpu)
{
    using namespace bvf::garage;
    const reg32 career = cpu.ecx;
    sub_529230(app, cpu);
    if (cpu.terminate || career != Career)
        return;
    // Bayview Forever 0.2.9 [Features] RespawnAtGarage: a loaded profile starts at the garage
    const float x = rc::ldf32(SpotPos), y = rc::ldf32(SpotPos + 4);
    if (startAtGarage())
        pf::logInfo("bvf: profile loaded: free roam starts at the garage (saved spot %.0f %.0f)", x, y);
    else
        pf::logInfo("bvf: profile loaded: no career car yet, start spot left as saved");
}

// Pause menu quit (0x4C21F7, 0x4C2444; thiscall(screen)).
void bvfQuitToMenu(win32::WinApplication* app, x86::CPU& cpu)
{
    using namespace bvf::garage;
    sub_4a7cf0(app, cpu);
    if (cpu.terminate || int32_t(rc::ld32(GameMode)) != 1)
        return;
    // Bayview Forever 0.2.9 [Features] RespawnAtGarage: back in the career, free roam starts at the garage
    const float x = rc::ldf32(SpotPos), y = rc::ldf32(SpotPos + 4);
    if (startAtGarage())
        pf::logInfo("bvf: quit to the main menu: free roam will start at the garage (left at %.0f %.0f)", x, y);
    else
        pf::logInfo("bvf: quit to the main menu: no career car, start spot left as saved");
}

}

}
