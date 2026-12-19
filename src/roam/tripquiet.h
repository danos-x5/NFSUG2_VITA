#ifndef ROAM_TRIPQUIET_H
#define ROAM_TRIPQUIET_H

// When a race trip is silent and the EA Trax pop-up stays away: until the race, or free roam again, is visible.

#include <cstdint>

namespace roam { namespace tripquiet {

const uint32_t Menus = 3, World = 6;    // the game's flow

struct View
{
    bool trip;          // under way
    bool covered;       // mprace_covered
    bool loading;       // PC_Loading.fng or HUD_World_Loading.fng up
    bool cover;         // the trip cover up
    bool seen;          // the world was visible since it loaded
    uint32_t flow;
};

// The race's loading screen before its results keeps sound.
inline bool silent(const View& v)
{
    return v.trip && (v.covered || (v.flow == World ? v.loading && !v.seen : v.loading || v.flow != Menus));
}

// View.seen, from the last frame's.
inline bool seenWorld(const View& v)
{
    return v.flow == World && (v.seen || !v.loading);
}

// Asked as a song starts, after the frame's phase.
inline bool popupHeld(const View& v)
{
    return v.trip && (v.loading || (v.flow == World ? v.cover : v.covered || v.flow != Menus));
}

}}

#endif
