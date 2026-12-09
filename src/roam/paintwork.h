#ifndef ROAM_PAINTWORK_H_
#define ROAM_PAINTWORK_H_

#include <cstdint>

namespace roam { namespace paint
{

// Game thread. A paint is being handed over: its loops are taken, false: run here.
bool taking();
// Developer: the game makes it as well, and the two are compared.
bool checking();
bool takeSkin(uint32_t job);
bool takeRim(uint32_t target, uint32_t source, uint32_t mask, uint32_t colour);
// A loop the game runs itself, while g_timed.
extern bool g_timed;
void timed(uint32_t us);
// ...which need what the locks did not read back yet.
void leave();
// Writes a finished paint's textures; false: not finished yet. Waiting for it is for a paint or an unload to come.
bool finish(bool wait);

}}

#endif
