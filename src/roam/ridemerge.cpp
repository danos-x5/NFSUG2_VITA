// A SetRideInfo's work done ahead on the cars' thread (ridemerge.h): its render info's vertex normal merges and its
// physics rebuilds, worked out on copies.

#include "carwork.h"
#include "ridemerge.h"
#include "../dev/cartime.h"
#include "../ug2/mods_runtime.h"
#include "../ug2/native/carparts.h"
#include "../ug2/native/normal_merge.h"
#include "../ug2/native/pack_index.h"
#include "../ug2/native/physics_ahead.h"
#include "../ug2/native/shadow.h"

#include <lib/memmap.h>
#include <lib/teb.h>
#include <platform/log.h>
#include <platform/switches.h>

#include <atomic>
#include <cstring>
#if defined(__APPLE__)
#include <unistd.h>
#endif
#include <memory>
#include <vector>

extern "C" void* roam_vita_app(void);

namespace ug2
{
void sub_413440(win32::WinApplication* app, x86::CPU& cpu);
void sub_5b4fc0(win32::WinApplication* app, x86::CPU& cpu);
void sub_5b5350(win32::WinApplication* app, x86::CPU& cpu);
}

#ifdef NFSU_STORE_WATCH
// Audit build: counts the cars' thread's stores outside its memory.
namespace rc
{
thread_local bool t_watching = false;
x86::reg32 g_watchLo, g_watchHi;
std::atomic<uint32_t> g_outside{0};
x86::reg32 g_outsideAt[16], g_outsideSize[16];

void watchStore(x86::reg32 address, x86::reg32 size)
{
    if (address >= g_watchLo && x86::reg64(address) + size <= g_watchHi)
        return;
    const uint32_t k = g_outside.fetch_add(1);
    if (k < 16)
    {
        g_outsideAt[k] = address;
        g_outsideSize[k] = size;
    }
}
}
#endif

namespace roam { namespace merge
{

namespace
{

namespace cp = ug2::native::carparts;
namespace nm = ug2::native::normals;
namespace pk = ug2::native::packs;
using x86::reg32;

const reg32 RideSize = 0x8f0;                       // the bytes SetRideInfo copies of a ride
const reg32 Parts = 0x590, Shown = 0x838;           // ride: CarPart* by slot, a slot's model drawn
const reg32 Filter = pk::SolidFilter, FilterSize = 0x2000;
const int Slots = 0x3f, Lods = 4, MaxPacks = 1024;

bool in(reg32 a, reg32 n)
{
    return a >= 0x1000 && win32::MemMap::isGuestRange(a, n);
}

// This thread's instructions so far (Mac DEV_TOOLS; else 0).
uint64_t threadInsns()
{
#if defined(__APPLE__) && defined(DEV_TOOLS)
    uint64_t counts[2] = {};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    syscall(186, 1, counts, sizeof(counts));
#pragma clang diagnostic pop
    return counts[0];
#else
    return 0;
#endif
}

struct Pack
{
    reg32 node, table, count;
};

struct Model
{
    reg32 hash, solid;
    bool any;
};

namespace pa = ug2::native::physics_ahead;

// The cars' thread's guest memory (MemMap High): a thread block, two ride copies, 0x5B5AB0's scratch, a stack.
struct Guest
{
    static const reg32 Copy = 0x900, Curve = 0x200, StackSize = 0x10000;
    win32::MemMap* map = nullptr;
    win32::WinApplication* app = nullptr;
    reg32 teb = 0, copy = 0, source = 0, curve = 0, top = 0;
    x86::CPU cpu;

    // Game thread.
    bool make()
    {
        if (map)
            return true;
        app = static_cast<win32::WinApplication*>(roam_vita_app());
        if (!app)
            return false;
        map = win32::MemMap::tryCreate(win32::teb::Size + 2 * Copy + Curve + StackSize, win32::MemMap::High,
                                       pf::perf::Alloc(0));
        if (!map)
            return false;
        teb = map->getBlockStart();
        copy = teb + win32::teb::Size;
        source = copy + Copy;
        curve = source + Copy + 0x10;
        top = map->getBlockStart() + map->getBlockSize();
        std::memset(rc::host(teb), 0, win32::teb::Size);
        rc::st32(teb + win32::teb::ExceptionList, 0xffffffffu);
        rc::st32(teb + win32::teb::StackBase, top);
        rc::st32(teb + win32::teb::StackLimit, source + Copy + Curve);
        rc::st32(teb + win32::teb::Self, teb);
        rc::st32(teb + win32::teb::ProcessId, win32::teb::GuestProcessId);
        return true;
    }

    // A thiscall to guest code outside the execution lock.
    bool call(void (*fn)(win32::WinApplication*, x86::CPU&), reg32 self, std::initializer_list<reg32> args)
    {
        cpu.init(teb, 0);
        const reg32 back = top - 64;
        reg32 at = back - 4 * reg32(args.size());
        for (reg32 a : args)
        {
            rc::st32(at, a);
            at += 4;
        }
        at = back - 4 * reg32(args.size()) - 4;
        rc::st32(at, 0);
        cpu.esp = at;
        cpu.ecx = self;
        cpu.eax = cpu.edx = cpu.ebx = cpu.esi = cpu.edi = cpu.ebp = 0;
        fn(app, cpu);
        return !cpu.terminate;
    }
};

Guest& guest()
{
    static Guest value;
    return value;
}

struct MergeJob : work::Job
{
    MergeJob() : Job(&make, ROAM_WORK_MERGE) {}

    reg32 ride = 0, target = 0;                     // the ride asked for, the car's RideInfo it goes into
    bool posted = false, ok = false, physics = false, physicsOk = false;
    int why = 0;                                    // the rebuilds not done: the call that failed, 4 recorder
    uint32_t generation = 0, lookups = 0;
    uint8_t bytes[RideSize];
    uint8_t before[Guest::Copy], source[Guest::Copy];   // the car's RideInfo now, the ride (pointers as they are)
    pa::Plan physicsPlan;
    uint8_t filter[FilterSize];
    std::vector<Pack> packs;
    Model models[Slots][2][Lods];
    nm::Plan plan;
    nm::Merge scratch;

    uint64_t insns = 0;                             // Mac, DEV_TOOLS: the job's own instructions

    static void make(work::Job* job)
    {
        MergeJob* j = static_cast<MergeJob*>(job);
        const uint64_t before = threadInsns();
        j->predict();
        j->insns = threadInsns() - before;
    }

    reg32 part(int slot) const
    {
        reg32 v;
        std::memcpy(&v, bytes + Parts + 4 * reg32(slot), 4);
        return v;
    }

    // 0x43DB80: the string's hash continued from h.
    static bool hash(reg32 s, reg32& h)
    {
        for (reg32 i = 0; i < 1024; ++i)
        {
            if (!in(s + i, 1))
                return false;
            const reg32 c = rc::ld8(s + i);
            if (!c)
                return true;
            h = h * 0x21 + c;
        }
        return false;
    }

    // 0x61B500 (0xEBB03E66, 0): a part's attribute, default 0.
    static bool attribute(reg32 part, reg32 table, reg32& v)
    {
        v = 0;
        const reg32 idx = rc::ld16(part + 0xa);
        if (idx == 0xffff)
            return true;
        const reg32 list = rc::ld32(table + 0x14) + 2 * idx, attrs = rc::ld32(table + 0x1c);
        if (!in(list, 2))
            return false;
        const int n = int16_t(rc::ld16(list));
        if (n > 0 && !in(list, 2 + 2 * reg32(n)))
            return false;
        for (int c = 0; c < n; ++c)
        {
            const reg32 e = attrs + reg32(int32_t(int16_t(rc::ld16(list + 2 + 2 * reg32(c))))) * 8;
            if (!in(e, 8))
                return false;
            if (rc::ld32(e) == 0xebb03e66u)
            {
                v = rc::ld32(e + 4);
                return true;
            }
        }
        return true;
    }

    // 0x48DF90 (hash, 0) on the copied pack list.
    bool lookup(reg32 h, reg32& solid)
    {
        solid = 0;
        ++lookups;
        if (!filter[h & (FilterSize - 1)])
            return true;
        for (size_t i = 0; i < packs.size(); ++i)
        {
            const Pack p = packs[i];
            if (p.table && int32_t(p.count) > 0 && (p.count > pk::MaxCount || !in(p.table, p.count * 8)))
                return false;
            const reg32 entry = pk::find(h, p.table, p.count, 8);
            if (entry && rc::ld32(entry + 4))
            {
                solid = rc::ld32(entry + 4);
                packs.erase(packs.begin() + long(i));
                packs.insert(packs.begin(), p);
                return true;
            }
        }
        return true;
    }

    // 0x634800's models of each slot, k and level of detail.
    bool models_()
    {
        std::memset(models, 0, sizeof(models));
        const reg32 table = rc::ld32(cp::Table), names = rc::ld32(cp::Names);
        if (!in(table, 0x30))
            return false;
        for (int slot = 0; slot < Slots; ++slot)
        {
            const reg32 p = part(slot);
            if (!p || (slot >= 0x23 && slot <= 0x2e))
                continue;
            if (!in(p, 0x10))
                return false;
            for (int k = 0; k < 2; ++k)
                for (int lod = 0; lod < Lods; ++lod)
                {
                    const reg32 idx = rc::ld16(p + 0xc);
                    if (idx == 0xffff)
                        continue;
                    const reg32 entry = rc::ld32(table + 0x2c) + idx * 36;
                    if (!in(entry, 36))
                        return false;
                    const reg32 kind = rc::ld8(p + 6);
                    reg32 seed = 0xffffffffu;
                    if (kind == 1)
                    {
                        const reg32 at = names + 4 * reg32(rc::ld8(p + 7));
                        if (!in(at, 4))
                            return false;
                        seed = rc::ld32(at);
                    }
                    else if (kind != 0 && !attribute(p, table, seed))
                        return false;
                    const reg32 name = rc::ld32(entry + 4 + 4 * reg32(k * 4 + lod));
                    reg32 h = 0;
                    if (name == 0xffffffffu)
                        h = 0;
                    else if (!rc::ld8(entry))
                        h = name;
                    else
                    {
                        h = seed;
                        const reg32 prefix = rc::ld16(entry + 2);
                        if (prefix != 0xffff && !hash(rc::ld32(table + 0xc) + prefix * 4, h))
                            return false;
                        if (!hash(name, h))
                            return false;
                        h = h * 0x21 + '_';
                        h = h * 0x21 + reg32('A' + lod);
                    }
                    if (!h)
                        continue;
                    reg32 solid;
                    if (!lookup(h, solid))
                        return false;
                    Model& m = models[slot][k][lod];
                    if (solid)
                        m = Model{h, solid, true};
                    else if (lod > 0)
                        m = models[slot][k][lod - 1];
                }
        }
        return true;
    }

    // CarRenderInfo's constructor 0x638C80: one level's 0x488F10 list.
    void list(int lod, reg32* solids) const
    {
        static const uint8_t drawn[0x19] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 0, 1, 1};
        std::memset(solids, 0, sizeof(reg32) * 0x7e);
        for (int k = 0; k < 2; ++k)
            for (int slot = 0; slot < 0x19; ++slot)
            {
                const Model& m = models[slot][k][lod];
                if (!m.any || !drawn[slot])
                    continue;
                if (lod > 0)
                {
                    const Model& before = models[slot][k][lod - 1];
                    if (!before.any || before.hash == m.hash)
                        continue;
                }
                if (bytes[Shown + reg32(slot)])
                    solids[slot * 2 + k] = m.solid;
            }
    }

    // Pointers into the RideInfo or ride moved to the copies.
    reg32 toCopy(const Guest& g, reg32 v) const
    {
        if (v - target < Guest::Copy)
            return v - target + g.copy;
        if (v - ride < Guest::Copy)
            return v - ride + g.source;
        return v;
    }

    void place(const Guest& g, reg32 at, const uint8_t* bytes_) const
    {
        for (reg32 o = 0; o < Guest::Copy; o += 4)
        {
            reg32 v;
            std::memcpy(&v, bytes_ + o, 4);
            rc::st32(at + o, toCopy(g, v));
        }
    }

    // SetRideInfo's 0x413440, 0x5B5350 and 0x639CE0's 0x5B4FC0 on copies.
    bool rebuild()
    {
        Guest& g = guest();
        physicsPlan.n = physicsPlan.next = 0;
        physicsPlan.taken = physicsPlan.missed = 0;
        physicsPlan.ride = target;
        place(g, g.copy, before);
        place(g, g.source, source);
        pa::Recorder r;
        r.copy = g.copy;
        r.ride = target;
        r.source = g.source;
        r.sourceLive = ride;
        r.plan = &physicsPlan;
        pa::recorder() = &r;
        pa::scratch() = g.curve;
#ifdef DEV_TOOLS
        dev::carTimeAway() = true;
#endif
        why = 0;
        const bool done = (g.call(ug2::sub_413440, g.copy, {g.source}) || (why = 1, false)) &&
                          (g.call(ug2::sub_5b5350, g.copy + 0x10, {1}) || (why = 2, false)) &&
                          (g.call(ug2::sub_5b4fc0, g.copy + 0x10, {1, 1, 1}) || (why = 3, false));
        if (done && r.failed)
            why = 4;
#ifdef DEV_TOOLS
        dev::carTimeAway() = false;
#endif
        pa::recorder() = nullptr;
        pa::scratch() = 0;
        return done && !r.failed;
    }

    void merges()
    {
        ok = models_();
        if (!ok)
            return;
        reg32 solids[0x7e];
        for (int lod = 0; lod < Lods; ++lod)
        {
            list(lod, solids);
            nm::work(plan.calls[lod], scratch, solids, 0x7e);
        }
        plan.n = Lods;
    }

    void predict()
    {
        lookups = 0;
        plan.n = 0;
#ifdef NFSU_STORE_WATCH
        const win32::MemMap* map = guest().map;
        rc::g_watchLo = map ? map->getBlockStart() : 0;
        rc::g_watchHi = map ? map->getBlockStart() + map->getBlockSize() : 0;
        rc::t_watching = true;
#endif
        physicsOk = physics && rebuild();
        merges();
#ifdef NFSU_STORE_WATCH
        rc::t_watching = false;
#endif
    }
};

std::vector<std::unique_ptr<MergeJob>> s_jobs;
bool s_hooked;
MergeJob* s_using;
struct
{
    uint32_t posted, used, stale, failed, late, rides, taken, missed, physics, rebuilds, rebuildsMissed, physicsFailed[8];
    uint64_t us, queued, insns;
} s_count;

MergeJob* jobOf(reg32 ride, bool make)
{
    for (auto& j : s_jobs)
        if (j->ride == ride)
            return j.get();
    if (!make)
        return nullptr;
    s_jobs.emplace_back(new MergeJob);
    s_jobs.back()->ride = ride;
    return s_jobs.back().get();
}

void quiet()
{
    for (auto& j : s_jobs)
        if (j->posted)
            work::wait(j.get());
}

// Not with Unlimiter's track widths or a shadow compare.
bool physicsUsable()
{
#ifdef NFSU_NATIVE_SHADOW
    if (ug2::native::shadow::enabled())
        return false;
#endif
    return NFSU_DEV_BOOL_CACHED("free_roam_physics_ahead", true) && !ug2::modrt::unlExtraCustomization && guest().make();
}

bool usable()
{
    return NFSU_DEV_BOOL_CACHED("free_roam_merge_ahead", true) && NFSU_NATIVE("sub_488f10_native") && cp::watching() &&
           pk::enabled();
}

void said()
{
    const uint32_t n = s_count.rides;
    if (n % 16 != 0)
        return;
    const uint32_t ran = s_count.used ? s_count.used : 1;
    pf::logInfo("[roam] merges ahead: %u rides posted, %u used (%u stale, %u not worked out, %u not done in time), %u "
                "merges taken, %u not (their inputs changed); %.3f ms a ride on the cars' thread (queued %.3f), %.0f K insns",
                unsigned(s_count.posted), unsigned(s_count.used), unsigned(s_count.stale), unsigned(s_count.failed),
                unsigned(s_count.late),
                unsigned(s_count.taken), unsigned(s_count.missed), s_count.us / 1e3 / ran, s_count.queued / 1e3 / ran,
                double(s_count.insns) / 1e3 / ran);
    pf::logInfo("[roam] physics ahead: %u rides, %u rebuilds taken, %u not (their inputs changed); not worked out: copy %u, "
                "first rebuild %u, second %u, recorder %u", unsigned(s_count.physics), unsigned(s_count.rebuilds),
                unsigned(s_count.rebuildsMissed), unsigned(s_count.physicsFailed[1]), unsigned(s_count.physicsFailed[2]),
                unsigned(s_count.physicsFailed[3]), unsigned(s_count.physicsFailed[4]));
#ifdef NFSU_STORE_WATCH
    const uint32_t outside = rc::g_outside.load();
    pf::logInfo("[roam] store watch: %u guest stores of the cars' thread outside its memory", unsigned(outside));
    for (uint32_t k = 0; k < outside && k < 16; ++k)
        pf::logInfo("[roam] store watch: 0x%08x, %u bytes", unsigned(rc::g_outsideAt[k]), unsigned(rc::g_outsideSize[k]));
#endif
}

}

}}

extern "C" {

int roam_merge_post(uint32_t ride, uint32_t car)
{
    using namespace roam::merge;
    if (!usable() || !in(ride, Guest::Copy) || !in(car, 0x18))
        return 0;
    const reg32 target = rc::ld32(car + 0x14) + 0x10;
    if (!in(target, Guest::Copy))
        return 0;
    if (!s_hooked)
    {
        cp::onChange(&quiet);
        s_hooked = true;
    }
    MergeJob* j = jobOf(ride, true);
    if (j->posted && !roam::work::ended(j))
        return 0;
    j->generation = cp::generation().load(std::memory_order_acquire);
    j->target = target;
    j->physics = physicsUsable();
    std::memcpy(j->bytes, rc::host(ride), RideSize);
    std::memcpy(j->source, rc::host(ride), Guest::Copy);
    std::memcpy(j->before, rc::host(target), Guest::Copy);
    std::memcpy(j->filter, rc::host(Filter), FilterSize);
    j->packs.clear();
    const reg32 head = pk::SolidList;
    for (reg32 node = rc::ld32(head); node != head; node = rc::ld32(node))
    {
        if (!in(node, 0x78) || j->packs.size() >= size_t(MaxPacks))
            return 0;
        j->packs.push_back(Pack{node, rc::ld32(node + 0x74), rc::ld32(node + 0xc)});
    }
    j->done.store(false, std::memory_order_relaxed);
    j->begun.store(false, std::memory_order_relaxed);
    j->next = nullptr;
    j->posted = true;
    ++s_count.posted;
    roam::work::post(j);
    return 1;
}

int roam_merge_busy(uint32_t ride)
{
    const roam::merge::MergeJob* j = roam::merge::jobOf(ride, false);
    return j && j->posted && !roam::work::ended(j);
}

void roam_merge_begin(uint32_t ride, uint32_t car)
{
    using namespace roam::merge;
    nm::plan() = nullptr;
    pa::plan() = nullptr;
    s_using = nullptr;
    MergeJob* j = jobOf(ride, false);
    if (!j || !j->posted)
        return;
    ++s_count.rides;
    if (!roam::work::ended(j))
    {
        ++s_count.late;
        return;
    }
    j->posted = false;
    if (!j->ok)
    {
        ++s_count.failed;
        return;
    }
    if (j->generation != cp::generation().load(std::memory_order_acquire) || std::memcmp(j->bytes, rc::host(ride), RideSize))
    {
        ++s_count.stale;
        return;
    }
    ++s_count.used;
    s_count.us += j->us();
    s_count.queued += j->queued();
    s_count.insns += j->insns;
    for (bool& u : j->plan.used)
        u = false;
    nm::plan() = &j->plan;
    if (j->physics && !j->physicsOk)
        ++s_count.physicsFailed[j->why & 7];
    if (j->physicsOk && in(car, 0x18) && rc::ld32(car + 0x14) + 0x10 == j->target)
    {
        j->physicsPlan.next = 0;
        j->physicsPlan.taken = j->physicsPlan.missed = 0;
        pa::plan() = &j->physicsPlan;
        ++s_count.physics;
    }
    s_using = j;
}

void roam_merge_end(void)
{
    using namespace roam::merge;
    if (s_using)
    {
        for (int k = 0; k < s_using->plan.n; ++k)
            if (s_using->plan.used[k])
                ++s_count.taken;
            else if (s_using->plan.calls[k].count)
                ++s_count.missed;
        if (pa::plan())
        {
            s_count.rebuilds += pa::plan()->taken;
            s_count.rebuildsMissed += uint32_t(pa::plan()->n) - pa::plan()->taken;
        }
        said();
    }
    nm::plan() = nullptr;
    pa::plan() = nullptr;
    s_using = nullptr;
}

int64_t roam_merge_wait_us(void)
{
    static const int64_t value = int64_t(NFSU_DEV_INT("free_roam_merge_wait_ms", 500)) * 1000;
    return value;
}

}
