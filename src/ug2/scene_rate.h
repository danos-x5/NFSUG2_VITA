#ifndef UG2_SCENE_RATE_H_
#define UG2_SCENE_RATE_H_

// Frame rate by scene: frame_rate while driving or racing (game flow 6), menu_frame_rate everywhere else.

#include <cstdint>

namespace win32 { class WinApplication; }

namespace ug2 { namespace scenerate {

const uint32_t GameFlow = 0x8654a4;             // 1 start-up, 3 front end, 4 and 5 loading, 6 in the world
const uint32_t Gameplay = 6;
const int MenuDefault = 60, GameDefault = 30;

// The cfg rate in effect: 30, 60, or 0 for unlocked.
inline int rateFor(uint32_t gameFlow, int menuRate, int gameRate)
{
    return gameFlow == Gameplay ? gameRate : menuRate;
}

// Vblanks each frame is shown for.
inline uint32_t vblanksFor(int rate)
{
    return rate == 0 || rate >= 60 ? 1 : 2;
}

// The frame limiter inputs of 0x57EAD0: FrameMin in seconds, FrameMaxSixtieths in 1/60 s.
struct Limiter
{
    float min;
    float max;
};
const Limiter Unlocked = { 0.0f, 1.0e6f };      // no minimum step (no busy-wait), no maximum

// Values to store now; game keeps the game's own last values.
inline Limiter limit(Limiter current, bool unlocked, Limiter* game)
{
    if (current.min != Unlocked.min)
        game->min = current.min;
    if (current.max != Unlocked.max)
        game->max = current.max;
    return unlocked ? Unlocked : *game;
}

// Reads both keys; hooks the frame open and, if either is 0, QueryPerformanceCounter.
void configure(win32::WinApplication& app, bool hookClock);

}}

#endif
