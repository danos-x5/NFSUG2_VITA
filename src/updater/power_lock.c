/* VitaShell's powerLock, powerUnlock and power tick thread (utils.c), rewritten; the PS button unlocks at zero. */

#include "power_lock.h"

#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/shellutil.h>
#endif

static volatile int s_count = 0;

#ifdef __vita__
static int tick(SceSize args, void* argp)
{
    (void)args;
    (void)argp;
    for (;;)
    {
        if (s_count > 0)
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
        sceKernelDelayThread(1000 * 1000);
    }
    return 0;
}
#endif

void power_lock_init(void)
{
#ifdef __vita__
    static int started = 0;
    if (started)
        return;
    started = 1;
    sceShellUtilInitEvents(0);
    const SceUID thread = sceKernelCreateThread("power_tick", tick, 0x10000100, 0x4000, 0, 0, NULL);
    if (thread >= 0)
        sceKernelStartThread(thread, 0, NULL);
#endif
}

void power_lock(void)
{
#ifdef __vita__
    if (!s_count)
        sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
#endif
    s_count++;
}

void power_unlock(void)
{
    if (s_count <= 0)
        return;
    s_count--;
#ifdef __vita__
    if (!s_count)
        sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
#endif
}

int power_lock_count(void)
{
    return s_count;
}
