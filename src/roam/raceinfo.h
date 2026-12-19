/* What the online menu tells of a race: what a win and a quit do, and how a race ended. Pure, C and C++. */
#ifndef ROAM_RACEINFO_H
#define ROAM_RACEINFO_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* As menuapi.h Counts. */
enum { RACE_COUNTS_UNKNOWN, RACE_COUNTS_YES, RACE_COUNTS_WON, RACE_COUNTS_LATER, RACE_COUNTS_SPONSOR, RACE_COUNTS_CONTRACT,
       RACE_COUNTS_MORE_WINS, RACE_COUNTS_SUV, RACE_COUNTS_STORY, RACE_COUNTS_NO, RACE_COUNTS_COUNT };
typedef struct {
    int counts;
    int fee;                                         /* 0: not known or none */
    int even, outpaced;
} RaceFactsView;
/* Whether a win counts in the career, or why not. */
static inline int race_counts(int counts, int won, int story, int suv, int stage, int race_stage, int kind, int sponsor){
    if (counts) return RACE_COUNTS_YES;
    if (won) return RACE_COUNTS_WON;
    if (story) return RACE_COUNTS_STORY;
    if (suv) return RACE_COUNTS_SUV;
    if (race_stage > stage) return RACE_COUNTS_LATER;
    if (race_stage < stage || !stage) return RACE_COUNTS_NO;
    return kind == 1 ? sponsor ? RACE_COUNTS_CONTRACT : RACE_COUNTS_SPONSOR : kind == 2 ? RACE_COUNTS_MORE_WINS : RACE_COUNTS_LATER;
}
/* The fee as the bank holds it. */
static inline int race_fee(int fee, uint32_t bank, int wins_wait){
    if (fee <= 0) return 0;
    return bank >= (uint32_t)fee ? fee : wins_wait ? 0 : (int)bank;
}

/* As menuapi.h RaceEnd, RaceOff and RaceCareer. */
enum { RACE_END_NONE, RACE_END_PLACE, RACE_END_UNFINISHED, RACE_END_CUT, RACE_END_QUIT, RACE_END_OFF, RACE_END_COUNT };
enum { RACE_OFF_NONE, RACE_OFF_HOST, RACE_OFF_OTHERS, RACE_OFF_LOST, RACE_OFF_SERVER, RACE_OFF_NOBODY, RACE_OFF_COUNT };
enum { RACE_CAREER_NONE, RACE_CAREER_TOOK, RACE_CAREER_WAITS, RACE_CAREER_REFUSED, RACE_CAREER_ONLY_WIN, RACE_CAREER_COUNT };
enum { RACE_PAID_NO, RACE_PAID_CRIB, RACE_PAID_ROAM };
typedef struct {
    int     mode, end, off;                          /* mode: the network race's */
    int     place, points;
    int     alone;                                   /* the others quit */
    int     prize, fee, career;                      /* what the bank got and paid */
    int     engine;                                  /* per cent */
    int     nheats; uint8_t heat[3];                 /* places, 0 not finished */
    char    winner[33], who[33];
} RaceResultView;
/* How the race ended for us. */
static inline int race_end(int failed, int raced, int place, int quit, int heats, int heats_raced, int row){
    if (failed && !raced) return RACE_END_OFF;
    if (place > 0) return RACE_END_PLACE;
    if (quit) return RACE_END_QUIT;
    return (heats > 1 ? heats_raced < heats : !row) ? RACE_END_CUT : RACE_END_UNFINISHED;
}
/* What the career did with it: credit, credited as mprace.h. */
static inline int race_career(int counts, int credit, int credited, int paid, int place){
    if (credit == 1) return !paid ? RACE_CAREER_NONE : credited < 0 ? RACE_CAREER_REFUSED : credited == 0 ? RACE_CAREER_NONE
                           : paid == RACE_PAID_ROAM ? RACE_CAREER_WAITS : RACE_CAREER_TOOK;
    return !credit && counts && place > 1 ? RACE_CAREER_ONLY_WIN : RACE_CAREER_NONE;
}
/* mprace_why's text; who: the host's LAN name. */
static inline int race_off(const char *why, char *who, size_t size){
    static const char closed[] = " closed the game";
    size_t n = strlen(why), e = sizeof closed - 1;
    who[0] = 0;
    if (n > e && !strcmp(why + n - e, closed)){ snprintf(who, size, "%.*s", (int)(n - e), why); return RACE_OFF_HOST; }
    if (!strcmp(why, "the others left the race")) return RACE_OFF_OTHERS;
    if (!strcmp(why, "the connection to the host's game was lost")) return RACE_OFF_LOST;
    if (!strcmp(why, "the server's LAN lobby did not answer") || !strcmp(why, "the host's LAN server did not answer") ||
        !strcmp(why, "the host's game did not answer")) return RACE_OFF_SERVER;
    if (!strcmp(why, "nobody came into the game")) return RACE_OFF_NOBODY;
    return RACE_OFF_NONE;
}
#endif
