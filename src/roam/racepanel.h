/* The race panel at a start: its lobbies for us, as nfsu2.xyz's desktop card shows them. C and C++. */
#ifndef ROAM_RACEPANEL_H
#define ROAM_RACEPANEL_H
#include <stdint.h>

#define RP_LOBBIES 8
#define RP_PLAYERS 6

enum { RP_HOST = 1, RP_BACK = 2, RP_STAR = 4 };                  /* a player's marks; BACK: on its way back to free roam */
enum { RP_GHOST = 1, RP_WALLS = 2, RP_AI = 4, RP_TRAFFIC = 8 };  /* the rules line; no advert of ours says them yet */

typedef struct {
    char    name[33];                   /* "" unclaimed */
    char    car[40];                    /* "" not known */
    uint8_t marks;
} RacePanelPlayer;

typedef struct {
    uint32_t lobby, host, race;         /* race: its record's name hash */
    float    x, y;                      /* its start */
    int      mode, n, max, stage, laps, heats;
    int      counts;                    /* a win counts in our career */
    int      career;                    /* ...in its host's: those come first */
    int      hub;                       /* its place in the hub's list; -1 not there */
    int      rules;                     /* RP_GHOST... */
    float    vs;                        /* the fastest other car over ours, as the race evens them; 0 not known */
    char     track[64];
    int      np;
    RacePanelPlayer p[RP_PLAYERS];
} RacePanelLobby;

typedef struct {
    int n;
    RacePanelLobby l[RP_LOBBIES];
} RacePanelView;

/* Career lobbies first, then the hub's order, then by id. */
static inline int rp_before(const RacePanelLobby *a, const RacePanelLobby *b){
    if (!a->career != !b->career) return a->career != 0;
    if (a->hub != b->hub) return b->hub < 0 || (a->hub >= 0 && a->hub < b->hub);
    return a->lobby < b->lobby;
}
static inline void rp_sort(RacePanelView *v){
    for (int i = 1; i < v->n; i++)
        for (int k = i; k > 0 && rp_before(&v->l[k], &v->l[k - 1]); k--){
            RacePanelLobby t = v->l[k]; v->l[k] = v->l[k - 1]; v->l[k - 1] = t;
        }
}
/* Each lobby's place among the hub's entries at its start (players n[]): the same count first. */
static inline void rp_hub_places(RacePanelView *v, const int *n, int count){
    int taken[RP_LOBBIES * 2] = { 0 };
    for (int i = 0; i < v->n; i++) v->l[i].hub = -1;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < v->n; i++)
            for (int k = 0; k < count && k < RP_LOBBIES * 2 && v->l[i].hub < 0; k++)
                if (!taken[k] && (pass || n[k] == v->l[i].n)){ taken[k] = 1; v->l[i].hub = k; }
}

#ifdef __cplusplus
extern "C" {
#endif
/* Game thread: the lobbies at the start the car is at, in that order; 0 none. */
int roam_game_race_panel(RacePanelView *o);
#ifdef __cplusplus
}
#endif

#endif
