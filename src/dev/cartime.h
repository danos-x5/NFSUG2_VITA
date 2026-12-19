#ifndef DEV_CARTIME_H_
#define DEV_CARTIME_H_

/* Online free roam's car steps timed per guest call on the game thread (free_roam_car_timing). DEV_TOOLS only. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROAM_CARTIME_GAME_READ 13   /* the game's own read call ending a car's read */
#define ROAM_CARTIME_READ_PART 14   /* a merged read's read ended early */
#define ROAM_CARTIME_COVER_READ 15  /* a read ended for a car made under the loading screen */
#define ROAM_CARTIME_TEX_LEVEL 16   /* a car texture's levels written later */
#define ROAM_CARTIME_COVER 17       /* + a step kind: that step under the loading screen */

#ifdef DEV_TOOLS
extern int roam_cartime_kind;   /* the car step under way, -1 none */
extern int roam_car_step;       /* ...timed or not */

/* Step kind k begins; ends, counted; ends, not counted. */
void roam_cartime_begin(int k);
void roam_cartime_end(void);
void roam_cartime_drop(void);
/* A guest function's call within a step begins; ends. */
void roam_cartime_in(uint32_t fn);
void roam_cartime_out(void);
/* Logs and clears kind k's breakdown. */
void roam_cartime_log(int k, const char* name);
/* A frame begins; frames by car work logged and cleared. */
void roam_cartime_frame(void);
void roam_cartime_frames_log(void);
/* Host: work the Vita does elsewhere left out, 1 from, 0 to. */
void roam_cartime_pause(int on);
/* Loading-screen work (1 from, 0 to), kept out of the frames. */
void roam_cartime_cover(int begin);
/* The game thread's clock: instructions (host, insns) or us. */
uint64_t roam_cartime_count(void);
#else
static const int roam_car_step = -1;
static inline void roam_cartime_begin(int k) { (void)k; }
static inline void roam_cartime_end(void) {}
static inline void roam_cartime_drop(void) {}
static inline void roam_cartime_in(uint32_t fn) { (void)fn; }
static inline void roam_cartime_out(void) {}
static inline void roam_cartime_log(int k, const char* name) { (void)k; (void)name; }
static inline void roam_cartime_frame(void) {}
static inline void roam_cartime_frames_log(void) {}
static inline void roam_cartime_pause(int on) { (void)on; }
static inline void roam_cartime_cover(int begin) { (void)begin; }
#endif

#ifdef __cplusplus
}

namespace dev
{

#ifdef DEV_TOOLS
// True on threads outside the car step (the cars' thread).
inline bool& carTimeAway()
{
    static thread_local bool value = false;
    return value;
}
#endif

// Times one guest function's call while a car step runs.
struct CarTime
{
#ifdef DEV_TOOLS
    bool on;
    explicit CarTime(uint32_t fn) : on(roam_cartime_kind >= 0 && !carTimeAway())
    {
        if (on)
            roam_cartime_in(fn);
    }
    ~CarTime()
    {
        if (on)
            roam_cartime_out();
    }
#else
    explicit CarTime(uint32_t) {}
#endif
    CarTime(const CarTime&) = delete;
    CarTime& operator=(const CarTime&) = delete;
};

}
#endif

#endif /* !DEV_CARTIME_H_ */
