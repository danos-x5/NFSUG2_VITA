// Online free roam's cars: their files opened on a thread of its own, the game thread's time to spare, guest memory.
#include "carwork.h"
#include "relay.h"
#include "roam_host_vita.h"

#include <lib/file.h>
#include <lib/memmap.h>
#include <platform/config.h>
#include <platform/gxm.h>
#include <platform/texmem.h>
#include <platform/cores.h>
#include <platform/switches.h>
#include <platform/sync.h>
#include <winapi/d3d9_native.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>


#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif

namespace
{

// Opens one car's files at a time and leaves them open (File::holdCars).
struct Opener
{
    pf::Mutex   mutex{"car_files"};
    pf::CondVar asked{"car_files", mutex};
    pf::Thread  thread{"car_files", &entry, this, pf::Thread::PriorityLow, 64 * 1024,
                       NFSU_ROAM_CORE == 1 ? int(pf::Thread::CpuAll) : pf::cores::mask(pf::cores::Io)};
    std::string car;                    // under mutex
    std::atomic<bool> busy{false};

    static int entry(void* self)
    {
        static_cast<Opener*>(self)->run();
        return 0;
    }

    void run()
    {
        for (;;)
        {
            std::string name;
            {
                pf::LockGuard guard(mutex);
                while (car.empty())
                    asked.wait();
                name.swap(car);
            }
            for (const char* file : { "GEOMETRY", "TEXTURES", "VINYLS" })
            {
                roam::work::testDelay();
                const std::string path = "C:\\CARS\\" + name + "\\" + file + ".BIN";
                const win32::File f(path.c_str(), win32::GENERIC_READ, 0, win32::OPEN_EXISTING);
                if (f.error() == 0)
                    f.size();
            }
            busy.store(false, std::memory_order_release);
        }
    }
};

Opener* s_opener;

}

extern "C"
{

static void startOpener()
{
    if (s_opener)
        return;
    s_opener = new Opener();
    s_opener->thread.start();
}

void roam_vita_hold_files(int on)
{
    if (on)
        startOpener();
    win32::File::holdCars(on != 0);
    win32::d3d9::bridge::g_frameWaitOn = on != 0;
}

void roam_vita_rewrite(uint32_t texture)
{
    win32::d3d9::bridge::setRewritten(texture);
}

void roam_vita_open_car(const char* car)
{
    startOpener();
    s_opener->busy.store(true, std::memory_order_relaxed);
    pf::LockGuard guard(s_opener->mutex);
    s_opener->car = car;
    s_opener->asked.signal();
}

int roam_vita_car_opening(void)
{
    return s_opener && s_opener->busy.load(std::memory_order_acquire);
}

void roam_vita_car_opens(unsigned* opened, unsigned* reused)
{
    win32::File::carOpens(opened, reused);
}

int64_t roam_vita_frame_us(void)
{
    static const int s_rate = pf::Config::getInt("frame_rate", 30);
    return s_rate == 30 ? 33333 : 16667;
}

int64_t roam_vita_frame_start(void)
{
    return int64_t(win32::d3d9::bridge::g_frameStartUs);
}

int64_t roam_vita_slice_us(void)
{
    static const int s_ms = NFSU_DEV_INT("free_roam_slice_ms", 5);
    return int64_t(s_ms < 1 ? 1 : s_ms > 33 ? 33 : s_ms) * 1000;
}

int roam_vita_car_timeline(void)
{
#ifdef DEV_TOOLS
    static const bool s_on = NFSU_DEV_BOOL("free_roam_car_timeline", true);
    return s_on;
#else
    return 0;
#endif
}

int64_t roam_vita_frame_wait(void)
{
    const uint32_t us = win32::d3d9::bridge::g_frameWaitUs;
    win32::d3d9::bridge::g_frameWaitUs = 0;
    return us;
}

uint32_t roam_vita_guest_free(uint32_t* largest)
{
    const win32::MemMap::Usage u = win32::MemMap::usage();
    *largest = u.guestLargest * 1024u;
    return u.guestFree * 1024u;
}

void roam_vita_tex_car(int k)
{
    pf::texmem::set(k >= 0 ? pf::texmem::Tag{ pf::texmem::OwnerCar, int8_t(k) } : pf::texmem::Tag{});
}

void roam_vita_room(uint32_t* tex, uint32_t* cdram, uint32_t* guest, uint32_t* block, uint32_t* runtimeBlock)
{
    const pf::gxm::TextureRoom r = pf::gxm::Device::get().textureRoom();
    *cdram = r.cdram / 1024u;
    *tex = std::min<uint64_t>(uint64_t(r.cdram) + r.main, 0xffffffffu) / 1024u;
    const win32::MemMap::Usage u = win32::MemMap::usage();
    *guest = u.guestFree;
    *block = u.guestLargest;
    *runtimeBlock = u.runtimeUsed || u.runtimeFree ? u.runtimeLargest : u.guestLargest;
}

uint32_t roam_vita_runtime_room(uint32_t kb)
{
    return win32::d3d9::bridge::freeRuntimeRoom(kb);
}

int roam_vita_ahead(void)
{
    static const int s_ahead = NFSU_DEV_INT("free_roam_ahead", ROAM_VITA_AHEAD);
    return s_ahead;
}

int roam_vita_hold_m(void)
{
    static const int s_hold = NFSU_DEV_INT("free_roam_hold_m", 50);
    return s_hold;
}

void roam_vita_choice(float* level_k, float* level_m, int* paused_last, int* lapse_s)
{
    *level_k = float(NFSU_DEV_INT("free_roam_level_k", 3));
    *level_m = float(NFSU_DEV_INT("free_roam_level_m", 15));
    *paused_last = NFSU_DEV_BOOL("free_roam_paused_last", true) ? 1 : 0;
    *lapse_s = NFSU_DEV_INT("free_roam_lapse_s", 5);
}

int roam_vita_dist_keys(RoamDistKeys* k)
{
    static const char* const s_modes[] = { "distance", "key" };
    k->z_cut_m = NFSU_DEV_INT("free_roam_z_cut_m", 15);
    k->z_keep_m = NFSU_DEV_INT("free_roam_z_keep_m", 20);
    k->max_m = NFSU_DEV_INT("free_roam_max_m", 200);
    k->moving_mps = NFSU_DEV_INT("free_roam_moving_mps", 5);
    k->moving_off_mps = NFSU_DEV_INT("free_roam_moving_off_mps", 4);
    k->still_mps = NFSU_DEV_INT("free_roam_still_mps", 1);
    k->still_s = NFSU_DEV_INT("free_roam_still_s", 2);
    k->min_shown_s = NFSU_DEV_INT("free_roam_min_shown_s", 3);
    k->swap_m = NFSU_DEV_INT("free_roam_swap_m", 20);
    k->hold_m = NFSU_DEV_INT("free_roam_dist_hold_m", 0);
    k->outrun_first = NFSU_DEV_BOOL("free_roam_outrun_first", true) ? 1 : 0;
    k->discrepancy = NFSU_DEV_BOOL("free_roam_discrepancy", true) ? 1 : 0;
    k->discrepancy_still = NFSU_DEV_BOOL("free_roam_discrepancy_still", false) ? 1 : 0;
    k->ahead_have_pct = NFSU_DEV_INT("free_roam_ahead_have_pct", 75);
    k->fill_kept = NFSU_DEV_BOOL("free_roam_fill_kept", true) ? 1 : 0;
    k->load_hold_s = NFSU_DEV_INT("free_roam_load_hold_s", 10);
    return NFSU_DEV_CHOICE("free_roam_choice", s_modes, 2, 0) == 0;
}

int roam_vita_ride_holds(void)
{
    static const bool s_holds = NFSU_DEV_BOOL("free_roam_ride_holds_slot", true);
    return s_holds ? 1 : 0;
}

int roam_vita_read_split(void)
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_read_split", true);
    return s_on;
}

int roam_vita_skin_split(void)
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_skin_split", true);
    return s_on;
}

int roam_vita_precreate(void)
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_precreate", true);
    return s_on;
}

int roam_vita_purge_split(void)
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_purge_split", true);
    return s_on;
}

int roam_vita_map_bg(void)
{
    return NFSU_DEV_INT("free_roam_map_bg", 256);
}

void roam_vita_keep(int* most, int* secs, int* metres)
{
    *most = NFSU_DEV_INT("free_roam_keep_max", 3);
    *secs = NFSU_DEV_INT("free_roam_keep_s", 90);
    *metres = NFSU_DEV_INT("free_roam_keep_m", 600);
}

}
