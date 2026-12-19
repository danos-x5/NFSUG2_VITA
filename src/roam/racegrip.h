/* A race car's tyre grip times a factor, and back: the numbers alone (mprace.c grip_race). */
#ifndef RACEGRIP_H
#define RACEGRIP_H
#include <math.h>
#include <string.h>
#define RACEGRIP_MIN    0.80f
#define RACEGRIP_MAX    1.10f
#define RACEGRIP_FIELDS 6
typedef struct { float f, base[RACEGRIP_FIELDS], left[RACEGRIP_FIELDS]; } RaceGrip;   /* base: the game's own; left: as written */
/* 1 for what is no number. */
static inline float racegrip_clamp(float f){
    if (!isfinite(f)) return 1.f;
    return f < RACEGRIP_MIN ? RACEGRIP_MIN : f > RACEGRIP_MAX ? RACEGRIP_MAX : f;
}
/* Scales what the game wrote since; how many fields. */
static inline int racegrip_hold(RaceGrip *g, float v[RACEGRIP_FIELDS]){
    int n = 0;
    for (int i = 0; i < RACEGRIP_FIELDS; i++){
        if (g->f == 1.f || !memcmp(&v[i], &g->left[i], sizeof v[i])) continue;
        g->base[i] = v[i];
        g->left[i] = v[i] *= g->f;
        n++;
    }
    return n;
}
/* Gives the game's own back; how many fields. */
static inline int racegrip_back(const RaceGrip *g, float v[RACEGRIP_FIELDS]){
    int n = 0;
    for (int i = 0; i < RACEGRIP_FIELDS; i++){
        if (g->f == 1.f || memcmp(&v[i], &g->left[i], sizeof v[i])) continue;
        v[i] = g->base[i];
        n++;
    }
    return n;
}
#endif
