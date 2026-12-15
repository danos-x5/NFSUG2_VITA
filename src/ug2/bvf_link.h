#ifndef UG2_BVF_LINK_H_
#define UG2_BVF_LINK_H_

// Bayview Forever's Stage 6 features in the game (bvf_link.cpp and the other bvf_*link.cpp files).

#include <lib/winapp.h>

namespace ug2 { namespace bvf {

// MOD_SWITCHES flags (tools/recompiler/games/ug2.py).
extern bool endlessHooks, garageHooks;

// After bvf::configure, before the game runs: the Stage 6 features' hooks and guest memory.
void startStage6(win32::WinApplication& app);
// After player 1's profile load (0x5344D0).
void afterProfileLoad();

}}

#endif /* !UG2_BVF_LINK_H_ */
