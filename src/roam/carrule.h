/* Which cars may race together, by their ratings as the race counts them. Pure, C and C++; docs/online-menu-ui.md,
 * "Similar cars". */
#ifndef ROAM_CARRULE_H
#define ROAM_CARRULE_H
#include <stdint.h>

#define CAR_RULE_RATIO 1.5f           /* rated this many times another: no match */
#define CAR_RATING_MAX 5000           /* as RC_EXT_RATING; 0 a rating not known */
/* As menuapi.h CarFit. */
enum { CAR_FITS, CAR_WEAK, CAR_STRONG };

/* A car against the race's, both as counted; 0 not known. */
static inline int car_fit(float car, float of){
    if (!(car > 0.f) || !(of > 0.f)) return CAR_FITS;
    return car > CAR_RULE_RATIO * of ? CAR_STRONG : CAR_RULE_RATIO * car < of ? CAR_WEAK : CAR_FITS;
}
/* Car i of ours, 0 the driven one. */
static inline int car_allowed(int i, float car, float of, int limit){
    return !limit || !(of > 0.f) || (car > 0.f ? car_fit(car, of) != CAR_STRONG : i == 0);
}
/* The driven one, else the nearest by rating; -1 none. */
static inline int car_pick(const float *car, const int *can, int n, float of, int limit){
    int best = -1;
    float off = 0.f;
    for (int i = 0; i < n; i++){
        if (!can[i] || !car_allowed(i, car[i], of, limit)) continue;
        if (i == 0) return 0;
        float q = car[i] > of ? car[i] / of : of / car[i];
        if (best < 0 || q < off){ best = i; off = q; }
    }
    return best;
}
/* The best one's fit; which: it, else the least, -1. */
static inline int car_best_fit(const float *car, const int *can, int n, float of, int limit, int *which){
    int fit = CAR_STRONG, best = -1, least = -1;
    for (int i = 0; i < n; i++){
        if (!can[i]) continue;
        if (least < 0 || (car[i] > 0.f && car[i] < car[least])) least = i;
        if (!car_allowed(i, car[i], of, limit)) continue;
        int f = car_fit(car[i], of) == CAR_WEAK ? CAR_WEAK : CAR_FITS;
        if (f < fit || (f == fit && car[i] > car[best])){ fit = f; best = i; }
    }
    *which = fit == CAR_STRONG ? least : best;
    return least < 0 ? CAR_FITS : fit;
}

/* On the wire, 16 bits: the game's rating, and whether a race counts it more. */
#define CAR_WIRE_RATING 0x1fffu
#define CAR_WIRE_MORE   0x8000u
static inline int car_wire_rating(unsigned wire){ int r = (int)(wire & CAR_WIRE_RATING); return r <= CAR_RATING_MAX ? r : 0; }
#endif
