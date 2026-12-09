#ifndef DEV_CULL_CHECK_H_
#define DEV_CULL_CHECK_H_

// Scenery cull check (dev_cull_check=on): the walk's own tests against the calls they replace, which stay in effect.
// DEV_TOOLS only.

#include <cstdint>

namespace ug2 { namespace cullcheck {

enum Kind { NodeBox, InstanceBox, Pixels, Skip, KindCount };

bool on();

// One comparison: the walk's value against the call's; logs the first mismatches and a summary now and then.
void note(Kind kind, uint32_t walk, uint32_t call);

}}

#endif /* !DEV_CULL_CHECK_H_ */
