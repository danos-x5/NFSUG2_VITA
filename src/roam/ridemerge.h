#ifndef ROAM_RIDEMERGE_H_
#define ROAM_RIDEMERGE_H_

/* Another player's car's SetRideInfo work done ahead on the cars' thread (ridemerge.cpp), taken only if its inputs are
 * unchanged. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Game thread: posts the ride's job; 1 posted. */
int roam_merge_post(uint32_t ride, uint32_t car);
/* Its job is under way. */
int roam_merge_busy(uint32_t ride);
/* Around SetRideInfo: offers the job's results to the natives. */
void roam_merge_begin(uint32_t ride, uint32_t car);
void roam_merge_end(void);
/* SetRideInfo's longest wait for the job (us). */
int64_t roam_merge_wait_us(void);
#ifdef __cplusplus
}
#endif

#endif
