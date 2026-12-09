/* Online free roam's other cars: when a step of a load may run, which are shown, which slot is taken. */
#ifndef CARLOAD_H
#define CARLOAD_H
#include <stdint.h>

/* A load's steps: a frame runs them while its car work is under the slice. */
/* CL_PAINT: handed to the paint worker; CL_PAINT_HERE: painted on the game thread; CL_PAINT_PUT: its textures put. */
enum { CL_PACK, CL_SKIN, CL_FIRST, CL_MAKE, CL_BUILD, CL_ASK, CL_READ, CL_PAINT, CL_PAINTED, CL_PUT, CL_PURGE, CL_PAINT_HERE, CL_PAINT_PUT,
       CL_KINDS };
#define CL_GIVE_UP_US   120000000     /* a car this long under way: given up, tried again */
#define CL_GAP_US       3000000       /* from a load's end to the next one's that takes a slot from another car */
#define CL_SLICE_US     5000          /* a frame's car work begins only while what ran of it is under this (free_roam_slice_ms) */
#define CL_OPEN_US      2000000       /* a car's files opening: its load waits this long at most */
enum { CL_FR_NONE, CL_FR_IN, CL_FR_PAST, CL_FRS };    /* frames: no car work, all of it within the slice, past it */
typedef struct {
    int64_t target;                   /* a frame's time */
    int64_t slice;
    int64_t spent;                    /* this frame's car work so far (measured) */
    int64_t since;                    /* work waits for a frame since, 0 none */
    int64_t ended;                    /* the last load, 0 none yet */
    int     loading;
    uint32_t ran;                     /* this frame's pieces of car work: steps and reads' ends */
    uint8_t  out;                     /* this frame's slice was used up with work left */
    /* statistics */
    uint32_t n[CL_KINDS];
    int64_t  sum[CL_KINDS], max[CL_KINDS], waited;
    uint32_t n_past;                  /* steps that ran past the slice's end */
    uint32_t fr_n[CL_FRS], fr_over[CL_FRS];
    int64_t  fr_over_us[CL_FRS], fr_over_max[CL_FRS];
    uint32_t sl_out, sl_ran_most;     /* frames the slice was used up with work left; most pieces in a frame */
    uint64_t sl_ran;                  /* pieces in all */
    int64_t  sl_max;                  /* the most car work of a frame */
} CLBudget;

/* A frame begins; the last took interval. */
static void cl_frame(CLBudget *b, int64_t interval){
    if (interval > 0){
        int f = !b->spent && !b->ran ? CL_FR_NONE : b->spent <= b->slice ? CL_FR_IN : CL_FR_PAST;
        int64_t over = interval - b->target;
        b->fr_n[f]++;
        if (over > 0){ b->fr_over[f]++; b->fr_over_us[f] += over; if (over > b->fr_over_max[f]) b->fr_over_max[f] = over; }
    }
    b->sl_out += b->out; b->sl_ran += b->ran;
    if (b->ran > b->sl_ran_most) b->sl_ran_most = b->ran;
    if (b->spent > b->sl_max) b->sl_max = b->spent;
    b->spent = 0; b->ran = 0; b->out = 0;
}
/* A load is under way, or none: a gap begins. */
static void cl_load(CLBudget *b, int loading, int64_t now){
    if (b->loading && !loading){ b->ended = now; b->since = 0; }
    b->loading = loading;
}
static int cl_gap(const CLBudget *b, int64_t now){ return b->ended && now - b->ended < CL_GAP_US; }
/* This frame's car work so far is under the slice. */
static int cl_open(const CLBudget *b){ return b->spent < b->slice; }
/* More car work may begin now; else it waits for the next frame. */
static int cl_may(CLBudget *b, int64_t now){
    if (cl_open(b)) return 1;
    b->out = 1;
    if (!b->since) b->since = now;
    return 0;
}
/* Car work of us ran; piece: a step or a read's end. */
static void cl_spent(CLBudget *b, int64_t us, int piece){ b->spent += us; b->ran += piece != 0; }
static void cl_count(CLBudget *b, int k, int64_t us){ b->n[k]++; b->sum[k] += us; if (us > b->max[k]) b->max[k] = us; }
/* Step k ran for us; 1: past the slice's end. */
static int cl_did(CLBudget *b, int k, int64_t us, int64_t now){
    int past = b->spent + us > b->slice;
    if (b->since && now - b->since > b->waited) b->waited = now - b->since;
    b->since = 0;
    b->n_past += past;
    cl_spent(b, us, 1);
    cl_count(b, k, us);
    return past;
}

enum { CL_RD_GEOMETRY, CL_RD_TEXTURES, CL_RD_VINYLS, CL_RD_OTHER, CL_RD_KINDS };   /* a car read's kind */

#define CL_HOLD_US      15000000      /* a car shown stays this long, then until another is well nearer: */
#define CL_KEEP         0.6f          /* (th0mk's: another one at this part of its distance */
#define CL_KEEP_M       50.f          /* ...and this much nearer) */
typedef struct { int can, shown; float rank; int64_t since; } CLCar;
/* Which of the cars that could be shown are. */
static void cl_pick(CLCar *c, int n, int most, int64_t now){
    int worst, best, m = 0;
    uint8_t in[64] = { 0 };
    if (n > 64) n = 64;
    for (int i = 0; i < n; i++){ in[i] = c[i].can && c[i].shown; m += in[i]; }
    for (; m != most; m += m < most ? 1 : -1){
        int k = -1, over = m > most;
        for (int i = 0; i < n; i++)
            if (c[i].can && in[i] == over && (k < 0 || (over ? c[i].rank > c[k].rank : c[i].rank < c[k].rank))) k = i;
        if (k < 0) break;
        in[k] = !over;
    }
    worst = best = -1;
    for (int i = 0; i < n; i++){
        if (!c[i].can) continue;
        if (!in[i]){ if (best < 0 || c[i].rank < c[best].rank) best = i; }
        else if ((!c[i].shown || now - c[i].since >= CL_HOLD_US) && (worst < 0 || c[i].rank > c[worst].rank)) worst = i;
    }
    if (best >= 0 && worst >= 0 && c[best].rank < c[worst].rank * CL_KEEP && c[worst].rank - c[best].rank > CL_KEEP_M){
        in[worst] = 0; in[best] = 1;
    }
    for (int i = 0; i < n; i++){
        if (in[i] && !c[i].shown) c[i].since = now;
        c[i].shown = in[i];
    }
}

/* Which linked players get cars: the nearest to be shown, the next ones loaded ahead, both with hysteresis. */
#define CL_SHOW_US      4000000       /* a player chosen to be shown stays chosen this long at least, */
#define CL_SWAP         0.75f         /* then until another is under this part of its distance */
#define CL_SWAP_M       25.f          /* ...and this much nearer, */
#define CL_LEAVE_M      220.f         /* or at once past this, for any nearer */
#define CL_HOLD_M       50.f          /* a car drawn this near never gives way (free_roam_hold_m) */
#define CL_AHEAD_M      450.f
#define CL_COMING_S     3.f           /* a player coming our way counts as where it is this soon */
#define CL_HAVE         0.75f         /* a car in memory: this part of its distance, for ahead */
#define CL_CANDS        256
enum { CL_W_NONE, CL_W_AHEAD, CL_W_SHOWN };
typedef struct {
    int     can;                      /* linked, in free roam, its place and record known */
    int     near;                     /* ...near enough to be drawn */
    int     must;                     /* our outrun's player */
    int     have;                     /* its car is in memory */
    int     drawn;                    /* its car is built and drawn */
    int     paused;                   /* its game paused this long (CL_PAUSED_US) */
    float   d, closing;               /* m; m/s towards us */
    float   dz;                       /* its height less ours (m); 0 not known */
    int     want;                     /* in and out: CL_W_* */
    int64_t since;                    /* in and out: chosen to be shown since */
} CLCand;
/* The choice's rules: the hold (m), a height gap's weight and cut-off past slack and grade (m), paused last. */
#define CL_LEVEL_SLACK  5.f
#define CL_LEVEL_GRADE  0.2f
#define CL_PAUSED_US    2000000       /* paused this long: ranked last */
#define CL_OFF_LEVEL    100000.f
#define CL_LAST         1000000.f
typedef struct { float hold, level_k, level_m; int paused_last; } CLRules;
/* Its distance, height weighed; *off: past the cut-off. */
static float cl_level(const CLCand *c, const CLRules *r, int *off){
    float v = c->dz < 0.f ? -c->dz : c->dz, over = v - CL_LEVEL_SLACK - CL_LEVEL_GRADE * c->d;
    *off = r->level_m > 0.f && over > r->level_m;
    return over > 0.f && r->level_k > 0.f ? c->d + r->level_k * over : c->d;
}
static float cl_key_by(const CLCand *c, const CLRules *r){
    int off;
    float d = cl_level(c, r, &off), k = c->closing > 0.f ? d - CL_COMING_S * c->closing : d;
    if (c->must) return -1.f;
    if (k < 0.f) k = 0.f;
    return k + (off ? CL_OFF_LEVEL : 0.f) + (r->paused_last && c->paused ? CL_LAST : 0.f);
}
static float cl_key(const CLCand *c){ CLRules r = { 0.f, 0.f, 0.f, 0 }; return cl_key_by(c, &r); }
/* The one of the set that gives way to b, the farthest that may; -1 none. */
static int cl_out(const CLCand *c, const float *key, const uint8_t *in, int n, int b, int show, int64_t now, const CLRules *r){
    int w = -1;
    for (int i = 0; i < n; i++){
        int last = r->paused_last && c[i].paused && !c[b].paused, off;
        if (!in[i] || c[i].must || (show && !last && c[i].drawn && cl_level(&c[i], r, &off) < r->hold)) continue;
        int may = last ? key[b] < key[i]
                : show && c[i].d > CL_LEAVE_M ? key[b] < key[i]
                : (!show || now - c[i].since >= CL_SHOW_US) && key[b] < key[i] * CL_SWAP && key[i] - key[b] > CL_SWAP_M;
        if (may && (w < 0 || key[i] > key[w])) w = i;
    }
    return w;
}
/* The nearest not in the set that may join it; -1 none. */
static int cl_best(const float *key, const uint8_t *in, const uint8_t *ok, int n){
    int b = -1;
    for (int i = 0; i < n; i++) if (ok[i] && !in[i] && (b < 0 || key[i] < key[b])) b = i;
    return b;
}
static void cl_fill(CLCand *c, const float *key, uint8_t *in, const uint8_t *ok, int n, int most, int show, int64_t now, const CLRules *r){
    int m = 0;
    for (int i = 0; i < n; i++) m += in[i];
    for (; m > most; m--){
        int w = -1;
        for (int i = 0; i < n; i++) if (in[i] && (w < 0 || key[i] > key[w])) w = i;
        in[w] = 0;
    }
    for (int b; m < most && (b = cl_best(key, in, ok, n)) >= 0; m++){ in[b] = 1; if (show) c[b].since = now; }
    for (int q = 0; q < most; q++){
        int b = cl_best(key, in, ok, n), w = b < 0 ? -1 : cl_out(c, key, in, n, b, show, now, r);
        if (w < 0) break;
        in[w] = 0; in[b] = 1;
        if (show) c[b].since = now;
    }
}
/* Of n candidates: shown, ahead, by the rules. */
static void cl_choose_by(CLCand *c, int n, int shown, int ahead, const CLRules *r, int64_t now){
    float key[CL_CANDS], ak[CL_CANDS];
    uint8_t in[CL_CANDS], ok[CL_CANDS], ah[CL_CANDS], aok[CL_CANDS];
    CLRules none = { 0.f, 0.f, 0.f, 0 };
    if (n > CL_CANDS) n = CL_CANDS;
    for (int i = 0; i < n; i++){
        key[i] = cl_key_by(&c[i], r);
        ok[i] = c[i].can && (c[i].near || c[i].must);
        in[i] = ok[i] && (c[i].want == CL_W_SHOWN || c[i].must);
        if (in[i] && c[i].want != CL_W_SHOWN) c[i].since = now;
    }
    cl_fill(c, key, in, ok, n, shown, 1, now, r);
    for (int i = 0; i < n; i++){
        ak[i] = c[i].have ? key[i] * CL_HAVE : key[i];
        aok[i] = !in[i] && c[i].can && c[i].d < CL_AHEAD_M && !(r->paused_last && c[i].paused);
        ah[i] = aok[i] && c[i].want != CL_W_NONE;
    }
    none.paused_last = r->paused_last;
    cl_fill(c, ak, ah, aok, n, ahead, 0, now, &none);
    for (int i = 0; i < n; i++) c[i].want = in[i] ? CL_W_SHOWN : ah[i] ? CL_W_AHEAD : CL_W_NONE;
}
/* Of n candidates: shown, ahead; hold m, 0 off. */
static void cl_choose(CLCand *c, int n, int shown, int ahead, float hold, int64_t now){
    CLRules r = { hold, 0.f, 0.f, 0 };
    cl_choose_by(c, n, shown, ahead, &r, now);
}

/* A drawn car whose link lapses stands: its grace, then while the hub's map has a player at its place (keyed). */
#define CL_LAPSE_SLOW     3.f         /* m/s: a car faster than this is not held */
#define CL_LAPSE_NEAR_M   150.f       /* ...nor one farther from ours */
#define CL_LAPSE_MATCH_M  1.5f        /* a map entry this near is its player's, */
#define CL_LAPSE_ALONE_M  3.f         /* ...when no other is this near */
#define CL_LAPSE_MOVED_M  8.f         /* its map entry this far from where it stands: its player drove off */
#define CL_LAPSE_SEEN_US  3000000     /* its map entry not seen this long: its place is empty */
#define CL_LAPSE_MAX_US   300000000
enum { CL_LAPSE_NO, CL_LAPSE_HOLD, CL_LAPSE_FAST, CL_LAPSE_MOVED, CL_LAPSE_EMPTY, CL_LAPSE_LONG, CL_LAPSE_KINDS };
typedef struct { int64_t since, seen; int key; uint8_t fast; } CLLapse;
typedef struct { uint16_t key; float x, y, z; uint8_t has_z; } CLSpot;
/* One frame of a lapse; spots: the hub's players now. */
static int cl_lapse_step(CLLapse *g, const float at[2], float speed, const CLSpot *s, int n, uint8_t *taken, int64_t now, int64_t grace){
    if (!g->since){ g->since = now; g->seen = 0; g->key = -1; g->fast = speed > CL_LAPSE_SLOW; }
    if (g->fast || grace <= 0) return CL_LAPSE_FAST;
    int best = -1, near = 0; float bd = 0.f;
    for (int i = 0; i < n; i++){
        float dx = s[i].x - at[0], dy = s[i].y - at[1], d = dx * dx + dy * dy;
        near += d <= CL_LAPSE_ALONE_M * CL_LAPSE_ALONE_M;
        if (g->key >= 0 ? s[i].key != (uint16_t)g->key : taken[i] || d > CL_LAPSE_MATCH_M * CL_LAPSE_MATCH_M) continue;
        if (best < 0 || d < bd){ best = i; bd = d; }
    }
    if (g->key < 0 && near > 1) best = -1;
    if (best >= 0){
        if (bd > CL_LAPSE_MOVED_M * CL_LAPSE_MOVED_M) return CL_LAPSE_MOVED;
        g->key = s[best].key; g->seen = now; taken[best] = 1;
    }
    if (now - g->since < grace) return CL_LAPSE_HOLD;
    if (now - g->since > CL_LAPSE_MAX_US) return CL_LAPSE_LONG;
    return g->seen && now - g->seen < CL_LAPSE_SEEN_US ? CL_LAPSE_HOLD : CL_LAPSE_EMPTY;
}

/* A load whose player's link drops goes on while the hub's map has its player (keyed) in range, for a while. */
#define CL_HOLD_MATCH_S   0.25f       /* a moving player's match: this many seconds of its speed wider */
#define CL_HOLD_AHEAD_US  2000000     /* its last place moved on at its velocity this long at most */
enum { CL_HOLD_ON, CL_HOLD_GONE, CL_HOLD_FAR, CL_HOLD_LONG, CL_HOLD_KINDS };
typedef struct { int64_t since, seen, at_t; float at[2], v[2]; int key; } CLHold;
/* Its player last known at at, velocity v, now. */
static void cl_hold_begin(CLHold *g, const float at[2], const float v[2], int64_t now){
    g->since = g->at_t = now; g->seen = 0; g->key = -1;
    g->at[0] = at[0]; g->at[1] = at[1]; g->v[0] = v[0]; g->v[1] = v[1];
}
/* One frame of a held load; z_m 0: no height cut. */
static int cl_hold_step(CLHold *g, const float us[3], const CLSpot *s, int n, uint8_t *taken, int64_t now, int64_t most, float max_m, float z_m){
    if (now - g->since >= most) return CL_HOLD_LONG;
    if (g->key < 0){
        int64_t t = now - g->at_t;
        float dt = (float)(t < 0 ? 0 : t > CL_HOLD_AHEAD_US ? CL_HOLD_AHEAD_US : t) * 1e-6f;
        float px = g->at[0] + g->v[0] * dt, py = g->at[1] + g->v[1] * dt;
        float r = CL_LAPSE_MATCH_M + CL_HOLD_MATCH_S * ((g->v[0] < 0.f ? -g->v[0] : g->v[0]) + (g->v[1] < 0.f ? -g->v[1] : g->v[1]));
        int best = -1, near = 0; float bd = 0.f;
        for (int i = 0; i < n; i++){
            float dx = s[i].x - px, dy = s[i].y - py, d = dx * dx + dy * dy;
            near += d <= 4.f * r * r;
            if (!taken[i] && d <= r * r && (best < 0 || d < bd)){ best = i; bd = d; }
        }
        if (best >= 0 && near == 1) g->key = s[best].key;
    }
    for (int i = 0; i < n && g->key >= 0; i++){
        if (s[i].key != (uint16_t)g->key) continue;
        float dx = s[i].x - us[0], dy = s[i].y - us[1], dz = s[i].z - us[2];
        g->seen = now; taken[i] = 1;
        if (dx * dx + dy * dy >= max_m * max_m || (s[i].has_z && z_m > 0.f && (dz < 0.f ? -dz : dz) > z_m)) return CL_HOLD_FAR;
        break;
    }
    return now - (g->seen ? g->seen : g->since) < CL_LAPSE_SEEN_US ? CL_HOLD_ON : CL_HOLD_GONE;
}

/* Kept cars: built, hidden, no longer anyone's, for their players' return. */
#define CL_KEEP_MPS     5.f           /* a kept car counts this much farther for each second gone */
enum { CL_STAYS, CL_TOO_LONG, CL_TOO_FAR, CL_OTHER_LOOK, CL_NO_ROOM };
typedef struct {
    int     kept;
    int     back;                     /* its player is here again, its look the same */
    int     other;                    /* ...with another look */
    float   d;                        /* its player's distance (m), as near as known */
    int64_t gone;                     /* since its player went (us) */
    int     short_mem;                /* texture memory is short: kept cars go */
} CLKeep;
/* Whether a kept car goes now, and why. */
static int cl_keep_over(const CLKeep *k, int64_t keep_us, float keep_m){
    if (!k->kept || k->back) return CL_STAYS;
    return k->other ? CL_OTHER_LOOK : k->gone > keep_us ? CL_TOO_LONG : k->d > keep_m ? CL_TOO_FAR
         : k->short_mem ? CL_NO_ROOM : CL_STAYS;
}

/* Memory for one more car's load (KB): texture room (video and main memory), guest memory, its largest block, the
 * runtime area's largest block (lock buffers). Shown, then ahead or kept. */
#define CL_TEX_SHOW_KB      (6u * 1024u)
#define CL_TEX_AHEAD_KB     (16u * 1024u)
#define CL_GUEST_SHOW_KB    (3u * 1024u)
#define CL_GUEST_AHEAD_KB   (6u * 1024u)
#define CL_BLOCK_SHOW_KB    1024u
#define CL_BLOCK_AHEAD_KB   (2u * 1024u)
#define CL_RUNTIME_KB       1536u
enum { CL_ROOM_OK, CL_ROOM_TEX, CL_ROOM_GUEST, CL_ROOM_RUNTIME };
typedef struct { uint32_t tex, cdram, guest, block, runtime_block; } CLRoom;    /* KB */
/* Whether a load fits (ahead: one loaded ahead or kept). */
static int cl_room(const CLRoom *r, int ahead){
    if (r->tex < (ahead ? CL_TEX_AHEAD_KB : CL_TEX_SHOW_KB)) return CL_ROOM_TEX;
    if (r->guest < (ahead ? CL_GUEST_AHEAD_KB : CL_GUEST_SHOW_KB) || r->block < (ahead ? CL_BLOCK_AHEAD_KB : CL_BLOCK_SHOW_KB))
        return CL_ROOM_GUEST;
    if (r->runtime_block < CL_RUNTIME_KB) return CL_ROOM_RUNTIME;
    return CL_ROOM_OK;
}
/* Its order among kept cars: the lowest goes first. */
static int64_t cl_keep_key(const CLKeep *k, int64_t keep_us, float keep_m){
    if (k->back) return INT64_MAX / 2;
    float v = k->d + CL_KEEP_MPS * (float)(k->gone / 1000000);
    return (cl_keep_over(k, keep_us, keep_m) ? -((int64_t)1 << 40) : 0) - (int64_t)(v * 1000.f);
}
/* The kept car to go first; -1 none. */
static int cl_keep_first(const CLKeep *k, int n, int64_t keep_us, float keep_m, int back_too){
    int w = -1;
    for (int i = 0; i < n; i++)
        if (k[i].kept && (back_too || !k[i].back) && (w < 0 || cl_keep_key(&k[i], keep_us, keep_m) < cl_keep_key(&k[w], keep_us, keep_m))) w = i;
    return w;
}

enum { CL_FREE, CL_IDLE, CL_GOING, CL_AHEAD, CL_KEPT };   /* in the order they are taken; the last never */
typedef struct { int st, same; int64_t shown; } CLSlot;
/* The slot for a player's car, -1 none. */
static int cl_slot(const CLSlot *s, int n, int needed){
    int k = -1;
    for (int i = 0; i < n; i++) if (s[i].st == CL_IDLE && s[i].same) return i;
    for (int i = 0; i < n; i++) if (s[i].st == CL_FREE) return i;
    for (int want = CL_IDLE; k < 0 && want <= (needed ? CL_AHEAD : CL_IDLE); want++)
        for (int i = 0; i < n; i++)
            if (s[i].st == want && (k < 0 || s[i].shown < s[k].shown)) k = i;
    return k;
}
#endif
