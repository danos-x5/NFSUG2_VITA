// Bayview Forever 0.2.9 in the running game: its switches and guest floats from the settings, and Respawn at Garage's
// spot file. The natives are in native/bvf_*.cpp.

#include "bvf_game.h"
#include "bvf.h"
#include <platform/log.h>
#include <recomp.h>
#include <cstdio>

namespace ug2 { namespace bvf {

bool blockHooked = false, blockGap = false, passGap = false, catchUpOff = false, respawn = false;

namespace garage
{

namespace
{

Spot s_spot;

// The garage's spot as the game saves it on driving in (CRIB_1), the same for every player.
const float BuiltIn[4] = { 656.0490f, -102.1455f, 15.8103f, 0.0f };
const uint16_t BuiltInHeading = 28576;

}

Spot load(const std::string& path)
{
    Spot spot;
    if (FILE* in = fopen(path.c_str(), "r"))
    {
        char line[256];
        while (fgets(line, sizeof line, in))
        {
            float x, y, z, w;
            unsigned heading;
            if (sscanf(line, "spot %f %f %f %f %u", &x, &y, &z, &w, &heading) == 5 && heading <= 0xffff)
                spot = Spot{ true, { x, y, z, w }, uint16_t(heading) };
        }
        fclose(in);
    }
    if (!spot.known)
        spot = Spot{ true, { BuiltIn[0], BuiltIn[1], BuiltIn[2], BuiltIn[3] }, BuiltInHeading };
    return spot;
}

bool save(const std::string& path, const Spot& spot)
{
    FILE* out = fopen(path.c_str(), "w");
    if (!out)
        return false;
    fprintf(out, "; Bayview Forever's Respawn at Garage: where free roam starts after a profile load or Quit to Main\n"
                 "; Menu. Written when you drive into your garage; delete it to use the built-in spot again.\n");
    fprintf(out, "spot %.4f %.4f %.4f %.4f %u\n", spot.pos[0], spot.pos[1], spot.pos[2], spot.pos[3],
            unsigned(spot.heading));
    return fclose(out) == 0;
}

const Spot& spot()
{
    return s_spot;
}

void set(const Spot& spot)
{
    s_spot = spot;
}

}

namespace game
{

void afterShop(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop);

void install()
{
    const Settings& s = settings();
    // Bayview Forever 0.2.9 [Features] RaceAI: the block searches' calls, always while it is on
    blockHooked = s.raceAi;
    // Bayview Forever 0.2.9 [RaceAI] BlockMinGap: "gap >= -BlockMinGap -> no block" (also ends a running block)
    blockGap = s.raceAi && s.blockMinGap > 0.0f;
    rc::stf32(BlockCompare, -s.blockMinGap);
    // Bayview Forever 0.2.9 [RaceAI] PassClearGap: the pass compare reads what native::bvfPassFindEntry writes
    passGap = s.raceAi && s.passClearGap > 0.0f;
    rc::stf32(PassCompare, 0.0f);
    // Bayview Forever 0.2.9 [RaceAI] DisableCatchUp: both reads of the Catch Up option give 0
    catchUpOff = s.raceAi && s.disableCatchUp;
    // Bayview Forever 0.2.9 [Features] RespawnAtGarage: profile load, Quit to Main Menu, the garage's spot
    respawn = s.respawnAtGarage;
    if (respawn)
    {
        garage::set(garage::load(dataPath("garage-spot.txt")));
        addShopHooks(nullptr, &afterShop);
    }
    if (s.raceAi || s.respawnAtGarage)
        pf::logInfo("bvf: racer AI %d (gap %g m, start %g s, delay %g s, pass %g m, block you %d, no catch-up %d), "
                    "respawn at garage %d (%.2f %.2f %.2f, heading %u)", s.raceAi, s.blockMinGap, s.blockStartDelay,
                    s.blockDelay, s.passClearGap, s.blockPlayer, s.disableCatchUp, s.respawnAtGarage,
                    garage::spot().pos[0], garage::spot().pos[1], garage::spot().pos[2],
                    unsigned(garage::spot().heading));
}

}

}}
