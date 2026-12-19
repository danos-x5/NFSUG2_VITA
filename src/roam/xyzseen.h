#ifndef ROAM_XYZSEEN_H_
#define ROAM_XYZSEEN_H_

/* The race lobbies roam_game.c heard of from their hosts (peers' adverts), for the online menu (xyzapi.h). C and C++. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint32_t lobby, host, race;     /* race: its record's name hash (race record +8) */
    float    x, y;                  /* where its race starts, m */
    uint8_t  n, max, state;         /* players, places, RC_LS_* */
    uint8_t  priv, staged, past, hstage;
    uint8_t  mate, career;          /* its host is our friend or crew-mate; its race counts in its host's career */
    int64_t  heardUs;               /* roam_plat_now_us of its last advert */
} RoamAdvert;

/* Game thread: up to max of them, the newest first; how many. */
int roam_game_adverts(RoamAdvert *out, int max);

/* Game thread: xyzapi.h's join; states as its JoinState. */
enum { ROAM_JOIN_IDLE, ROAM_JOIN_TRAVELLING, ROAM_JOIN_WAITING, ROAM_JOIN_JOINING, ROAM_JOIN_IN_LOBBY, ROAM_JOIN_ON_TRIP,
       ROAM_JOIN_REFUSED, ROAM_JOIN_FAILED };
int  roam_game_join(uint32_t race, float x, float y);
int  roam_game_join_lobby(uint32_t lobby);     /* that lobby at the start we are at */
int  roam_game_join_state(const char **why);
void roam_game_join_leave(void);

/* Game thread: last world change taken, and what holds one. */
enum { ROAM_ROOM_FREE, ROAM_ROOM_RACE, ROAM_ROOM_OUTRUN, ROAM_ROOM_LOBBY };
uint32_t roam_game_room_taken(void);
int roam_game_room_hold(void);

#ifdef __cplusplus
}
#endif

#endif
