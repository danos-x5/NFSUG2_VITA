#ifndef DEV_SCENE_LOG_H_
#define DEV_SCENE_LOG_H_

// Scene log (scene_log=on with timing_log=on): scenery counts by width, cull, draw and flush times. DEV_TOOLS only.

#include <cstdint>

#define SCENE_STATS(...) { __VA_ARGS__ }

namespace ug2 { namespace scenery {

const int WidthBands = 8;   // below 2, 4, 8, 16, 32, 64, 128 pixels, and the rest

// Sums since start-up (scale aside), written by the game thread only.
struct Counters
{
    uint32_t tested[2];                 // instances reaching the size test: player views, other views
    uint32_t engineCulled[2];           // rejected by the game's own size limits
    uint32_t smallCulled[2];            // rejected by dev_world_min_pixels / dev_reflection_min_pixels
    uint32_t smallPolys[2];
    uint32_t precullCalls[2];           // cull calls; with a preculler cell; hidden by the preculler
    uint32_t precullCells[2];
    uint32_t precullInView[2];          // hidden by the preculler but inside the view
    uint32_t precullPolys[2];
    uint32_t visibilityCulled;          // player views: hidden by the track's visibility table
    uint32_t lowered, loweredFrom, loweredTo;   // dev_world_lod_pixels: instances, polys before and after
    uint32_t drawn[2][WidthBands];
    uint32_t polys[2][WidthBands];      // model field 0x14 of the drawn ones
    uint32_t calls[PhaseCount];
    uint32_t us[PhaseCount];
    uint64_t instructions[PhaseCount];  // host builds only
    uint64_t threadInstructions;        // the game thread's count at its last timed call
    float scale;                        // the player view's pixel scale, last seen
};

extern Counters g_counters;
extern bool g_log;

// Reads scene_log and starts the log.
void configureLog();
inline bool logging() { return g_log; }

struct Stamp
{
    uint32_t us;
    uint64_t instructions;
};

// Scene log: the calling thread's time and instruction count.
Stamp stamp();
// Scene log: adds the time since start to a phase.
void add(Phase phase, const Stamp& start);

// Runs body, timed as a phase while the scene log is on.
template <typename Body>
inline void timed(Phase phase, Body body)
{
    if (__builtin_expect(!g_log, 1))
    {
        body();
        return;
    }
    const Stamp start = stamp();
    body();
    add(phase, start);
}

inline int widthBand(float pixels)
{
    int band = 0;
    for (float edge = 2.0f; band < WidthBands - 1 && pixels >= edge; edge *= 2.0f)
        ++band;
    return band;
}

}}

#endif /* !DEV_SCENE_LOG_H_ */
