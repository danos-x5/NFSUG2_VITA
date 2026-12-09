// Other players' rides for roam_game.c's build_ride (ridework.h): the parts built natively on a copy of the ride, on the
// cars' thread (carwork.h) or the game thread, checked against the guest's way with the shadow compare.

#include "carwork.h"
#include "ridework.h"
#include "../ug2/mods_runtime.h"
#include "../ug2/native/ridebuild.h"
#include "../ug2/native/shadow.h"

#include <platform/log.h>
#include <platform/switches.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

extern "C" uint32_t roam_vita_call(uint32_t fn, uint32_t ecx, uint32_t edx, int n, const uint32_t* args);
extern "C" int roam_vita_committed(uint32_t a);

namespace roam { namespace ride
{

namespace
{

namespace cp = ug2::native::carparts;
using x86::reg32;

// One ride's job: its inputs as asked, the ride after RideInfo::Init (before) and as built (after).
struct RideJob : work::Job
{
    RideJob() : Job(&make, ROAM_WORK_RIDE) {}

    reg32 ride = 0;
    bool posted = false;
    uint32_t generation = 0;
    cp::Flow flow = {};
    cp::RideOrder order = {};
    rc_carcfg asked = {};
    char why[96] = {0};
    uint8_t before[cp::RideSize], after[cp::RideSize];
    cp::RideMade made = {};

    static void make(work::Job* job)
    {
        RideJob* j = static_cast<RideJob*>(job);
        static cp::Index groups;
        memcpy(j->after, j->before, sizeof(j->after));
        cp::buildRide(j->after, j->ride, j->order, j->flow, groups, j->made);
    }
};

std::vector<std::unique_ptr<RideJob>> s_jobs;
bool s_hooked;
struct
{
    uint32_t posted, taken, dropped, now, kept, compared, mismatches;
    uint64_t us, queued;
} s_count;

RideJob* jobOf(reg32 ride, bool make)
{
    for (auto& j : s_jobs)
        if (j->ride == ride)
            return j.get();
    if (!make)
        return nullptr;
    s_jobs.emplace_back(new RideJob);
    s_jobs.back()->ride = ride;
    return s_jobs.back().get();
}

// Before the database changes: no job may still read it.
void quiet()
{
    for (auto& j : s_jobs)
        if (j->posted)
            work::wait(j.get());
}

// The inputs build_ride reads of cc.
bool sameAsk(const rc_carcfg& a, const rc_carcfg& b)
{
    if (a.type_hash != b.type_hash || strcmp(a.type_name, b.type_name) || memcmp(a.ride_b, b.ride_b, 4) ||
        a.has_perf != b.has_perf || memcmp(a.perf, b.perf, sizeof(a.perf)) || a.n_parts != b.n_parts)
        return false;
    for (int i = 0; i < a.n_parts; ++i)
        if (a.part[i].slot != b.part[i].slot || a.part[i].key != b.part[i].key || a.part[i].owner != b.part[i].owner)
            return false;
    return true;
}

bool usable()
{
    return !ug2::modrt::unlExtraCustomization && cp::watching() && NFSU_NATIVE("sub_637040_native") &&
           NFSU_NATIVE("sub_61bcd0_native") && NFSU_NATIVE("sub_61b980_native") && NFSU_NATIVE("sub_61bc80_native") &&
           NFSU_NATIVE("sub_6101e0_native") && NFSU_DEV_BOOL_CACHED("stock_parts_update_once", true);
}

void order(cp::RideOrder& o, reg32 type, const rc_carcfg* cc, bool stock)
{
    o.type = type;
    o.stock = stock;
    o.count = stock ? 0 : cc->n_parts;
    for (int i = 0; i < o.count; ++i)
    {
        o.part[i].slot = cc->part[i].slot;
        o.part[i].key = cc->part[i].key;
        o.part[i].owner = cc->part[i].owner;
    }
    memcpy(o.look, cc->ride_b, 4);
}

void put(const RideJob& j, int* missing, char* miss, int misslen)
{
    memcpy(rc::host(j.ride), j.after, cp::RideSize);
    rc::st32(cp::Pair, j.made.pair[0]);
    rc::st32(cp::Pair + 4, j.made.pair[1]);
    *missing = j.order.stock ? 0 : j.made.missing;
    snprintf(miss, size_t(misslen), "%s", j.made.miss);
    s_count.kept += j.made.kept;
}

#ifdef NFSU_NATIVE_SHADOW
const uint32_t RideStock = 0x637040, GetCarPart = 0x61b980, PartsOn = 0x61bcd0;

bool ok(uint32_t a, uint32_t n)
{
    return a && roam_vita_committed(a) && roam_vita_committed(a + n);
}

// build_ride's guest way from before, guest bodies only; the native result j.after is compared with it, which stays.
void verify(const RideJob& j, int missing)
{
    static const bool listed = [] {
        const std::string only = "," + std::string(NFSU_DEV_STRING("native_shadow_only", "")) + ",";
        return only == ",," || only.find(",ride_build,") != std::string::npos;
    }();
    if (!ug2::native::shadow::enabled() || !listed)
        return;
    const ug2::native::shadow::GuestOnly guestOnly;
    memcpy(rc::host(j.ride), j.before, cp::RideSize);
    const uint32_t zero = 0;
    roam_vita_call(RideStock, j.ride, 0, 1, &zero);
    int guestMissing = missing;
    if (!j.order.stock)
    {
        uint32_t want[cp::SlotCount] = {0};
        uint8_t named[cp::SlotCount] = {0};
        guestMissing = 0;
        const uint32_t owners = ok(cp::Names, 3) ? rc::ld32(cp::Names) : 0;
        for (int k = 0; k < j.order.count; ++k)
        {
            const uint32_t sl = j.order.part[k].slot, key = j.order.part[k].key;
            uint32_t found = 0, prev = 0;
            for (int tries = 0; key && tries < 6; ++tries)
            {
                const uint32_t a[5] = {j.order.type, sl, key, prev, 0xffffffffu};
                const uint32_t p = roam_vita_call(GetCarPart, cp::Database, 0, 5, a);
                if (!p || !ok(p, 0xe))
                    break;
                const uint32_t at = owners + 4 * rc::ld8(p + 7);
                if (!owners || (ok(at, 3) ? rc::ld32(at) : 0) == j.order.part[k].owner)
                {
                    found = p;
                    break;
                }
                prev = p;
            }
            named[sl] = 1;
            if (found)
                want[sl] = found;
            else if (key)
                ++guestMissing;
        }
        for (uint32_t sl = 0; sl < cp::SlotCount; ++sl)
            if (named[sl] && want[sl])
                rc::st32(j.ride + cp::PartsAt + 4 * sl, want[sl]);
            else if (!named[sl])
                rc::st32(j.ride + cp::PartsAt + 4 * sl, 0);
        for (int i = 0; i < 4; ++i)
            rc::st8(j.ride + 4 + uint32_t(i), j.order.look[i]);
        roam_vita_call(PartsOn, j.ride, 0, 0, nullptr);
    }
    const uint8_t* guest = rc::host(j.ride);
    int first = -1;
    for (uint32_t o = 0; o < cp::RideSize && first < 0; ++o)
        if (guest[o] != j.after[o])
            first = int(o);
    const bool pairDiffers = rc::ld32(cp::Pair) != j.made.pair[0] || rc::ld32(cp::Pair + 4) != j.made.pair[1];
    const bool bad = first >= 0 || pairDiffers || (!j.order.stock && guestMissing != j.made.missing);
    ++s_count.compared;
    if (bad && ++s_count.mismatches <= 5)
        pf::logInfo("shadow ride_build: mismatch, type %u, %d parts, kept %d: first byte +0x%x (native %02x guest %02x), "
                    "Pair %s, missing native %d guest %d",
                    unsigned(j.order.type), j.order.count, int(j.made.kept), unsigned(first < 0 ? 0 : first),
                    first < 0 ? 0u : unsigned(j.after[first]), first < 0 ? 0u : unsigned(guest[first]),
                    pairDiffers ? "differs" : "same", j.made.missing, guestMissing);
    if (s_count.compared % 16 == 0 || bad)
        pf::logInfo("shadow ride_build: %u compared, %u mismatches, %u from kept stock parts", unsigned(s_count.compared),
                    unsigned(s_count.mismatches), unsigned(s_count.kept));
}
#else
void verify(const RideJob&, int) {}
#endif

void said()
{
    cp::logStock();
    const uint32_t n = s_count.taken + s_count.now;
    static uint32_t last;
    if (n / 16 != last / 16)
    {
        last = n;
        const uint32_t ran = s_count.taken ? s_count.taken : 1;
        pf::logInfo("[roam] rides built natively: %u on the cars' thread (%u posted, %u dropped; %.3f ms a ride there, "
                    "queued %.3f), %u on the game thread, %u with kept stock parts", unsigned(s_count.taken),
                    unsigned(s_count.posted), unsigned(s_count.dropped), s_count.us / 1e3 / ran, s_count.queued / 1e3 / ran,
                    unsigned(s_count.now), unsigned(s_count.kept));
    }
}

}

}}

extern "C" {

void roam_ride_job(uint32_t ride, RoamJob* j)
{
    const roam::ride::RideJob* r = roam::ride::jobOf(ride, false);
    roam::work::state(r && r->posted ? r : nullptr, j);
}

int roam_ride_busy(uint32_t ride)
{
    const roam::ride::RideJob* j = roam::ride::jobOf(ride, false);
    return j && j->posted && !roam::work::ended(j);
}

int roam_ride_take(uint32_t ride, const rc_carcfg* cc, int* missing, char* miss, int misslen, char* why, int whylen)
{
    using namespace roam::ride;
    RideJob* j = jobOf(ride, false);
    if (!j || !j->posted || !roam::work::ended(j))
        return 0;
    j->posted = false;
    if (!sameAsk(j->asked, *cc) || j->generation != cp::generation().load(std::memory_order_acquire) ||
        j->flow.state != cp::flowNow().state ||
        j->flow.hidden != cp::flowNow().hidden || memcmp(rc::host(ride), j->before, cp::RideSize))
    {
        ++s_count.dropped;
        return 0;
    }
    s_count.us += j->us();
    s_count.queued += j->queued();
    if (j->made.strayed)
        return -1;
    put(*j, missing, miss, misslen);
    snprintf(why, size_t(whylen), "%s", j->why);
    ++s_count.taken;
    verify(*j, *missing);
    said();
    return 1;
}

int roam_ride_parts(uint32_t ride, uint32_t type, const rc_carcfg* cc, int stock, int later, int* missing, char* miss,
                    int misslen, const char* why)
{
    using namespace roam::ride;
    if (!usable())
        return 0;
    if (!s_hooked)
    {
        cp::onChange(&quiet);
        s_hooked = true;
    }
    RideJob* j = jobOf(ride, true);
    if (j->posted)
        roam::work::wait(j);
    j->posted = false;
    j->generation = cp::generation().load(std::memory_order_acquire);
    j->flow = cp::flowNow();
    j->asked = *cc;
    snprintf(j->why, sizeof(j->why), "%s", why);
    order(j->order, type, cc, stock != 0);
    memcpy(j->before, rc::host(ride), cp::RideSize);
    if (later && NFSU_DEV_BOOL_CACHED("free_roam_ride_thread", true))
    {
        j->done.store(false, std::memory_order_relaxed);
        j->next = nullptr;
        j->posted = true;
        ++s_count.posted;
        roam::work::post(j);
        return ROAM_RIDE_LATER;
    }
    static cp::Index& groups = cp::index();
    memcpy(j->after, j->before, sizeof(j->after));
    cp::buildRide(j->after, ride, j->order, j->flow, groups, j->made);
    if (j->made.strayed)
        return 0;
    put(*j, missing, miss, misslen);
    ++s_count.now;
    verify(*j, *missing);
    said();
    return 1;
}

}
