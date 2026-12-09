#ifndef DEV_DRAW_OBJECTS_H_
#define DEV_DRAW_OBJECTS_H_

// Draw objects (on with debug_occlusion_frames): the scenery instance behind each recorded draw. DEV_TOOLS only.

#include <cstdint>

namespace ug2 { namespace drawobj {

extern bool g_on;

extern bool g_baking;

// Reads debug_occlusion_frames and debug_visibility_bake; sets the render hooks.
void configure();
inline bool on() { return g_on; }
inline bool baking() { return g_baking; }

// Scenery cull: player-view instance inst is index of section sec.
void noteInstance(uint32_t sec, uint32_t index, uint32_t inst, uint32_t ci);
// Game thread: the instance StuffScenery hands on now in view, 0 none.
void submitting(uint32_t instance, uint32_t view);
// debug_visibility_bake: the chase camera's yaw for a frame, degrees.
float bakeYaw(uint32_t frame);
// After SubmitMesh (0x5ceb30): the entry it queued belongs to that instance.
void submitted(uint32_t textureInfo);
// Flush thread: draws until entryEnd belong to the entry's instance.
void entryBegin(uint32_t entry);
void entryEnd();

}}

#endif
