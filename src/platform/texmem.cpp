// Texture memory policy (texmem.h).

#include <platform/texmem.h>

namespace pf { namespace texmem {

namespace
{

Tag s_current;
SlotKindOf s_slotKind = nullptr;
const uint64_t LogGapUs = 60000000;

}

Tag current()
{
    return s_current;
}

void set(const Tag& tag)
{
    s_current = tag;
}

uint32_t order(const Tag& tag, bool target, bool placeholder, bool mainPool, uint32_t cdramRoom, uint32_t reserve,
               Pool* out)
{
    uint32_t n = 0;
    const bool mainFirst = mainPool && tag.owner == OwnerCar && !target && cdramRoom < reserve;
    if (mainFirst)
        out[n++] = PoolMain;
    out[n++] = PoolCdram;
    if (mainPool && !mainFirst)
        out[n++] = PoolMain;
    if (placeholder && !target)
        out[n++] = PoolHost;
    return n;
}

void Counts::add(const Tag& tag, uint8_t pool, uint32_t bytes)
{
    ownerBytes[tag.owner < Owners ? tag.owner : OwnerGame] += bytes;
    if (tag.owner == OwnerCar && tag.slot >= 0 && tag.slot < Slots)
        slotBytes[tag.slot] += bytes;
    if (pool < Pools)
    {
        poolBytes[pool] += bytes;
        ++poolCount[pool];
    }
}

void Counts::remove(const Tag& tag, uint8_t pool, uint32_t bytes)
{
    ownerBytes[tag.owner < Owners ? tag.owner : OwnerGame] -= bytes;
    if (tag.owner == OwnerCar && tag.slot >= 0 && tag.slot < Slots)
        slotBytes[tag.slot] -= bytes;
    if (pool < Pools)
    {
        poolBytes[pool] -= bytes;
        --poolCount[pool];
    }
}

void setSlotKinds(SlotKindOf fn)
{
    s_slotKind = fn;
}

bool unshownCar(const Tag& tag)
{
    return tag.owner == OwnerCar && tag.slot >= 0 && s_slotKind && s_slotKind(tag.slot) != SlotShown;
}

void split(const Counts& counts, uint32_t out[Splits])
{
    for (uint32_t i = 0; i < Splits; ++i)
        out[i] = 0;
    out[SplitGame] = counts.ownerBytes[OwnerGame];
    out[SplitUi] = counts.ownerBytes[OwnerUi];
    out[SplitTargets] = counts.ownerBytes[OwnerTarget];
    uint32_t slotted = 0;
    for (int slot = 0; slot < Slots; ++slot)
    {
        const uint32_t bytes = counts.slotBytes[slot];
        slotted += bytes;
        const int kind = s_slotKind ? s_slotKind(slot) : SlotOther;
        out[kind == SlotShown ? SplitShown : kind == SlotAhead ? SplitAhead : kind == SlotKept ? SplitKept
                                                                                               : SplitCarsOther] += bytes;
    }
    out[SplitCarsOther] += counts.ownerBytes[OwnerCar] - slotted;
}

bool FallbackLog::note(uint8_t pool, uint32_t size, const Tag& tag, uint64_t nowUs)
{
    ++count;
    bytes += size;
    largest = size > largest ? size : largest;
    cars += tag.owner == OwnerCar ? 1 : 0;
    host += pool == PoolHost ? 1 : 0;
    return !logged || nowUs - lastUs >= LogGapUs;
}

void FallbackLog::reset(uint64_t nowUs)
{
    count = bytes = largest = cars = host = 0;
    lastUs = nowUs;
    logged = true;
}

}}
