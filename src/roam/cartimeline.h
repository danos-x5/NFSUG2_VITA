/* Online free roam: one car load's timeline (DEV_TOOLS): its steps, its reads, the cars' thread's jobs, and why each
 * frame without a step of it waited. Fixed size per slot. C and C++. */
#ifndef ROAM_CARTIMELINE_H
#define ROAM_CARTIMELINE_H
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The game's read queue (0x57E800): under way (at most 3, ended first to last), then waiting to begin. */
typedef struct {
    uint32_t node, size, name;        /* the read's record, bytes, its file name's hash */
    int8_t   kind, state, car, waiting;   /* CL_RD_*; +0x70 (2 in); a car file's; not begun yet */
} RoamReadNode;
/* A car file's read by the EA file device: kind, bytes, from, to (us). */
typedef struct { int32_t kind; uint32_t bytes; int64_t t0, t1; } RoamDeviceRead;
enum { ROAM_JOB_NONE, ROAM_JOB_QUEUED, ROAM_JOB_RUNNING, ROAM_JOB_DONE };
enum { ROAM_WORK_OTHER, ROAM_WORK_UNPACK, ROAM_WORK_COLOURS, ROAM_WORK_PAINT, ROAM_WORK_RIDE, ROAM_WORK_MERGE, ROAM_WORK_KINDS };
/* A job of the cars' thread: ROAM_JOB_*, its read (unpack), when posted, started, ended (us). */
typedef struct { int32_t state; uint32_t read; int64_t posted, started, ended; } RoamJob;

/* Why a frame of a load ran no step of it. CT_HOLD and CT_LOADER only when nothing else was noted. */
enum {
    CT_NOT_RUN, CT_SLICE, CT_OTHER_CAR, CT_GAP, CT_LOADER_BUSY, CT_STREAM, CT_PACKS, CT_MEMORY,
    CT_OPENING, CT_RIDE_Q, CT_RIDE_RUN, CT_NO_READ, CT_READ_OTHER, CT_READ_IO, CT_UNPACK_Q, CT_UNPACK_RUN,
    CT_PAINT_Q, CT_PAINT_RUN, CT_COLOURS_Q, CT_COLOURS_RUN, CT_LAPSE, CT_HOLD, CT_LOADER, CT_UNKNOWN, CT_WHYS
};
static const char *const CT_WHY_NAME[CT_WHYS] = {
    "not run", "slice used", "other car", "gap", "loader busy", "stream", "packs", "memory",
    "opening", "ride q", "ride run", "no read", "other read", "read io", "unpack q", "unpack run", "paint q",
    "paint run", "colours q", "colours run", "lapse", "call held", "loader", "unknown" };
static inline int ct_queued(int why){ return why == CT_RIDE_Q || why == CT_UNPACK_Q || why == CT_PAINT_Q || why == CT_COLOURS_Q; }
static inline int ct_weak(int why){ return why == CT_HOLD || why == CT_LOADER; }
static inline int ct_waits(int why){ return why == CT_SLICE; }

enum {
    CT_E_SLOT, CT_E_CAR_ASKED, CT_E_CAR_MADE, CT_E_RIDE_ASKED, CT_E_RIDE_RUN, CT_E_RIDE_DONE, CT_E_RIDE_IN, CT_E_OPENED,
    CT_E_LOAD, CT_E_PAINT, CT_E_PAINT_RUN, CT_E_PAINT_DONE, CT_E_PAINT_PUT, CT_E_VINYLS, CT_E_LOADED, CT_E_READY,
    CT_E_SHOWN, CT_EVENTS
};
static const char *const CT_EVENT_NAME[CT_EVENTS] = {
    "slot", "car asked", "car made", "ride asked", "ride run", "ride built", "ride in", "files open", "loading",
    "paint", "paint run", "paint made", "paint put", "vinyls out", "loaded", "ready", "shown" };
enum { CT_BY_NONE, CT_BY_OURS, CT_BY_GAME };
enum { CT_SAMPLE, CT_BEFORE, CT_OURS, CT_GAMES };

#define CT_READS  64
#define CT_STEPS  13                  /* carload.h CL_KINDS at most */
#define CT_PAST   16
#define CT_LINE   480                 /* a line's bytes: the log's 512 less its prefix */
typedef struct {
    uint32_t node, size, name, io_bytes;
    int8_t   kind, by, live, pad;
    int16_t  asked, begun, in, ended;             /* frames from the slot's, -1 not yet */
    int32_t  asked_us, in_us, ended_us, end_us;   /* us from the slot's; its end on the game thread */
    int32_t  io_t0, io_t1;                        /* the file device's read, us from the slot's (io_bytes 0: not seen) */
    int32_t  uq, ur;                              /* its unpack on the cars' thread: queued, ran (us), -1 none */
} CTRead;
typedef struct { int8_t step; uint8_t pad; uint16_t cost_ms, at_tenth, wait_ms; } CTPast;   /* a step past the slice; at: the slice used before it (0.1 ms) */
typedef struct {
    int      open, slot, ahead, reading;
    char     who[24], car[24];
    long     f0, cur;
    int64_t  t0;
    int32_t  end_us;
    int      ran, why, why_step, behind_now;      /* the frame being counted */
    uint8_t  f_stream, f_held;                    /* ...the city streamed in it, the game's call was held */
    int16_t  ev_f[CT_EVENTS];
    int32_t  ev_us[CT_EVENTS];
    uint16_t idle[CT_WHYS], ran_n, frames, stream, held;
    uint16_t behind[ROAM_WORK_KINDS + 1];         /* frames a job of ours was queued: [0] the thread ran none, [1 + kind] */
    uint16_t wait_f[CT_STEPS], ran_k[CT_STEPS];   /* idle frames a step waited for the slice; steps that ran */
    int32_t  wait_us[CT_STEPS];                   /* a step's waits in all */
    CTPast   past[CT_PAST];
    int      npast;
    CTRead   read[CT_READS];
    int      nread, lost, others_max;
    uint32_t flight_sum, flight_n, overlaps, serial;
    uint8_t  flight_max, waiting_max;
} CTLoad;

/* A load begins: slot given at frame f. */
static inline void ct_open(CTLoad *L, int slot, const char *who, int ahead, long f, int64_t now){
    memset(L, 0, sizeof *L);
    L->open = 1; L->slot = slot; L->ahead = ahead; L->f0 = L->cur = f; L->t0 = now; L->why = -1; L->why_step = -1; L->behind_now = -1;
    snprintf(L->who, sizeof L->who, "%s", who ? who : "");
    for (int i = 0; i < CT_EVENTS; i++){ L->ev_f[i] = -1; L->ev_us[i] = -1; }
    L->ev_f[CT_E_SLOT] = 0; L->ev_us[CT_E_SLOT] = 0;
}
static inline void ct_car(CTLoad *L, const char *car){ snprintf(L->car, sizeof L->car, "%s", car ? car : ""); }
static inline int32_t ct_us(const CTLoad *L, int64_t t){
    int64_t d = t - L->t0;
    return d < 0 ? 0 : d > 0x7fffffff ? 0x7fffffff : (int32_t)d;
}
static inline int16_t ct_df(const CTLoad *L){ long d = L->cur - L->f0; return (int16_t)(d > 32000 ? 32000 : d); }
/* The frame being counted ends. */
static inline void ct_close_frame(CTLoad *L){
    int w = L->why >= 0 ? L->why : CT_UNKNOWN;
    if (L->ran) L->ran_n++;
    else {
        L->idle[w]++;
        if (ct_queued(w)) L->behind[L->behind_now >= 0 && L->behind_now < ROAM_WORK_KINDS ? 1 + L->behind_now : 0]++;
        if (ct_waits(w) && L->why_step >= 0 && L->why_step < CT_STEPS) L->wait_f[L->why_step]++;
    }
    L->frames++;
    L->stream += L->f_stream; L->held += L->f_held;
    L->ran = 0; L->why = -1; L->why_step = -1; L->behind_now = -1; L->reading = 0; L->f_stream = L->f_held = 0;
}
/* Frame f begins; unseen frames count as not run. */
static inline void ct_frame(CTLoad *L, long f){
    if (!L->open || f <= L->cur) return;
    ct_close_frame(L);
    for (long g = L->cur + 1; g < f; g++){ L->idle[CT_NOT_RUN]++; L->frames++; }
    L->cur = f;
}
static inline void ct_ran(CTLoad *L, int step){
    if (!L->open) return;
    L->ran = 1;
    if (step >= 0 && step < CT_STEPS) L->ran_k[step]++;
}
/* This frame's reason; behind: the worker's job kind, -1 none. */
static inline void ct_why_on(CTLoad *L, int why, int behind){
    if (!L->open || why < 0 || why >= CT_WHYS) return;
    if (ct_weak(why) && L->why >= 0) return;
    L->why = why;
    if (ct_queued(why)) L->behind_now = behind;
}
static inline void ct_why(CTLoad *L, int why){ ct_why_on(L, why, -1); }
/* Step k waits for the next frame's slice. */
static inline void ct_wait(CTLoad *L, int why, int k){
    if (!L->open) return;
    ct_why(L, why);
    L->why_step = k;
}
/* Step k ran after wait us, at us of the slice used; past: it ended past the slice. */
static inline void ct_step_ran(CTLoad *L, int k, int64_t wait, int64_t cost, int64_t at, int past){
    if (!L->open || k < 0 || k >= CT_STEPS) return;
    ct_ran(L, k);
    if (wait > 0) L->wait_us[k] += (int32_t)(wait > 100000000 ? 100000000 : wait);
    if (!past) return;
    if (L->npast++ >= CT_PAST) return;
    CTPast *f = &L->past[L->npast - 1];
    f->step = (int8_t)k;
    f->cost_ms = (uint16_t)(cost / 1000 > 65535 ? 65535 : cost / 1000);
    f->at_tenth = (uint16_t)(at / 100 > 65535 ? 65535 : at < 0 ? 0 : at / 100);
    f->wait_ms = (uint16_t)(wait / 1000 > 65535 ? 65535 : wait / 1000);
}
static inline void ct_event(CTLoad *L, int e, int64_t at){
    if (!L->open || e < 0 || e >= CT_EVENTS || L->ev_f[e] >= 0) return;
    L->ev_f[e] = ct_df(L); L->ev_us[e] = ct_us(L, at);
}
/* The load ends this frame; returns its frames. */
static inline int ct_end(CTLoad *L, int ready, int64_t now){
    if (!L->open) return 0;
    if (ready){ ct_event(L, CT_E_READY, now); L->ran = 1; }
    L->end_us = ct_us(L, now);
    if (ready || L->ran || L->why >= 0) ct_close_frame(L);
    L->open = 0;
    return L->frames;
}
/* An ended load's car shows at frame f. */
static inline void ct_shown(CTLoad *L, long f, int64_t now){
    long d = f - L->f0;
    L->ev_f[CT_E_SHOWN] = (int16_t)(d > 32000 ? 32000 : d < 0 ? 0 : d);
    L->ev_us[CT_E_SHOWN] = ct_us(L, now);
}

/* Why no car read ended, from the queue before. */
static inline int ct_read_why(const RoamReadNode *n, int nn){
    for (int i = 0; i < nn; i++){
        if (n[i].waiting) continue;
        return !n[i].car ? CT_READ_OTHER : n[i].state != 2 ? CT_READ_IO : -1;
    }
    return CT_NO_READ;
}
/* A sample of the queue: this load's reads that ended. */
static inline int ct_reads(CTLoad *L, const RoamReadNode *n, int nn, int64_t now, int call, int64_t us){
    if (!L->open) return 0;
    int flight = 0, waiting = 0, ended = 0, others = 0, first = -1;
    uint8_t seen[CT_READS];
    memset(seen, 0, sizeof seen);
    for (int i = 0; i < nn; i++){
        const RoamReadNode *r = &n[i];
        if (!r->car){ if (first < 0 && !r->waiting) others++; continue; }
        if (!r->waiting && first < 0) first = i;
        if (r->waiting) waiting++; else flight++;
        int k = -1;
        for (int j = 0; j < L->nread && k < 0; j++)
            if (L->read[j].live && L->read[j].node == r->node && L->read[j].size == r->size && L->read[j].name == r->name) k = j;
        if (k < 0){
            if (L->nread >= CT_READS){ L->lost++; continue; }
            int live = 0;
            for (int j = 0; j < L->nread; j++) live |= L->read[j].live;
            if (live) L->overlaps++; else L->serial++;
            k = L->nread++;
            CTRead *d = &L->read[k];
            memset(d, 0, sizeof *d);
            d->node = r->node; d->size = r->size; d->name = r->name; d->kind = r->kind; d->live = 1;
            d->asked = ct_df(L); d->asked_us = ct_us(L, now); d->begun = d->in = d->ended = -1; d->uq = d->ur = -1;
        }
        CTRead *d = &L->read[k];
        seen[k] = 1;
        if (!r->waiting && d->begun < 0) d->begun = ct_df(L);
        if (r->state == 2 && d->in < 0){ d->in = ct_df(L); d->in_us = ct_us(L, now); }
    }
    if (call == CT_BEFORE) return 0;
    for (int j = 0; j < L->nread; j++){
        CTRead *d = &L->read[j];
        if (!d->live || seen[j]) continue;
        d->live = 0; d->ended = ct_df(L); d->ended_us = ct_us(L, now);
        d->by = (int8_t)(call == CT_OURS ? CT_BY_OURS : call == CT_GAMES ? CT_BY_GAME : CT_BY_NONE);
        d->end_us = call == CT_SAMPLE ? 0 : (int32_t)us;
        if (d->in < 0){ d->in = d->ended; d->in_us = d->ended_us; }
        ended++;
    }
    if (flight || waiting){
        L->flight_sum += (uint32_t)flight; L->flight_n++;
        if (flight > L->flight_max) L->flight_max = (uint8_t)flight;
        if (waiting > L->waiting_max) L->waiting_max = (uint8_t)waiting;
        if (others > L->others_max) L->others_max = others;
    }
    if (ended) L->ran = 1;
    return ended;
}
#define CT_IO_EARLY_US 40000            /* a device read may begin this long before its read was seen */
/* Device reads, each to its kind's oldest open read. */
static inline void ct_io(CTLoad *L, const RoamDeviceRead *d, int n){
    if (!L->open) return;
    for (int i = 0; i < n; i++){
        int32_t t0 = ct_us(L, d[i].t0), t1 = ct_us(L, d[i].t1);
        for (int j = 0; j < L->nread; j++){
            CTRead *r = &L->read[j];
            if (r->kind != d[i].kind || r->io_bytes >= r->size || t0 + CT_IO_EARLY_US < r->asked_us || (r->ended >= 0 && t1 > r->ended_us)) continue;
            if (!r->io_bytes) r->io_t0 = t0;
            r->io_t1 = t1; r->io_bytes += d[i].bytes;
            break;
        }
    }
}
/* An unpack job's times, to its read. */
static inline void ct_unpack(CTLoad *L, const RoamJob *j){
    if (!L->open || !j->read || j->state < ROAM_JOB_RUNNING) return;
    for (int k = L->nread - 1; k >= 0; k--){
        CTRead *r = &L->read[k];
        if (r->node != j->read || ct_us(L, j->posted) < r->asked_us) continue;
        r->uq = (int32_t)(j->started - j->posted);
        if (j->state == ROAM_JOB_DONE) r->ur = (int32_t)(j->ended - j->started);
        return;
    }
}
static inline int ct_job_why(const RoamJob *j, int queued, int running){ return j->state == ROAM_JOB_QUEUED ? queued : running; }

static inline int ct_add(char *o, int at, int cap, const char *f, ...) __attribute__((format(printf, 4, 5)));
static inline int ct_add(char *o, int at, int cap, const char *f, ...){
    if (at >= cap - 1) return at;
    va_list ap; va_start(ap, f);
    int n = vsnprintf(o + at, (size_t)(cap - at), f, ap);
    va_end(ap);
    return n < 0 ? at : at + n >= cap ? cap - 1 : at + n;
}
/* Counts by name, largest first; per > 0 divides them. */
static inline int ct_ranked(char *o, int at, int cap, const uint32_t *v, int n, const char *const *name, double per){
    uint8_t done[CT_WHYS > CT_STEPS ? CT_WHYS : CT_STEPS] = { 0 };
    int m = 0;
    for (; m < n; m++){
        int b = -1;
        for (int i = 0; i < n; i++) if (!done[i] && v[i] && (b < 0 || v[i] > v[b])) b = i;
        if (b < 0) break;
        done[b] = 1;
        at = per > 0 ? ct_add(o, at, cap, "%s%s %.1f", m ? ", " : " ", name[b], v[b] / per)
                     : ct_add(o, at, cap, "%s%s %u", m ? ", " : " ", name[b], v[b]);
    }
    return m ? at : ct_add(o, at, cap, " none");
}
static const char CT_KIND[] = "GTVO";
/* Past the run of reads alike from j. */
static inline int ct_group_end(const CTLoad *L, int j){
    const CTRead *a = &L->read[j];
    int m = j + 1;
    if (a->io_bytes || a->uq >= 0) return m;
    for (; m < L->nread; m++){
        const CTRead *b = &L->read[m];
        if (b->kind != a->kind || b->asked != a->asked || b->in != a->in || b->ended != a->ended || b->by != a->by || b->io_bytes || b->uq >= 0) break;
    }
    return m;
}
static const char *const CT_BEHIND_NAME[ROAM_WORK_KINDS + 1] = { "idle thread", "other", "unpack", "colours", "paint", "ride", "merge" };
/* Line i of an ended load; 0 past the last. */
static inline int ct_line(const CTLoad *L, int i, const char *end, const char *const *steps, char *o, int cap){
    int at = 0;
    uint32_t v[CT_WHYS > CT_STEPS ? CT_WHYS : CT_STEPS];
    if (cap > CT_LINE) cap = CT_LINE;
    o[0] = 0;
    if (i == 0){
        uint32_t n = 0;
        for (int w = 0; w < CT_WHYS; w++){ v[w] = L->idle[w]; n += L->idle[w]; }
        at = ct_add(o, at, cap, "timeline slot %d %s's %s (%s, %s): %u frames %.0f ms, ran %u, idle %u:", L->slot, L->who, L->car,
                    L->ahead ? "ahead" : "needed", end, L->frames, L->end_us / 1e3, L->ran_n, n);
        at = ct_ranked(o, at, cap, v, CT_WHYS, CT_WHY_NAME, 0);
        if (L->stream || L->held) at = ct_add(o, at, cap, "; streamed %u, call held %u", L->stream, L->held);
        return 1;
    }
    if (i == 1){
        at = ct_add(o, at, cap, "timeline %s step waits for the slice, frames:", L->car);
        for (int k = 0; k < CT_STEPS; k++) v[k] = L->wait_f[k];
        at = ct_ranked(o, at, cap, v, CT_STEPS, steps, 0);
        at = ct_add(o, at, cap, "; ms:");
        for (int k = 0; k < CT_STEPS; k++) v[k] = (uint32_t)(L->wait_us[k] / 1000);
        at = ct_ranked(o, at, cap, v, CT_STEPS, steps, 0);
        at = ct_add(o, at, cap, "; past the slice %d (took/slice used before/waited ms)", L->npast);
        for (int f = 0; f < L->npast && f < CT_PAST; f++)
            at = ct_add(o, at, cap, "%s %s %u/%.1f/%u", f ? "," : ":", steps[L->past[f].step], L->past[f].cost_ms, L->past[f].at_tenth / 10.0,
                        L->past[f].wait_ms);
        at = ct_add(o, at, cap, "; ran:");
        for (int k = 0; k < CT_STEPS; k++) v[k] = L->ran_k[k];
        at = ct_ranked(o, at, cap, v, CT_STEPS, steps, 0);
        return 1;
    }
    if (i == 2){
        at = ct_add(o, at, cap, "timeline %s events (frame ms):", L->car);
        for (int e = 1, m = 0; e < CT_EVENTS; e++)
            if (L->ev_f[e] >= 0) at = ct_add(o, at, cap, "%s %s %d %.0f", m++ ? "," : "", CT_EVENT_NAME[e], L->ev_f[e], L->ev_us[e] / 1e3);
        return 1;
    }
    if (i == 3){
        at = ct_add(o, at, cap, "timeline %s reads %d%s, in flight mean %.2f max %u, waiting max %u, others ahead max %d, "
                    "overlapping %u, one by one %u; worker busy while ours queued:", L->car, L->nread, L->lost ? "+" : "",
                    L->flight_n ? (double)L->flight_sum / L->flight_n : 0.0, L->flight_max, L->waiting_max, L->others_max, L->overlaps, L->serial);
        for (int b = 0; b <= ROAM_WORK_KINDS; b++) v[b] = L->behind[b];
        at = ct_ranked(o, at, cap, v, ROAM_WORK_KINDS + 1, CT_BEHIND_NAME, 0);
        return 1;
    }
    int g = 0, j = 0, n = 0;
    for (; j < L->nread && g < (i - 4) * 6; g++) j = ct_group_end(L, j);
    if (j >= L->nread) return 0;
    at = ct_add(o, at, cap, "timeline %s reads from %d:", L->car, j + 1);
    for (; j < L->nread && n < 6; n++){
        int m = ct_group_end(L, j);
        const CTRead *r = &L->read[j];
        uint32_t kb = 0;
        int32_t e = 0;
        for (int q = j; q < m; q++){ kb += (L->read[q].size + 1023u) / 1024u; e += L->read[q].end_us; }
        at = ct_add(o, at, cap, "%s %c%u", n ? ";" : "", CT_KIND[r->kind & 3], kb);
        if (m - j > 1) at = ct_add(o, at, cap, "x%d", m - j);
        at = ct_add(o, at, cap, " @%d", r->asked);
        at = r->in >= 0 ? ct_add(o, at, cap, " in+%d", r->in - r->asked) : ct_add(o, at, cap, " in-");
        at = r->ended >= 0 ? ct_add(o, at, cap, " end+%d%c", r->ended - (r->in >= 0 ? r->in : r->asked), "-og"[r->by % 3])
                           : ct_add(o, at, cap, " end-");
        if (r->io_bytes) at = ct_add(o, at, cap, " io%.0f+%.1f", (r->io_t0 - r->asked_us) / 1e3, (r->io_t1 - r->io_t0) / 1e3);
        if (r->uq >= 0) at = ct_add(o, at, cap, " up%.1f+%.1f", r->uq / 1e3, r->ur >= 0 ? r->ur / 1e3 : -1.0);
        if (r->ended >= 0 && r->by) at = ct_add(o, at, cap, " e%.1f", e / 1e3);
        j = m;
    }
    return 1;
}

/* The loads of 30 s. */
#define CT_SUM_N 128
typedef struct {
    uint32_t loads, gone, frames, ran, idle[CT_WHYS], stream, held, reads, overlaps, serial, flight_n, flight_sum, flight_max;
    uint32_t behind[ROAM_WORK_KINDS + 1], shown, shown_frames, wait_f[CT_STEPS], past[CT_STEPS], past_ms;
    uint16_t each[CT_SUM_N];
    int      n;
} CTSum;
static inline void ct_sum_add(CTSum *S, const CTLoad *L, int ready){
    if (ready) S->loads++; else S->gone++;
    S->frames += L->frames; S->ran += L->ran_n; S->stream += L->stream; S->held += L->held;
    for (int w = 0; w < CT_WHYS; w++) S->idle[w] += L->idle[w];
    for (int b = 0; b <= ROAM_WORK_KINDS; b++) S->behind[b] += L->behind[b];
    for (int k = 0; k < CT_STEPS; k++) S->wait_f[k] += L->wait_f[k];
    for (int f = 0; f < L->npast && f < CT_PAST; f++){ S->past[L->past[f].step]++; S->past_ms += L->past[f].cost_ms; }
    S->reads += (uint32_t)L->nread; S->overlaps += L->overlaps; S->serial += L->serial;
    S->flight_n += L->flight_n; S->flight_sum += L->flight_sum; if (L->flight_max > S->flight_max) S->flight_max = L->flight_max;
    if (ready && S->n < CT_SUM_N) S->each[S->n++] = L->frames;
}
static inline void ct_sum_shown(CTSum *S, int frames){ S->shown++; S->shown_frames += (uint32_t)(frames < 0 ? 0 : frames); }
/* Line i of the 30 s totals; 0 past the last. */
static inline int ct_sum_line(const CTSum *S, int i, const char *const *steps, char *o, int cap){
    int at = 0, n = S->n;
    uint32_t loads = S->loads + S->gone, v[CT_STEPS], nf = 0;
    double per = loads ? (double)loads : 1.0;
    if (cap > CT_LINE) cap = CT_LINE;
    o[0] = 0;
    if (!loads || i > 1) return 0;
    if (i == 0){
        uint16_t s[CT_SUM_N];
        uint32_t idle = 0;
        memcpy(s, S->each, sizeof s);
        for (int a = 1; a < n; a++) for (int b = a; b > 0 && s[b] < s[b - 1]; b--){ uint16_t t = s[b]; s[b] = s[b - 1]; s[b - 1] = t; }
        for (int w = 0; w < CT_WHYS; w++) idle += S->idle[w];
        at = ct_add(o, at, cap, "cars: timeline: %u ready, %u given up; ready frames median %u p90 %u max %u; a load: ran %.1f, idle %.1f:",
                    S->loads, S->gone, n ? s[n / 2] : 0u, n ? s[(n * 9) / 10 < n ? (n * 9) / 10 : n - 1] : 0u, n ? s[n - 1] : 0u,
                    S->ran / per, idle / per);
        ct_ranked(o, at, cap, S->idle, CT_WHYS, CT_WHY_NAME, per);
        return 1;
    }
    at = ct_add(o, at, cap, "cars: timeline: a load's step waits for the slice (frames):");
    at = ct_ranked(o, at, cap, S->wait_f, CT_STEPS, steps, per);
    for (int k = 0; k < CT_STEPS; k++){ v[k] = S->past[k]; nf += S->past[k]; }
    at = ct_add(o, at, cap, "; past the slice %.1f a load, %.1f ms each:", nf / per, nf ? (double)S->past_ms / nf : 0.0);
    at = ct_ranked(o, at, cap, v, CT_STEPS, steps, 0);
    at = ct_add(o, at, cap, "; reads %.1f a load, in flight mean %.2f max %u; streamed %.1f, call held %.1f", S->reads / per,
                S->flight_n ? (double)S->flight_sum / S->flight_n : 0.0, S->flight_max, S->stream / per, S->held / per);
    at = ct_add(o, at, cap, "; worker busy while ours queued:");
    at = ct_ranked(o, at, cap, S->behind, ROAM_WORK_KINDS + 1, CT_BEHIND_NAME, per);
    if (S->shown) at = ct_add(o, at, cap, "; ready to shown %.1f frames (%u)", (double)S->shown_frames / S->shown, S->shown);
    return 1;
}
#endif
