#ifndef UPDATER_POWER_LOCK_H_
#define UPDATER_POWER_LOCK_H_

/* Keeps the PS button and auto-suspend off while the tools write files, as VitaShell's powerLock does. Nested. */

#ifdef __cplusplus
extern "C" {
#endif

/* Shell events and the power tick thread; once, before locking. */
void power_lock_init(void);
void power_lock(void);
void power_unlock(void);
int power_lock_count(void);

#ifdef __cplusplus
}

// Holds the lock for a scope.
struct PowerHold
{
    PowerHold() { power_lock(); }
    ~PowerHold() { power_unlock(); }
    PowerHold(const PowerHold&) = delete;
    PowerHold& operator=(const PowerHold&) = delete;
};
#endif

#endif
