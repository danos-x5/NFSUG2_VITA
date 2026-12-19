/* Whether another player's race lobby is there for us, and why not: th0mk's host's checks of a JOIN. One rule for the
 * menu, map, spots and joins. C and C++. */
#ifndef ROAM_LOBBYRULE_H
#define ROAM_LOBBYRULE_H
#include "roam_core.h"

enum { LR_OK, LR_HIDDEN, LR_STARTED, LR_FULL, LR_STAGE, LR_GONE, LR_LEFT };

typedef struct {
    int state, n, max;          /* RC_LS_*; players, places */
    int priv, mate;             /* Friends & crew only; its host is our friend or crew-mate */
    int staged, career;         /* keeps out players past its host's stage; its race counts in its host's career */
    int hstage, rstage, ours;   /* its host's stage (0 not said), its race's, our career's */
} LobbyFacts;

/* Its host's stage cap; 0 none. */
static inline int lr_cap(const LobbyFacts *f){
    return !(f->staged || f->career) ? 0 : f->hstage ? f->hstage : f->rstage;
}
/* A stranger's Friends & crew only lobby: none of ours. */
static inline int lr_hidden(const LobbyFacts *f){ return f->priv && !f->mate; }
/* LR_OK: we may join it, else why not. */
static inline int lr_why(const LobbyFacts *f){
    int cap = lr_cap(f);
    if (lr_hidden(f)) return LR_HIDDEN;
    if (f->state != RC_LS_OPEN) return LR_STARTED;
    if (f->n >= f->max) return LR_FULL;
    return cap && f->ours > cap && !f->mate ? LR_STAGE : LR_OK;
}
/* The host's LEAVE read as the likeliest LR_* reason. */
static inline int lr_answer(int arg, const LobbyFacts *f){
    int cap = lr_cap(f);
    if (arg == RC_LL_STARTED) return LR_STARTED;
    if (arg == RC_LL_GONE) return LR_GONE;
    if (arg != RC_LL_FULL) return LR_LEFT;
    if (f->state != RC_LS_OPEN) return LR_STARTED;
    if (f->n >= f->max) return LR_FULL;
    if (f->priv) return LR_HIDDEN;
    return cap && f->ours > cap ? LR_STAGE : LR_FULL;
}
/* The join's reason word (xyzapi.h joinReason); 0 for LR_OK. */
static inline const char *lr_word(int why){
    static const char *const w[] = { 0, "friends", "started", "full", "stage", "gone", "left" };
    return why >= 0 && why <= LR_LEFT ? w[why] : 0;
}

#endif
