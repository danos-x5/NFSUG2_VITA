/* The race lobby on the Vita: when a full one starts by itself, who is gone from it, the online menu's view of it, what
 * its messages mean. C and C++. */
#ifndef ROAM_RACELOBBY_H
#define ROAM_RACELOBBY_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define RACE_FULL_US 200000           /* full this long before it starts */
#define RACE_OFF_US  5000000          /* after a called-off start */
typedef struct { int64_t full_at, off_at; } RaceAuto;

/* 1: a full lobby starts now. */
static inline int race_auto_due(RaceAuto *a, int64_t now, int n, int max, int may){
    if (n < 2 || n < max){ a->full_at = 0; return 0; }
    if (!a->full_at) a->full_at = now;
    return may && now - a->full_at >= RACE_FULL_US && (!a->off_at || now - a->off_at >= RACE_OFF_US);
}
/* A start was called off. */
static inline void race_auto_off(RaceAuto *a, int64_t now){ a->off_at = now; a->full_at = 0; }

/* The seconds shown before a start, 1 the last. */
static inline int race_count(int64_t us){
    return us <= 1000000 ? 1 : (int)((us + 999999) / 1000000);
}

/* A linked player still in free roam, wherever it drives. */
#define RACE_SNAP_US 2000000          /* a car driving near sends snapshots */
static inline int race_here(int lost, int paused, int roams, int64_t snap_age, int rests){
    return !lost && (paused || (roams && (rests || snap_age < RACE_SNAP_US)));
}
/* As roam_vita_member. */
#define RACE_LISTED 1                 /* the server has it in the race */
#define RACE_AFAR   2                 /* it joined through the menu */
#define RACE_MENUS  4                 /* it is out of free roam */
/* 1: it looks gone; distance does not count. */
static inline int race_gone(int member, int linked, int here){
    if (member & RACE_AFAR) return 0;
    return linked ? !here : !(member & RACE_LISTED) || (member & RACE_MENUS);
}

/* A host that neither touches the screen nor drives. */
#define RACE_ASK_US   90000000          /* asked whether it is there */
#define RACE_AWAY_US  120000000         /* out as the host */
#define RACE_DRIVE_M  10.f
#define RACE_IDLE_MPS 1.f
#define RACE_STEP_US  250000            /* driving is measured over this: shorter, a standing car's shake adds up */
typedef struct { int64_t at, from_at, seen_at; float fx, fy, x, y, driven; unsigned touches; int set; } RaceWatch;
static inline void race_watch_start(RaceWatch *w, int64_t now, unsigned touches){
    memset(w, 0, sizeof *w); w->at = now; w->touches = touches;
}
/* The time since it last did. */
static inline int64_t race_watch(RaceWatch *w, int64_t now, int world_runs, float x, float y, unsigned touches){
    float dx = x - w->x, dy = y - w->y, s = (float)(now - w->seen_at) / 1e6f, most = 3.f + 120.f * s;
    if (!world_runs || !w->set || dx * dx + dy * dy > most * most){
        w->set = world_runs; w->fx = x; w->fy = y; w->from_at = now;
    } else if (now - w->from_at >= RACE_STEP_US){
        float fx = x - w->fx, fy = y - w->fy, d2 = fx * fx + fy * fy, t = (float)(now - w->from_at) / 1e6f, d = 0.f;
        if (d2 >= RACE_IDLE_MPS * RACE_IDLE_MPS * t * t) d = __builtin_sqrtf(d2);
        w->driven += d; w->fx = x; w->fy = y; w->from_at = now;
    }
    w->x = x; w->y = y; w->seen_at = now;
    if (touches != w->touches || w->driven >= RACE_DRIVE_M){ w->touches = touches; w->driven = 0.f; w->at = now; }
    return now - w->at;
}
/* The seconds the question shows, 0: it does not. */
static inline int race_away_in(int64_t idle){
    if (idle < RACE_ASK_US) return 0;
    return idle >= RACE_AWAY_US ? 1 : (int)((RACE_AWAY_US - idle + 999999) / 1000000);
}
/* What the server says of a lobby's hosting. */
typedef struct {
    uint32_t serial, host, offered;                  /* core ids */
    int      nobody, n;
    uint32_t ids[8];                                 /* its players, the host first */
    int64_t  at;                                     /* when it said so */
} RaceHost;

/* The laps mprace.c's write_settings gives; 0: none. */
static inline int race_laps(int mode, int laps, int point_to_point){
    int least = mode == 10 ? 4 : 2;
    if (point_to_point || mode == 1 || mode == 2) return 0;
    return laps < least ? least : laps > 10 ? 10 : laps;
}

enum { RACE_STATE_NONE, RACE_STATE_ASKING, RACE_STATE_WAITING, RACE_STATE_STARTING, RACE_STATE_CHOOSING };   /* choosing: before it opens */
/* Who can join, the host's choice; none in a career lobby. */
enum { RACE_WHO_NONE, RACE_WHO_SIMILAR, RACE_WHO_EVERYONE };
typedef struct {
    uint32_t id, race;
    int      state, mode, players, max, mine, may;   /* mode: the network race's; may: the host can start it now */
    int      cars; char car[48];                     /* the race's car, how many to choose from */
    int      rating, of;                             /* its rating, and the race's another car has; 0 unknown */
    int      weak, strong;                           /* it is much weaker; the driven one's rating, too powerful */
    int      who, who_stage;                         /* RACE_WHO_*; who_stage: not similar cars, this stage and below */
    int      solo;                                   /* a lone host: the career's own race */
    int      starts;                                 /* starting: race_count */
    int      away;                                   /* race_away_in */
    char     host[33];
    uint32_t reward;
    int      stage;                                  /* 0: none */
    int      laps, heats;                            /* race_laps; heats: a URL race's */
    char     track[64];                              /* UTF-8, "" unknown */
    char     loaner[48];                             /* the host's car lent to us; "" none */
} RaceLobbyView;

/* A race of the list. */
typedef struct {
    int      mode, counts, side, stage;              /* side: its host is on our side of its race's stage */
    uint32_t reward;
    int      fit, mine, rating;                      /* carrule.h; our best car's rating (CAR_STRONG: the least), the race's */
    int      cap;                                    /* CAR_STRONG: for this stage and below; 0: the cars */
    int      why;                                    /* CAR_STRONG: RACE_WHY_* */
} RaceInfoView;
/* As menuapi.h Why. */
enum { RACE_WHY_NONE, RACE_WHY_POWER, RACE_WHY_STAGE, RACE_WHY_STAGE_ANY, RACE_WHY_KIND, RACE_WHY_NOT, RACE_WHY_SAID };

/* As menuapi.h RaceNote. */
enum { RACE_NOTE_LEFT_ALONE, RACE_NOTE_CALLED_OFF, RACE_NOTE_HOST_AWAY, RACE_NOTE_HOST_GONE, RACE_NOTE_FULL, RACE_NOTE_OUT,
       RACE_NOTE_NOT_TAKEN, RACE_NOTE_LEFT, RACE_NOTE_NOBODY, RACE_NOTE_AWAY,
       RACE_NOTE_TOO_OLD, RACE_NOTE_NOT_STARTED, RACE_NOTE_OWN_FIRST, RACE_NOTE_NO_CAR,
       RACE_NOTE_REPLACED, RACE_NOTE_NEW_HOST, RACE_NOTE_YOU_HOST, RACE_NOTE_POWER, RACE_NOTE_STAGE, RACE_NOTE_STAGE_ANY,
       RACE_NOTE_KIND, RACE_NOTE_NOT_ALLOWED, RACE_NOTE_SAID, RACE_NOTE_STARTED, RACE_NOTE_FRIENDS, RACE_NOTE_LOANER,
       RACE_NOTE_NO_LOANER, RACE_NOTE_COUNT };
#define RACE_STAGE_TEXT "This career race is for stage %d and below"
#define RACE_STAGE_ANY_TEXT "This race is for stage %d and below"
#define RACE_KIND_TEXT "None of your cars can be used in this race"
#define RACE_NOT_TEXT "You cannot join this race"
#define RACE_POWER_TEXT "Your cars are too powerful for this race: %d, the host's %d"
#define RACE_STARTED_TEXT "This race has already started"
#define RACE_FRIENDS_TEXT "Only the host's friends and crew can join this race"
#define RACE_LOANER_TEXT "You don't have a car that fits this race, so you'll race a loaner: %s"
#define RACE_NO_LOANER_HEAD "The host's car ("
#define RACE_NO_LOANER_TAIL ") is not in your game, so you cannot join this race"

/* What a message of roam_game.c's mp_note says, -1 another; its %s and %d. */
static inline int race_note_code(const char *text, char *name, size_t size, int *number, int *of){
    static const struct { int code; const char *text; } exact[] = {
        { RACE_NOTE_LEFT_ALONE, "Everyone else left: the race waits for players again" },
        { RACE_NOTE_HOST_GONE, "The race is off: its host is gone" },
        { RACE_NOTE_FULL, "The race is full" },
        { RACE_NOTE_OUT, "You are no longer in the race" },
        { RACE_NOTE_NOT_TAKEN, "The race did not take you" },
        { RACE_NOTE_LEFT, "You left the race" },
        { RACE_NOTE_AWAY, "You seemed away: the lobby is closed" },
        { RACE_NOTE_TOO_OLD, "The race could not start: a player's game is too old for it" },
        { RACE_NOTE_NOT_STARTED, "The race could not start" },
        { RACE_NOTE_NOT_STARTED, "The race is off: you are not in it" },
        { RACE_NOTE_OWN_FIRST, "Leave your own race first" },
        { RACE_NOTE_YOU_HOST, "You now host the race" },
        { RACE_NOTE_KIND, RACE_KIND_TEXT },
        { RACE_NOTE_NOT_ALLOWED, RACE_NOT_TEXT },
        { RACE_NOTE_STARTED, RACE_STARTED_TEXT },
        { RACE_NOTE_FRIENDS, RACE_FRIENDS_TEXT },
        { RACE_NOTE_NO_CAR, "Multiplayer races need your own car: buy one in your career first" },
    };
    static const struct { int code; const char *end; } named[] = {
        { RACE_NOTE_CALLED_OFF, " called off the race" },
        { RACE_NOTE_HOST_AWAY, " seemed away: the race is called off" },
        { RACE_NOTE_REPLACED, " hosts the race in your place" },
        { RACE_NOTE_NEW_HOST, " now hosts the race" },
    };
    size_t n = strlen(text);
    char unit[8];
    name[0] = 0; *number = *of = 0;
    for (size_t i = 0; i < sizeof exact / sizeof exact[0]; i++) if (!strcmp(text, exact[i].text)) return exact[i].code;
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++){
        size_t e = strlen(named[i].end);
        if (n <= e || strcmp(text + n - e, named[i].end)) continue;
        snprintf(name, size, "%.*s", (int)(n - e), text);
        return named[i].code;
    }
    {
        const size_t lh = sizeof RACE_LOANER_TEXT - 3, nh = sizeof RACE_NO_LOANER_HEAD - 1, nt = sizeof RACE_NO_LOANER_TAIL - 1;
        if (n > lh && !strncmp(text, RACE_LOANER_TEXT, lh)){ snprintf(name, size, "%s", text + lh); return RACE_NOTE_LOANER; }
        if (n > nh + nt && !strncmp(text, RACE_NO_LOANER_HEAD, nh) && !strcmp(text + n - nt, RACE_NO_LOANER_TAIL)){
            snprintf(name, size, "%.*s", (int)(n - nh - nt), text + nh);
            return RACE_NOTE_NO_LOANER;
        }
    }
    if (sscanf(text, RACE_POWER_TEXT, number, of) == 2) return RACE_NOTE_POWER;
    if (sscanf(text, RACE_STAGE_TEXT, number) == 1) return RACE_NOTE_STAGE;
    if (sscanf(text, RACE_STAGE_ANY_TEXT, number) == 1) return RACE_NOTE_STAGE_ANY;
    *number = *of = 0;
    if (sscanf(text, "Nobody joined in %d %7[a-z]: the lobby is closed", number, unit) == 2){
        if (unit[0] == 's') *number = (*number + 59) / 60;
        return RACE_NOTE_NOBODY;
    }
    return -1;
}
#endif
