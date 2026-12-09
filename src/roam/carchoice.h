/* Online free roam's distance choice (free_roam_choice distance): which linked players get the 7 cars shown and the
 * 3 loaded ahead. Pure: no globals. */
#ifndef CARCHOICE_H
#define CARCHOICE_H
#include <stdint.h>
#include <string.h>

#define CC_SHOWN_MAX    16
#define CC_AHEAD_MAX    8
#define CC_CANDS        256
#define CC_LOAD_WAIT_US 15000000      /* a member not drawn this long loses its protection */
enum { CC_OFF, CC_ROAM, CC_PAUSED };  /* status: not in free roam, in it, paused there (long enough to count) */
enum { CC_W_NONE, CC_W_AHEAD, CC_W_SHOWN };
enum { CC_BETWEEN, CC_MOVING, CC_STILL };   /* a motion state: 1-5 m/s, moving, stationary */

typedef struct {
    float   z_cut, z_keep;            /* m; 0 z_cut: off */
    float   max_m;
    float   moving, moving_off;       /* m/s: moving above, ours until under moving_off */
    float   still_mps;
    int     discrepancy;              /* stationary players rank last while we move */
    int     discrepancy_still;        /* and moving ones while we stand */
    int64_t still_us, min_shown_us;
    float   swap_m, hold_m;           /* hold: a drawn member this near is never swapped; 0 off */
    float   have_k;                   /* ahead: a car in memory counts this part of its distance; 1 off */
    int     outrun_first, paused_last;
    int     shown, ahead;             /* places */
    int     fill;                     /* ready cars not chosen fill free places (cc_fill) */
} CCRules;

typedef struct {
    uint32_t id, look;
    float    d, dz, speed;            /* m, m (0 not known), m/s */
    uint8_t  status;                  /* CC_OFF, CC_ROAM, CC_PAUSED */
    uint8_t  linked;                  /* linked, its place and record known */
    uint8_t  must;                    /* our outrun's player */
    uint8_t  pinned;                  /* its car is held through a lapse: it keeps its place */
    uint8_t  drawn;                   /* its car is drawn now */
    uint8_t  have;                    /* its car is in memory (a slot or a kept car) */
    uint8_t  ready;                   /* its car is loaded and could be drawn now */
    uint8_t  fill;                    /* out (cc_fill): drawn as a filler */
    uint8_t  want;                    /* out: CC_W_* */
    uint8_t  motion;                  /* out: CC_BETWEEN, CC_MOVING, CC_STILL */
    int64_t  slow;                    /* in and out: slower than still_mps since, 0 not */
} CCCand;

typedef struct { uint32_t id, look; int64_t since, drawn; } CCMember;   /* since: joined; drawn: first drawn, 0 not yet */
typedef struct {
    CCMember shown[CC_SHOWN_MAX];
    CCMember ahead[CC_AHEAD_MAX];
    int      n_shown, n_ahead;
    int      motion;                  /* ours: CC_* */
    int64_t  slow;                    /* we are slower than still_mps since, 0 not */
} CCState;

/* Slow long enough to be stationary; updates *slow. */
static int cc_slow(const CCRules *r, float speed, int64_t *slow, int64_t now){
    if (speed >= r->still_mps){ *slow = 0; return 0; }
    if (!*slow) *slow = now;
    return now - *slow >= r->still_us;
}
/* A player's motion state; updates c->slow. */
static int cc_motion(const CCRules *r, CCCand *c, int64_t now){
    return cc_slow(r, c->speed, &c->slow, now) ? CC_STILL : c->speed > r->moving ? CC_MOVING : CC_BETWEEN;
}
/* Our motion state after this frame: moving keeps until moving_off. */
static int cc_ours(const CCRules *r, CCState *s, float speed, int64_t now){
    int still = cc_slow(r, speed, &s->slow, now);
    if (s->motion == CC_MOVING ? speed >= r->moving_off : speed > r->moving) return CC_MOVING;
    return still ? CC_STILL : CC_BETWEEN;
}
/* Its motion state is the opposite of ours; still: also while we stand. */
static int cc_discrepant(int ours, int theirs, int still){
    return (ours == CC_MOVING && theirs == CC_STILL) || (still && ours == CC_STILL && theirs == CC_MOVING);
}
static int cc_find(const CCMember *m, int n, const CCCand *c){
    for (int i = 0; i < n; i++) if (m[i].id == c->id && m[i].look == c->look) return i;
    return -1;
}
static int cc_low(const CCRules *r, const CCCand *c, int ours){
    return (r->paused_last && c->status == CC_PAUSED) || (r->discrepancy && cc_discrepant(ours, c->motion, r->discrepancy_still));
}
static int cc_listed(const CCRules *r, const CCCand *c, int member){
    float dz = c->dz < 0.f ? -c->dz : c->dz, cut = member && r->z_keep > r->z_cut ? r->z_keep : r->z_cut;
    if (!c->linked || (c->status != CC_ROAM && c->status != CC_PAUSED)) return 0;
    return c->d < r->max_m && (r->z_cut <= 0.f || dz <= cut);
}
/* List order by key k: a before b. */
static int cc_before(const CCCand *c, const float *k, const uint8_t *grp, int a, int b){
    if (grp[a] != grp[b]) return grp[a] < grp[b];
    if (k[a] != k[b]) return k[a] < k[b];
    return c[a].id < c[b].id;
}
static int cc_protected(const CCRules *r, const CCMember *m, int64_t now){
    if (r->min_shown_us <= 0) return 0;
    if (!m->drawn) return now - m->since < CC_LOAD_WAIT_US;
    return now - m->drawn < r->min_shown_us;
}
/* Member w may give way to candidate b. */
static int cc_gives_way(const CCRules *r, const float *k, const uint8_t *grp, int w, int b){
    if (grp[w] > grp[b]) return 1;
    return grp[w] == grp[b] && k[w] > k[b] && k[w] - k[b] >= r->swap_m;
}
/* Who gives way to b: discrepant first, then farthest; -1 none. */
static int cc_out(const CCRules *r, const CCCand *c, const float *k, const uint8_t *grp, const int *at, const CCMember *m, int nm,
                  int b, int show, int64_t now){
    int best = -1;
    for (int j = 0; j < nm; j++){
        int w = at[j];
        if (c[w].must || c[w].pinned) continue;
        if (show && (cc_protected(r, &m[j], now) || (r->hold_m > 0.f && c[w].drawn && c[w].d < r->hold_m))) continue;
        if (!cc_gives_way(r, k, grp, w, b)) continue;
        if (best < 0 || grp[w] > grp[at[best]] || (grp[w] == grp[at[best]] && k[w] > k[at[best]])) best = j;
    }
    return best;
}
static void cc_drop(CCMember *m, int *at, int *n, int j){
    m[j] = m[*n - 1]; at[j] = at[*n - 1]; (*n)--;
}
static void cc_add(CCMember *m, int *at, int *n, const CCCand *c, int i, int64_t now){
    m[*n].id = c[i].id; m[*n].look = c[i].look; m[*n].since = now; m[*n].drawn = 0; at[*n] = i; (*n)++;
}
/* The worst member to leave for room: not must or pinned. */
static int cc_worst(const CCCand *c, const float *k, const uint8_t *grp, const int *at, int n){
    int w = -1;
    for (int j = 0; j < n; j++){
        if (c[at[j]].must || c[at[j]].pinned) continue;
        if (w < 0 || cc_before(c, k, grp, at[w], at[j])) w = j;
    }
    return w;
}
/* Fills and swaps one set (shown or ahead) from the list. */
static void cc_set(const CCRules *r, const CCCand *c, const float *k, const uint8_t *grp, const int *list, int nl,
                   const uint8_t *taken, CCMember *m, int *at, int *n, int most, int show, int64_t now){
    uint8_t in[CC_CANDS] = { 0 };
    for (int j = 0; j < *n; j++) if (at[j] >= 0) in[at[j]] = 1;
    for (int q = 0; q < nl && *n < most; q++){
        int i = list[q];
        if (!in[i] && !taken[i]){ cc_add(m, at, n, c, i, now); in[i] = 1; }
    }
    for (int q = 0; q < nl; q++){
        int b = list[q];
        if (in[b] || taken[b]) continue;
        int j = cc_out(r, c, k, grp, at, m, *n, b, show, now);
        if (j < 0) break;
        in[at[j]] = 0;
        cc_drop(m, at, n, j);
        cc_add(m, at, n, c, b, now);
        in[b] = 1;
    }
}
/* One frame of the choice: s in (the last frame's) and out. */
static void cc_choose(const CCRules *r, CCCand *c, int n, CCState *s, float our_speed, int64_t now){
    uint8_t grp[CC_CANDS], ok[CC_CANDS], taken[CC_CANDS] = { 0 };
    float dk[CC_CANDS], ak[CC_CANDS];
    int list[CC_CANDS], nl = 0, at[CC_SHOWN_MAX], aat[CC_AHEAD_MAX], ns = 0, na = 0, must = -1;
    int most = r->shown < CC_SHOWN_MAX ? r->shown : CC_SHOWN_MAX, amost = r->ahead < CC_AHEAD_MAX ? r->ahead : CC_AHEAD_MAX;
    CCMember sm[CC_SHOWN_MAX], am[CC_AHEAD_MAX];
    if (n > CC_CANDS) n = CC_CANDS;
    if (most < 0) most = 0;
    if (amost < 0) amost = 0;
    s->motion = cc_ours(r, s, our_speed, now);
    for (int i = 0; i < n; i++){
        int was = cc_find(s->shown, s->n_shown, &c[i]) >= 0;
        c[i].motion = (uint8_t)cc_motion(r, &c[i], now);
        c[i].want = CC_W_NONE;
        dk[i] = c[i].d;
        ak[i] = c[i].have && r->have_k > 0.f ? c[i].d * r->have_k : c[i].d;
        if (!r->outrun_first) c[i].must = 0;
        grp[i] = (uint8_t)cc_low(r, &c[i], s->motion);
        ok[i] = (uint8_t)cc_listed(r, &c[i], was);
        if (c[i].must && c[i].linked && must < 0) must = i;
        else c[i].must = 0;
        if (ok[i] && !c[i].must && !c[i].pinned){
            int q = nl++;
            for (; q > 0 && cc_before(c, dk, grp, i, list[q - 1]); q--) list[q] = list[q - 1];
            list[q] = i;
        }
    }
    for (int j = 0; j < s->n_shown; j++){
        int i = -1;
        for (int k = 0; k < n && i < 0; k++) if (c[k].id == s->shown[j].id && c[k].look == s->shown[j].look) i = k;
        if (i < 0 || !(ok[i] || c[i].must || c[i].pinned) || taken[i]) continue;
        sm[ns] = s->shown[j]; at[ns++] = i; taken[i] = 1;
    }
    for (int i = 0; i < n; i++)
        if (c[i].pinned && !taken[i] && ns < CC_SHOWN_MAX){ cc_add(sm, at, &ns, c, i, now); sm[ns - 1].drawn = now; taken[i] = 1; }
    if (must >= 0 && !taken[must]){
        if (ns >= most){ int w = cc_worst(c, dk, grp, at, ns); if (w >= 0){ taken[at[w]] = 0; cc_drop(sm, at, &ns, w); } }
        if (ns < CC_SHOWN_MAX){ cc_add(sm, at, &ns, c, must, now); taken[must] = 1; }
    }
    while (ns > most){
        int w = cc_worst(c, dk, grp, at, ns);
        if (w < 0) break;
        taken[at[w]] = 0; cc_drop(sm, at, &ns, w);
    }
    {
        uint8_t none[CC_CANDS] = { 0 };
        cc_set(r, c, dk, grp, list, nl, none, sm, at, &ns, most, 1, now);
    }
    for (int j = 0; j < ns; j++){ c[at[j]].want = CC_W_SHOWN; taken[at[j]] = 1; }
    {
        int alist[CC_CANDS], nal = 0;
        for (int q = 0; q < nl; q++){
            int i = list[q];
            if (taken[i] || (r->paused_last && c[i].status == CC_PAUSED)) continue;
            int p = nal++;
            for (; p > 0 && cc_before(c, ak, grp, i, alist[p - 1]); p--) alist[p] = alist[p - 1];
            alist[p] = i;
        }
        for (int j = 0; j < s->n_ahead && na < amost; j++){
            for (int q = 0; q < nal; q++){
                int i = alist[q];
                if (c[i].id != s->ahead[j].id || c[i].look != s->ahead[j].look) continue;
                am[na] = s->ahead[j]; aat[na++] = i;
                break;
            }
        }
        cc_set(r, c, ak, grp, alist, nal, taken, am, aat, &na, amost, 0, now);
        for (int j = 0; j < na; j++) c[aat[j]].want = CC_W_AHEAD;
    }
    memcpy(s->shown, sm, (size_t)ns * sizeof *sm); s->n_shown = ns;
    memcpy(s->ahead, am, (size_t)na * sizeof *am); s->n_ahead = na;
}
/* Ready cars not chosen fill free shown places, nearest first. */
static int cc_fill(const CCRules *r, CCCand *c, int n){
    int places = r->shown, list[CC_CANDS], nl = 0;
    if (n > CC_CANDS) n = CC_CANDS;
    for (int i = 0; i < n; i++){ c[i].fill = 0; places -= c[i].want == CC_W_SHOWN && c[i].ready; }
    if (!r->fill || places <= 0) return 0;
    for (int i = 0; i < n; i++){
        if (c[i].want == CC_W_SHOWN || !c[i].ready || c[i].pinned || !cc_listed(r, &c[i], c[i].drawn)) continue;
        int q = nl++;
        for (; q > 0 && (c[i].d < c[list[q - 1]].d || (c[i].d == c[list[q - 1]].d && c[i].id < c[list[q - 1]].id)); q--) list[q] = list[q - 1];
        list[q] = i;
    }
    if (nl > places) nl = places;
    for (int q = 0; q < nl; q++) c[list[q]].fill = 1;
    return nl;
}
/* Stamps a member's first drawn time. */
static void cc_drawn(CCState *s, uint32_t id, uint32_t look, int64_t now){
    for (int j = 0; j < s->n_shown; j++)
        if (s->shown[j].id == id && s->shown[j].look == look && !s->shown[j].drawn) s->shown[j].drawn = now;
}
#endif
