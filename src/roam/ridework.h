#ifndef ROAM_RIDEWORK_H_
#define ROAM_RIDEWORK_H_

/* Other players' rides built natively for roam_game.c (carwork.cpp), on the cars' thread when asked. */

#include <stdint.h>
#include "roam_core.h"
#include "cartimeline.h"

#ifdef __cplusplus
extern "C" {
#endif
#define ROAM_RIDE_LATER (-2)
/* A job for this ride is under way. */
int roam_ride_busy(uint32_t ride);
/* Its job's state and times. */
void roam_ride_job(uint32_t ride, RoamJob *j);
/* The finished job for ride, asked with cc and nothing changed since: its ride put in, *missing, miss and why set:
 * 1; none: 0 (a finished one is dropped); -1: its result is no good, build it the guest's way now. */
int roam_ride_take(uint32_t ride, const rc_carcfg *cc, int *missing, char *miss, int misslen, char *why, int whylen);
/* After RideInfo::Init and the performance parts: the stock parts and cc's (stock: those only). later: posted,
 * ROAM_RIDE_LATER; else now: 1 done (*missing, miss), 0 not done (natives off, or Unlimiter's Extra Customization). */
int roam_ride_parts(uint32_t ride, uint32_t type, const rc_carcfg *cc, int stock, int later, int *missing, char *miss,
                    int misslen, const char *why);

#ifdef __cplusplus
}
#endif

#endif
