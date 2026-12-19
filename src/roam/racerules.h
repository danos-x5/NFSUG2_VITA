/* What the server's race rules say to a game, and what a game tells of itself for them. Every number of the server's is
 * clamped here. C and C++; docs/online-rules.md. */
#ifndef ROAM_RACERULES_H
#define ROAM_RACERULES_H
#include <stdint.h>
#include <string.h>

/* A race type's bit, by mprace.c's N_MODE; -1 none. */
#define RR_TYPES 6
static inline int rr_type(int mode){ return mode >= 0 && mode <= 4 ? mode : mode == 10 ? 5 : -1; }
#define RR_BALANCED 0x17u             /* circuit, sprint, drag, URL: as built in */

/* ---- a lobby's numbers ---- */
#define RR_NAME    16                 /* a car type's name, as CarTypeInfo has it; "*" any */
#define RR_FACTORS 32
typedef struct { char type[RR_NAME]; uint8_t modes; float value; } RaceFactor;
typedef struct {
    uint32_t   id;                    /* the rules', 0 none */
    float      up, down, share, close, close_drag;
    uint8_t    modes;                 /* the types evened out */
    int        ncars, ngrips;
    RaceFactor car[RR_FACTORS], grip[RR_FACTORS];
} RaceNumbers;
static inline float rr_clamp(float v, float lo, float hi, float none){
    return !(v == v) ? none : v < lo ? lo : v > hi ? hi : v;
}
#define RR_CAR_LEAST  0.5f
#define RR_CAR_MOST   2.f
#define RR_GRIP_LEAST 0.5f
#define RR_GRIP_MOST  1.5f
static inline void rr_safe_factors(RaceFactor *f, int *n, float lo, float hi){
    if (*n < 0 || *n > RR_FACTORS) *n = 0;
    for (int i = 0; i < *n; i++){
        f[i].type[RR_NAME - 1] = 0;
        f[i].value = rr_clamp(f[i].value, lo, hi, 1.f);
        f[i].modes &= (1u << RR_TYPES) - 1u;
    }
}
/* Nothing a race could not run with. */
static inline void rr_safe(RaceNumbers *n){
    n->up = rr_clamp(n->up, 0.f, 2.f, 0.f); n->down = rr_clamp(n->down, 0.f, 0.9f, 0.f);
    n->share = rr_clamp(n->share, 0.f, 1.f, 0.f); n->close = rr_clamp(n->close, 0.f, 1.f, 0.f);
    n->close_drag = rr_clamp(n->close_drag, 0.f, 1.f, 0.f);
    n->modes &= (1u << RR_TYPES) - 1u;
    rr_safe_factors(n->car, &n->ncars, RR_CAR_LEAST, RR_CAR_MOST);
    rr_safe_factors(n->grip, &n->ngrips, RR_GRIP_LEAST, RR_GRIP_MOST);
}
/* A type's own factor before "*"'s; 1 none. */
static inline float rr_factor(const RaceFactor *f, int n, const char *type, int mode){
    int t = rr_type(mode);
    float any = 1.f;
    for (int i = 0; t >= 0 && type && i < n && i < RR_FACTORS; i++){
        if (!(f[i].modes >> t & 1u)) continue;
        if (!strcmp(f[i].type, type)) return f[i].value;
        if (!strcmp(f[i].type, "*")) any = f[i].value;
    }
    return any;
}

/* ---- its word on a lobby, for one player ---- */
enum { RV_OK, RV_WEAK, RV_POWER, RV_STAGE, RV_KIND, RV_OTHER,     /* from RV_POWER on: not for us */
       RV_LOANER };                   /* ...but this: we race its host's car */
#define RVF_HIDDEN   0x01u            /* not listed */
#define RVF_OUTPACED 0x02u            /* its cars are usually faster than ours */
#define RVF_WHO      0x04u            /* its host may let everyone in */
#define RVF_STRONG   0x08u            /* the driven car is too powerful */
#define RVF_CAREER   0x10u            /* RV_STAGE: a career lobby's */
#define RVF_WHOSTAGE 0x20u            /* RVF_WHO: else its stage and below */
#define RVF_NOTIFY   0x40u            /* the menu's icon and Enter box may show it */
#define RV_CHARS     80               /* of the server's words */
#define RV_TEXT      160              /* ...their bytes of UTF-8 */
typedef struct {
    int      result, flags;
    int      mask, weak;              /* our cars that may race, and are much weaker: bits by slot */
    int      def;                     /* the car to start with, a slot; -1 none */
    int      mine, of, stage;         /* the texts' numbers; 0 none */
    uint32_t key[2];                  /* its place in the list, the least first: a win does not count for us, it does */
    uint32_t notice[2];               /* ...among the ones the icon may show */
    char     text[RV_TEXT];           /* RV_OTHER: the server's own words */
} RaceVerdict;
static inline int rv_refused(const RaceVerdict *v){ return v->result >= RV_POWER && v->result != RV_LOANER; }
static inline int rv_loaner(const RaceVerdict *v){ return v->result == RV_LOANER; }

/* A race's built-in place in the list, the least first. */
static inline uint32_t rr_key(int fit, int own_private, int counts, int side, int own, int players){
    return (uint32_t)(fit < 2 ? fit : 2) << 30 | (uint32_t)!own_private << 29 | (uint32_t)!counts << 28 | (uint32_t)!side << 27 |
           (uint32_t)!own << 26 | (uint32_t)(15 - (players < 0 ? 0 : players > 15 ? 15 : players)) << 22;
}

/* ---- what a game tells ---- */
#define RR_CARS      5
#define RR_LEVELS    10
#define RI_CAR_SUV    0x01
#define RI_CAR_EDITED 0x02            /* its type's data is not the game's */
#define RI_CAR_DRIVEN 0x04
typedef struct {
    uint32_t handle;                  /* 0: no car in the slot */
    char     type[RR_NAME];
    int      rating, cls, kg, kw, kmh, flags;   /* rating, kg, kw, kmh 0 and cls -1: not known */
    int      nitrous;                 /* its torque, N m: 500 with any part, 0 none */
    uint8_t  level[RR_LEVELS];        /* its upgrades by the game's category, in tenths: 0 to 30; 2 the nitrous */
} RaceInfoCar;
#define RI_STORY    0x01              /* a story step runs */
#define RI_PROLOGUE 0x02              /* no car of its own yet */
#define RI_SPONSOR  0x04              /* signed at this stage */
typedef struct { int stage, flags, cars; uint32_t driven; } RaceInfoCareer;
enum { RI_NONE, RI_CHOOSING, RI_HOST, RI_ASKED, RI_IN, RI_COUNT, RI_TRIP };
#define RI_COUNTS  0x01               /* a win counts for this player */
#define RI_SIMILAR 0x02
#define RI_STAGED  0x04
#define RI_SUV     0x08               /* an SUV event */
#define RI_P2P     0x10               /* no laps */
typedef struct { uint32_t lobby, race, handle; int state, mode, stage, laps, heats, flags, slot; } RaceInfoLobby;
typedef struct { uint32_t lobby, race, rules; int mode, place, rating; float factor, grip; int fps10, low10; } RaceInfoResult;
#endif
