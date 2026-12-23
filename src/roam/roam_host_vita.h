/* What roam_game.c needs from the Vita port: the names of th0mk's roam_host.h / roam_host_win.h (nfsu2-web 9e02302,
 * MIT, LICENSE.nfsu2-web), implemented by roam_glue.cpp. */
#ifndef ROAM_HOST_VITA_H
#define ROAM_HOST_VITA_H
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "racelobby.h"
#include "raceinfo.h"
#include "racerules.h"
#include "cartimeline.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The guest registers a hook passes in: a copy of the port's x86::CPU (roam_glue.cpp), never written back. */
#define ROAM_VITA_SHOWN    7          /* friends' cars shown at most */
#define ROAM_VITA_AHEAD    3          /* ...and loaded ahead (relay.h SparesMax) */
#define ROAM_VITA_CARS     (ROAM_VITA_SHOWN + ROAM_VITA_AHEAD)
#ifndef ROAM_VITA_MPRACES
#define ROAM_VITA_MPRACES  1          /* races from free roam (mprace.c), over the virtual LAN */
#endif
#define RACE_MODE_SERVER   1          /* relay.h RaceServer */
#define RACE_LOBBY_IP      0x0A4D00FDu /* relay.h HubIp: the server's LAN lobby */
/* Requests of the HUD's Enter Shop / Start Race touch zone so far (padbind.cpp). */
unsigned roam_vita_engage_taps(void);
/* The race mode of our lobby's START (relay.h RaceMode), from the server's offer (LobbyModes). */
uint8_t roam_vita_race_mode(uint32_t lobby);
/* What the server says of a lobby's player: racelobby.h RACE_LISTED, RACE_AFAR, RACE_MENUS. */
int roam_vita_member(uint32_t lobby, uint32_t id);
/* Who hosts a lobby, as the server says; 0: not known, or it passes no hosting on. */
int roam_vita_race_host(uint32_t lobby, RaceHost *out);
/* The server passes a race's hosting on. */
int roam_vita_passes(void);
/* server.dll and server.cfg there, its memory reserved: may host. */
int roam_vita_can_host(void);
/* The online menu shows the race panel: the game's prompt at the start goes. */
int roam_vita_panel_up(void);
/* Why it may not, for the note. */
const char *roam_vita_no_host_why(void);
/* Gives the server's memory back until the next track load. */
void roam_vita_host_room_release(void);
/* Cuts a guest heap block of whole bytes to size. */
int roam_vita_heap_cut(uint32_t block, uint32_t size, uint32_t whole);
/* A race trip: 1 holds the kept track block, 0 not. */
void roam_vita_trip_memory(int on);
/* 1: the menu can ask the player whether it is there. */
int roam_vita_asks(void);
/* Readings of the front screen with a finger on it, so far. */
unsigned roam_vita_touches(void);
/* Cars to load ahead: the setting's, 0 when the server makes no such links. */
int roam_vita_ahead(void);
/* Test aid: a hosted race's laps, 0 the race's own. */
int roam_vita_test_laps(void);
/* A car drawn this near (m) keeps its place; 0 off. */
int roam_vita_hold_m(void);
/* The choice's rules: height weight, cut-off, paused last, lapse seconds. */
void roam_vita_choice(float *level_k, float *level_m, int *paused_last, int *lapse_s);
/* The distance choice's keys (carchoice.h), m, m/s, s. */
typedef struct { int z_cut_m, z_keep_m, max_m, moving_mps, moving_off_mps, still_mps, still_s, min_shown_s, swap_m, hold_m, outrun_first, discrepancy, discrepancy_still, ahead_have_pct, fill_kept, load_hold_s; } RoamDistKeys;
/* free_roam_choice: 1 distance (keys filled), 0 key. */
int roam_vita_dist_keys(RoamDistKeys *k);
/* The hub's players asked for while the map is shut. */
int roam_vita_map_bg(void);
/* Kept cars: extra slots (0 none), seconds, metres. */
void roam_vita_keep(int *most, int *secs, int *metres);
/* A frame's time, and the game thread's waits since the last call. */
int64_t roam_vita_frame_us(void);
int64_t roam_vita_frame_wait(void);
/* The last frame wait's end (us, roam_plat_now_us's clock); 0 none. */
int64_t roam_vita_frame_start(void);
/* free_roam_slice_ms (us): car work begins in a frame only while what ran of it is under this. */
int64_t roam_vita_slice_us(void);
/* free_roam_ride_holds_slot. */
int roam_vita_ride_holds(void);
/* free_roam_car_timeline. */
int roam_vita_car_timeline(void);
/* Guest memory free, and its largest block. */
uint32_t roam_vita_guest_free(uint32_t *largest);
/* KB: texture room, video part, guest free and blocks. */
void roam_vita_room(uint32_t *tex, uint32_t *cdram, uint32_t *guest, uint32_t *block, uint32_t *runtime_block);
/* Drops kept texture levels for a kb runtime block; KB freed. */
uint32_t roam_vita_runtime_room(uint32_t kb);
/* Textures made from now on are car slot k's; -1: the game's. */
void roam_vita_tex_car(int k);
/* Car files' handles stay open, waits for a frame are timed. */
void roam_vita_hold_files(int on);
/* The D3D texture about to be written whole; 0 none. */
void roam_vita_rewrite(uint32_t texture);
/* A paint whose pixels another thread makes: the key; its loops are taken from begin to end (0: none were). */
int  roam_vita_paint_on(void);
void roam_vita_paint_begin(void);
int  roam_vita_paint_end(void);
/* Still made; its textures written, 1 done (wait: until it is). */
int  roam_vita_paint_busy(void);
int  roam_vita_paint_put(int wait);
/* Since the last call (us). */
typedef struct {
    uint32_t paints, us, max, queued, waits, wait_us, wait_max;
    uint32_t layers, tinted, rims, sources, read, read_us;      /* read: its sources read back from the GPU */
    uint32_t game, game_us;                                     /* loops the game ran in a paint of ours */
} RoamPaintStats;
/* The game's own loops are timed. */
void roam_vita_paint_timed(int on);
void roam_vita_paint_stats(RoamPaintStats *out);
/* Car files' reads so far (us, bytes): blocks unpacked on the game thread, textures made there (8-bit ones apart), the rest of their
 * ends; blocks taken ready, not ready, too large, reads' lookaheads, the calls they held, ones not in time; on the thread; the
 * vinyls' colours; the game thread's waits; Developer: the parts of the rest. */
typedef struct {
    uint32_t jdlz, jdlzUs, jdlzBytes, other, otherUs, otherBytes, indexed, indexedUs, textures, textureUs, ends, endsUs;
    uint32_t hits, hitBytes, hitUs, misses, large, reads, holds, late, us, queued, max;
    uint32_t coloured, colourUs, colourQueued, publishUs, notColoured, waits, waitUs;
    uint32_t copies, copyBytes, copyUs, copiedAhead, aheadBytes, copyWaits, copyWaitUs;   /* merged reads' copies */
    uint32_t allocs, allocBytes, allocUs, frees, freeUs, buffers, bufferBytes, bufferUs, opens, openUs;
    uint32_t starts, startUs;                                                             /* calls that ended no car read */
    uint32_t early;                                                                       /* reads' work posted before their call */
    uint32_t earlyParts;                                                                  /* merged reads' reads ended early */
    uint32_t fillSkips, fillSkipBytes;                                                    /* unpacked blocks' memory not filled first */
} RoamUnpackStats;
void roam_vita_unpack_stats(RoamUnpackStats *out);
/* A car's load: the first read's work on the cars' thread now, if it is in. */
void roam_vita_unpack_prepare(void);
/* The first car read that is in: bytes and kind; 0 none. */
uint32_t roam_vita_read_next(int *kind);
/* A merged car read first and in: reads left, the next one's bytes. */
uint32_t roam_vita_read_parts(uint32_t *bytes, int *kind);
/* ...its next read ended now; 0 not now. */
int roam_vita_read_part(void);
/* (port) Car textures' levels written later (cartex.h). */
void roam_vita_levels_load(void);
int  roam_vita_levels_next(uint32_t *bytes);
uint32_t roam_vita_levels_write(uint32_t most);
void roam_vita_levels_flush(void);
/* ...1 under a loading screen (made whole there, none carried into play), 0 in play. */
void roam_vita_levels_at_once(int on);
void roam_vita_levels_log(void);
/* free_roam_read_split, free_roam_skin_split, free_roam_purge_split */
int roam_vita_read_split(void);
int roam_vita_skin_split(void);
int roam_vita_purge_split(void);
/* free_roam_precreate: our cars made under the loading screen. */
int roam_vita_precreate(void);
/* The last call's car read that ended: its kind, -1 none (once). */
int roam_vita_read_ended(uint32_t *bytes);
/* Timeline samples: game reads, device reads, worker jobs. */
int  roam_vita_read_list(RoamReadNode *out, int max);
int  roam_vita_device_reads(RoamDeviceRead *out, int max);
int  roam_vita_work_running(int *waiting);
void roam_vita_unpack_job(RoamJob *now, RoamJob *last);
void roam_vita_colours_job(RoamJob *first);
void roam_vita_paint_job(RoamJob *j);
/* The vinyls' colours that are ready are written (wait: all); some are not yet. */
void roam_vita_unpack_publish(int wait);
int  roam_vita_unpacking(void);
/* CARS\<car>'s files opened elsewhere; still at it; opens so far. */
void roam_vita_open_car(const char *car);
int  roam_vita_car_opening(void);
void roam_vita_car_opens(unsigned *opened, unsigned *reused);
/* A player's name when it is no peer, null unknown. */
const char *roam_vita_name(uint32_t id);
/* A listed race's rating and advert bits; 0 not listed. */
int roam_vita_race_rating(uint32_t lobby, uint16_t *rating, uint16_t *bits);
/* A race lobby's message for the online menu: 1 the menu shows it. */
int roam_vita_race_note(const char *text, int mode);   /* mode: the network race's, -1 none */
/* The server's own words: 1 the menu shows them. */
int roam_vita_race_said(const char *text, int mode);
/* The server's word on a lobby; 0 none. */
int roam_vita_word(uint32_t lobby, RaceVerdict *out);
/* Changes whenever that or roam_vita_rules may have. */
uint32_t roam_vita_words(void);
/* A lobby's numbers and their serial; 0 not said. */
uint32_t roam_vita_rules(uint32_t lobby, RaceNumbers *out, int *own);
/* What the server is told; null: no car, no lobby. */
void roam_vita_tell_career(const RaceInfoCareer *c);
void roam_vita_tell_car(int slot, const RaceInfoCar *c);
void roam_vita_tell_lobby(const RaceInfoLobby *l);
void roam_vita_tell_result(const RaceInfoResult *r);
/* Host: our race car's FE record bytes for loaner guests; lobby 0 clears. */
void roam_vita_tell_loaner(uint32_t lobby, const char *type, const uint8_t *rec, int n);
/* Guest: the host's car record for lobby; bytes, 0 none yet. */
int roam_vita_loaner(uint32_t lobby, char type[24], uint8_t *rec, int cap);
/* A trip's race is over: 1 the menu shows its result. */
int roam_vita_race_result(const RaceResultView *v);
/* No network, or the server refused or never answered our join. */
int roam_vita_net_down(void);
/* This trip online: the session's start starts the network. */
int roam_vita_trip_online(void);

/* Vita races on: race lobbies, chat and the car switcher through our server (online_races, online_server_us). */
int roam_vita_races(void);
/* Free roam is on our server too (network=vita): its races are on g_s, no session of their own. */
int roam_vita_own(void);
/* A car slot only Unlimiter's Extra Customization opens (its MapCarSlotToUnlockable against the stock one). */
int roam_vita_slot_added(uint32_t slot);
/* A car pack's car type: the stock type nfsu2.xyz is sent in its place; -1 a stock car (carorder.h standIn). */
int roam_vita_stand_in(uint32_t type);
/* Our real car's record for the other Vita players (n 0: none needed); theirs by name: its revision, 0 none. */
void roam_vita_tell_car_identity(const uint8_t *rec, int n);
uint32_t roam_vita_car_identity(const char *name, uint8_t *rec, int cap, int *n);

/* roam_game.c: its session and car slots, allocated at the first call (free roam on); 0 without memory. */
int roam_game_vita_alloc(void);

/* roam_game.c: a section of this car type (CARS\{type}) in the lane's read: 1 only our loads want it. */
int roam_game_section_ours(const char *type);
#define SPLIT_PLAYERS_INDEX 0x008900acu   /* PlayersByNumber[0] in the stock game (th0mk's splitscreen_mem.h) */

typedef struct CPU { uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi, eip; } CPU;

extern uint8_t *roam_guest_base;
typedef struct { uint8_t b; } __attribute__((packed, may_alias)) rh_u8;
typedef struct { uint16_t v; } __attribute__((packed, may_alias)) rh_u16;
typedef struct { uint32_t v; } __attribute__((packed, may_alias)) rh_u32;
typedef struct { float v; } __attribute__((packed, may_alias)) rh_f32;
#define MR8(a)   (((rh_u8  *)(roam_guest_base + (uint32_t)(a)))->b)
#define MR16(a)  (((rh_u16 *)(roam_guest_base + (uint32_t)(a)))->v)
#define MR32(a)  (((rh_u32 *)(roam_guest_base + (uint32_t)(a)))->v)
#define MRF32(a) (((rh_f32 *)(roam_guest_base + (uint32_t)(a)))->v)
#define GPTR(a)  (roam_guest_base + (uint32_t)(a))
int      roam_vita_committed(uint32_t a);
#define rh_committed(a) roam_vita_committed(a)

uint32_t roam_vita_call(uint32_t fn, uint32_t ecx, uint32_t edx, int n, const uint32_t *args);
#define rh_call(c, fn, ecx, edx, n, args) ((void)(c), roam_vita_call((fn), (ecx), (edx), (n), (args)))

const char *roam_vita_opt(const char *name);
void        roam_vita_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
long        roam_vita_frame_no(void);
uint64_t    roam_vita_ns(void);
#define rlog(...)        roam_vita_log(__VA_ARGS__)
#define rh_opt(k)        roam_vita_opt(k)
#define rh_frame()       roam_vita_frame_no()
#define rh_heap_mb()     0u
#define rh_hud_marker(x, y) ((void)(x), (void)(y))
#define RH_FE_NODES      512
#define rh_ns()          roam_vita_ns()
#define ROAM_HOOK_RET    0x00581475u

#define rh_horn_held(stick) ((void)(stick), 0)
#define rh_horn_mine()   (-1)
#define rh_horn_name(k)  ((void)(k), "another")
#define rh_horn_begin(pos, fwd, vel)   ((void)(pos), (void)(fwd), (void)(vel))
#define rh_horn_sound(who, name, kind, p, v) ((void)(who), (void)(name), (void)(kind), (void)(p), (void)(v))
#define rh_horn_end()    ((void)0)
#ifdef ROAM_VITA_SOUNDS   /* other players' engines, nitrous and hydraulics: carsfx.c (free_roam_engine_sounds) */
#define rh_carsfx_begin(pos, fwd, vel)    carsfx_begin((pos), (fwd), (vel))
#define rh_carsfx_car(who, name, p, v, st) carsfx_car((who), (name), (p), (v), (st))
#define rh_carsfx_end()  carsfx_end()
#else
#define rh_carsfx_begin(pos, fwd, vel)    ((void)(pos), (void)(fwd), (void)(vel))
#define rh_carsfx_car(who, name, p, v, st) ((void)(who), (void)(name), (void)(p), (void)(v), (void)(st))
#define rh_carsfx_end()  ((void)0)
#endif
#define rh_showoff_mine() ((uint8_t)0)
#define rh_showoff_car(c, k, car, open) ((void)(c), (void)(k), (void)(car), (void)(open))
#define rh_lights_mine() 0
#define rh_lights_car(k, car, st) ((void)(k), (void)(car), (void)(st))
#define rh_damage_on()   0
#define rh_damage_rev()  0u
#define rh_damage_mine(e, f, d, m) ((void)(e), (void)(f), (void)(d), (void)(m), 0)
#define rh_damage_car(c, k, car, peer, e, f, n, d) \
    ((void)(c), (void)(k), (void)(car), (void)(peer), (void)(e), (void)(f), (void)(n), (void)(d))
#define rh_plate_mine()  ""
#define rh_plate_car(k, car, text) ((void)(k), (void)(car), (void)(text))
#define rh_plates_forget() ((void)0)
#define rh_stance_mine(v) ((void)(v), 0)
#define rh_stance_car(k, car, has, v) ((void)(k), (void)(car), (void)(has), (void)(v))
#define rh_stance_forget() ((void)0)
#define rh_no_profile(name) (!strcasecmp((name), "No Profile"))
#ifdef ROAM_VITA_DRIFT   /* drift.c: other games see the ride's own setup while drift mode's is in */
int drift_kept_tuning(uint8_t *out);
#define rh_drift_tuning(out) drift_kept_tuning(out)
#else
#define rh_drift_tuning(out) ((void)(out), 0)
#endif
#define ROAM_HOST_DRIFT  0
#define rh_drift_want()  0
#define rh_travel_room() 0u
#define rh_drift_begin() ((void)0)
#define rh_drift_go(c)   ((void)(c))
#define rh_drift_score(b, p) (*(b) = 0, *(p) = 0)
#define rh_drift_x()     0u
#define rh_drift_end()   ((void)0)

typedef FILE rh_file;
#define rh_fopen(p)      fopen((p), "w")
#define rh_fprintf       fprintf
#define rh_fflush        fflush

#ifdef __cplusplus
}
#endif
#endif
