#ifndef ROAM_TRIPCOVER_H
#define ROAM_TRIPCOVER_H

/* The race trip's cover: the Revived fork's (mp_cover, ug2/tripcover.cpp) over every frame, fed by this state. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TC_PLAYERS 6

typedef struct { char name[32]; int finished, ours, points; float time; } TcResult;
typedef struct { char name[32]; int points, ours; } TcStanding;

typedef struct {
    const char *kind;           /* race_kind's English word */
    const char *step;           /* mprace_step's English text, "" none */
    char track[64];             /* UTF-8, "" none */
    int stage, heats, heat, laps, fin;
    int nplayers, me;
    char names[TC_PLAYERS][32];
    uint32_t counts, friends, crew;     /* bit i: player i */
    int nres;
    TcResult res[TC_PLAYERS];
    int prize, credit, credited;        /* credit: MPC_* */
    int nstand;
    TcStanding stand[TC_PLAYERS];
} TripCoverState;

/* The cover's state from roam_game.c; 0 when not covered. */
int roam_trip_cover_state(TripCoverState *s);

#ifdef __cplusplus
}
#endif

#endif
