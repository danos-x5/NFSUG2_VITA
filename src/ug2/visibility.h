#ifndef UG2_VISIBILITY_H_
#define UG2_VISIBILITY_H_

// Baked visibility (dev_visibility_tables): per race track, the scenery each spot of the track never sees, from
// visibility/<track>.vis in the game folder. Player views only.

#include <recomp.h>

#include <cstdint>

namespace ug2 { namespace visibility {

const uint32_t RaceTrack = 0x0089e7a0;     // race parameters: track number

extern bool g_on;
extern int g_tablelessTrack;     // last track loaded without a table; -1 while one is loaded

// Reads dev_visibility_tables.
void configure();

// False when hidden() would surely be false: key off, no table.
inline bool mayHide()
{
    return g_on && int(rc::ld32(RaceTrack)) != g_tablelessTrack;
}

// True when the table hides instance index of section sec from cull info ci's camera.
bool hidden(uint32_t sec, uint32_t index, uint32_t inst, uint32_t ci);

}}

#endif /* !UG2_VISIBILITY_H_ */
