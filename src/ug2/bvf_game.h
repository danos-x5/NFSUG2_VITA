#ifndef UG2_BVF_GAME_H_
#define UG2_BVF_GAME_H_

// Bayview Forever 0.2.9's game code switches (MOD_SWITCHES), the guest floats they read and its features' state.

#include <x86.h>
#include <string>

namespace ug2 { namespace bvf {

extern bool blockHooked, blockGap, passGap, catchUpOff, respawn;   // MOD_SWITCHES flags

namespace game
{
// Zero bytes past .rdata the switched compares read (MOD_SWITCHES 0x4142E0, 0x42B97F).
const x86::reg32 BlockCompare = 0x7e7fd8;   // -BlockMinGap, AI_FindCarToBlock's gap compare
const x86::reg32 PassCompare = 0x7e7fdc;    // written per call by native::bvfPassFindEntry
// After configure, before the game runs: the switches and the compares' values from the settings.
void install();
}

namespace raceai
{
// This race's decisions so far, logged every 30 s of race clock and at the next race.
struct Counts
{
    int playerBlocks = 0, held = 0, refused = 0, startRefused = 0, aiBlocks = 0;    // stretches, as the mod logs
    int searches = 0, found = 0;                                                    // block-start searches, with a target
    int passFrames = 0, passHeld = 0;           // pass frames on the player, held wide by PassClearGap (gap past 0)
    float maxBoost = 0;                                                             // car+0x468 seen at searches
};
const Counts& counts();
int raceNumber();
}

namespace garage
{
// Free roam's start spot: g_Career+0x8750 x, y, z, w floats and the u16 heading at +0x8760.
struct Spot
{
    bool known = false;
    float pos[4] = {};
    uint16_t heading = 0;
};
// garage-spot.txt's last valid "spot x y z w heading" line, else the built-in spot.
Spot load(const std::string& path);
bool save(const std::string& path, const Spot& spot);
const Spot& spot();
}

}}

#endif
