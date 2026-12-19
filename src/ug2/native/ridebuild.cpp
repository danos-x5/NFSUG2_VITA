// RideInfo stock parts and UpdatePartsEnabled natively on a ride or a copy of it, their kept results, and other
// players' rides built off the game thread.

#include <native/ridebuild.h>

#include <platform/log.h>
#include <platform/switches.h>

#include <cstdio>

namespace ug2 { namespace native { namespace carparts {

namespace
{

const reg32 Excludes = 0xe80a3b62, SlotNames = 0x80333c, SlotOffsets = 0x802de8, Attributes = 0x8a1cc8,
            Kits = 0x7a8cd4, Spoiler = 0x68c;

// bStringHash2 0x43DB80.
reg32 hash2(reg32 at, reg32 h)
{
    for (reg32 c; (c = rc::ld8(at)) != 0; ++at)
        h = h * 33 + c;
    return h;
}

reg32 length(reg32 at)
{
    reg32 n = 0;
    while (rc::ld8(at + n))
        ++n;
    return n;
}

// First attribute with this key (0: any), its place, edx.
reg32 find(reg32 part, reg32 key, reg32& edx, reg32* at = nullptr)
{
    const reg32 cx = rc::ld16(part + 0xa);
    if (cx == 0xffff)
        return 0;
    const reg32 table = rc::ld32(Attributes), list = rc::ld32(table + 0x14) + 2 * cx;
    edx = table;
    const int32_t n = int16_t(rc::ld16(list));
    const reg32 attrs = rc::ld32(table + 0x1c);
    for (int32_t i = 0; i < n; ++i)
    {
        edx = attrs + 8 * reg32(int32_t(int16_t(rc::ld16(list + 2 + 2 * i))));
        if (key == 0 || rc::ld32(edx) == key)
        {
            if (at)
                *at = reg32(i);
            return edx;
        }
    }
    return 0;
}

// sub_60fef0 (thiscall part; key, previous attribute): the next attribute with this key (0: any), ecx and edx.
reg32 nextAttribute(reg32 part, reg32 key, reg32 prev, reg32& ecx, reg32& edx)
{
    const reg32 cx = rc::ld16(part + 0xa);
    ecx = part;
    if (cx == 0xffff)
        return 0;
    edx = prev;
    const reg32 table = rc::ld32(Attributes), list = rc::ld32(table + 0x14) + 2 * cx;
    const int32_t n = int16_t(rc::ld16(list));
    int32_t i = 0;
    if (prev != 0)
    {
        if (n > 0)
        {
            const reg32 attrs = rc::ld32(table + 0x1c);
            for (;;)
            {
                const reg32 at = attrs + 8 * reg32(int32_t(int16_t(rc::ld16(list + 2 * reg32(i) + 2))));
                ++i;
                if (edx == at || i >= n)
                    break;
            }
        }
        if (i == n)
        {
            ecx = reg32(i);
            return 0;
        }
    }
    ecx = reg32(i);
    if (i >= n)
        return 0;
    const reg32 attrs = rc::ld32(table + 0x1c);
    edx = list + 2 * reg32(i) + 2;
    for (;;)
    {
        const reg32 at = attrs + 8 * reg32(int32_t(int16_t(rc::ld16(edx))));
        if (key == 0 || rc::ld32(at) == key)
            return at;
        ++i;
        edx += 2;
        ecx = reg32(i);
        if (i >= n)
            return 0;
    }
}

bool kept(reg32 slot)
{
    return !(slot >= 0x61 && slot <= 0x68) && slot != 0x19;
}

class Update
{
public:
    Update(Ride& ride, const Ctx& ctx, const Flow& flow, reg32 frame, reg32 edx)
        : ride(ride), ctx(ctx), flow(flow), frame(frame), edx(edx) {}
    Regs run();

private:
    void set(reg32 at, reg32 value) { ride.st32(at, value); }
    void show(reg32 at, uint8_t on) { ride.st8(at, on); }
    reg32 fetch(reg32 slot, reg32 key)
    {
        const Regs r = getCarPart(Database, ride.ld32(0), slot, key, 0, 0xffffffffu, nullptr, ctx);
        edx = r.edx;
        return r.eax;
    }
    reg32 print(reg32 format, reg32 name, reg32 n);
    void excludes(reg32 of);
    void doors(reg32 of);

    Ride& ride;
    const Ctx& ctx;
    const Flow& flow;
    const reg32 frame;
    reg32 edx;
};

// bSPrintf 0x4400D0 (a %s and a %d) into the guest's buffer at frame + 0x18, then its hash.
reg32 Update::print(reg32 format, reg32 name, reg32 n)
{
    char text[0x80];
    reg32 len = 0;
    for (reg32 at = format; rc::ld8(at) && len < sizeof(text) - 12; ++at)
    {
        const char c = char(rc::ld8(at));
        if (c == '%' && rc::ld8(at + 1) == 's')
        {
            for (reg32 from = name; rc::ld8(from) && len < sizeof(text) - 12; ++from)
                text[len++] = char(rc::ld8(from));
            ++at;
        }
        else if (c == '%' && rc::ld8(at + 1) == 'd')
        {
            len += reg32(snprintf(text + len, sizeof(text) - len, "%d", int32_t(n)));
            ++at;
        }
        else
            text[len++] = c;
    }
    text[len] = 0;
    edx = frame + 0x18 + len;
    reg32 h = 0xffffffffu;
    for (reg32 i = 0; i < len; ++i)
        h = h * 33 + uint8_t(text[i]);
    return h;
}

void Update::excludes(reg32 of)
{
    reg32 at = 0, entry = find(of, Excludes, edx, &at);
    if (!entry)
        return;
    edx = at;
    while (entry)
    {
        const reg32 id = rc::ld32(entry + 4);
        reg32 k = 0;
        for (; k < SlotCount; ++k)
        {
            const reg32 name = rc::ld32(SlotNames + 8 * k);
            edx = name + length(name);
            if (hashString(name) == id)
                break;
        }
        if (k != 0x45)
            ride.poke8(rc::ld32(SlotOffsets + 8 * k) + VisibleAt, 0);
        reg32 ecx;
        entry = nextAttribute(of, Excludes, entry, ecx, edx);
    }
}

void Update::doors(reg32 of)
{
    static const reg32 Decals[] = { 0x7a8610, 0x7a85f0, 0x7a85d0, 0x7a85b0 }, Doors[] = { 0x7a8594, 0x7a858c, 0x7a8580, 0x7a8574, 0x7a8568, 0x7a855c };
    const uint8_t style = of ? rc::ld8(of + 5) : 0;
    const bool wide = (style >> 5) != 0;
    if (wide)
    {
        const reg32 name = ride.ld32(0) * 0x890 + rc::ld32(CarTypes), kit = style & 0x1f;
        const reg32 decal = print(0x7a862c, name, kit);
        for (reg32 k = 0; k < 4; ++k)
            set(0x67c + 4 * k, fetch(0x3b + k, hash2(Decals[k], decal)));
        const reg32 door = print(0x7a859c, name, kit);
        for (reg32 k = 0; k < 6; ++k)
            set(0x5d4 + 4 * k, fetch(0x11 + k, hash2(Doors[k], door)));
    }
    else
        for (reg32 k = 0; k < 6; ++k)
            set(0x5d4 + 4 * k, fetch(0x11 + k, 0));
    for (reg32 at : { 0x839u, 0x83au, 0x843u, 0x83du, 0x850u, 0x84fu })
        show(at, !wide);
    show(0x83e, wide);
    for (reg32 k = 0; k < 4; ++k)
    {
        show(0x86f + k, !wide);
        show(0x873 + k, wide);
    }
}

Regs Update::run()
{
    for (reg32 i = 0; i < SlotCount; ++i)
        show(VisibleAt + i, 1);
    for (reg32 slot = 0; slot < SlotCount; ++slot)
    {
        const reg32 of = ride.part(slot);
        if (of)
            excludes(of);
        switch (slot)
        {
        case 0xa1:
            if (of)
                show(StyleAt, rc::ld8(of + 5) >> 5);
            break;
        case 0x1d:
            if (flow.hidden)
                show(0x855, 0);
            break;
        case 9:
            if (const reg32 hood = ride.part(9))
            {
                const reg32 key = hashString(0x7a8638);
                edx = 0x7a8638 + 9;
                const reg32 entry = find(hood, key, edx);
                set(0x5f4, fetch(0x19, entry ? rc::ld32(entry + 4) : 0));
            }
            break;
        case 0xd:
            if (of && flow.state == 3)
                for (reg32 at : { 0x841u, 0x851u, 0x86cu, 0x845u })
                    show(at, 1);
            break;
        case 6:
            doors(of);
            break;
        }
    }
    return Regs{0xaa, 0xa9, edx};
}

}

Regs update(Ride& ride, const Ctx& ctx, const Flow& flow, reg32 frame, reg32 edx)
{
    return Update(ride, ctx, flow, frame, edx).run();
}

void kitHashes(reg32* kit)
{
    for (int i = 0; i < 4; ++i)
        kit[i] = hashString(Kits - 0x14 * reg32(i));
}

Regs stockParts(Ride& ride, reg32 flag, const Ctx& ctx, const Flow& flow, reg32 frame)
{
    const reg32 type = ride.ld32(0);
    Regs r = {}, last = {};
    bool any = false;
    for (reg32 slot = 0; slot < SlotCount; ++slot)
    {
        if ((slot >= 0x40 && slot <= 0x43) || (slot >= 0x61 && slot <= 0x98))
            continue;
        if (slot == 0x3f)
        {
            const reg32 key = rc::ld32(type * 0x890 + rc::ld32(CarTypes) + (flag ? 0x850 : 0x84c));
            r = getCarPart(Database, type, 0x3f, key, 0, 0xffffffffu, nullptr, ctx);
            if (!r.eax)
                continue;
            ride.st32(Spoiler, r.eax);
        }
        else
        {
            r = stockPart(type, slot, 0, ctx);
            if (!r.eax || !kept(slot))
                continue;
            ride.st32(PartsAt + 4 * slot, r.eax);
        }
        last = r;
        any = true;
    }
    reg32 kit[4];
    kitHashes(kit);
    for (reg32 slot = 0x4d; slot < 0x5d;)
        for (int i = 0; i < 4; ++i, ++slot)
        {
            r = getCarPart(Database, ride.ld32(0), slot, kit[i], 0, 0xffffffffu, nullptr, ctx);
            if (!kept(slot))
                continue;
            ride.st32(PartsAt + 4 * slot, r.eax);
            last = r;
            any = true;
        }
    if (!any)
        return r;
    return update(ride, ctx, flow, frame - 4 - 0x98, last.edx);
}

namespace
{

const int Kept = 256;

struct Entry
{
    uint32_t hash;
    StockKey key;
    StockResult result;
    uint64_t used;
};

struct Cache
{
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    Entry entries[Kept];
    int count = 0;
    uint64_t clock = 0;
    uint32_t hits = 0, misses = 0;

    void enter()
    {
        while (lock.test_and_set(std::memory_order_acquire)) {}
    }
    void leave() { lock.clear(std::memory_order_release); }
};

Cache& cache()
{
    static Cache* value = new Cache;
    return *value;
}

bool caching()
{
    return NFSU_DEV_BOOL_CACHED("stock_parts_cache", true);
}

// FNV-1a of the key's bytes, compared before the key itself.
uint32_t keyHash(const StockKey& key)
{
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&key);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof(key); ++i)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

}

StockKey stockKey(const Ride& ride, reg32 flag, const Flow& flow)
{
    StockKey k;
    memset(&k, 0, sizeof(k));
    k.generation = generation().load(std::memory_order_acquire);
    k.type = ride.ld32(0);
    k.flag = flag;
    k.flow = flow.state;
    k.hidden = flow.hidden;
    k.style = ride.ld8(StyleAt);
    memcpy(k.parts, ride.bytes + PartsAt, sizeof(k.parts));
    return k;
}

void takeResult(const Ride& ride, const reg32* pair, const Regs& regs, StockResult& out)
{
    memset(&out, 0, sizeof(out));
    memcpy(out.parts, ride.bytes + PartsAt, sizeof(out.parts));
    memcpy(out.visible, ride.bytes + VisibleAt, sizeof(out.visible));
    out.style = ride.ld8(StyleAt);
    out.pair[0] = pair ? pair[0] : rc::ld32(Pair);
    out.pair[1] = pair ? pair[1] : rc::ld32(Pair + 4);
    out.regs = regs;
}

void putResult(Ride ride, reg32* pair, const StockResult& in)
{
    memcpy(ride.bytes + PartsAt, in.parts, sizeof(in.parts));
    memcpy(ride.bytes + VisibleAt, in.visible, sizeof(in.visible));
    ride.st8(StyleAt, in.style);
    if (pair)
    {
        pair[0] = in.pair[0];
        pair[1] = in.pair[1];
    }
    else
    {
        rc::st32(Pair, in.pair[0]);
        rc::st32(Pair + 4, in.pair[1]);
    }
}

bool findStock(const StockKey& key, StockResult& out)
{
    if (!caching())
        return false;
    const uint32_t hash = keyHash(key);
    Cache& c = cache();
    c.enter();
    bool found = false;
    for (int i = 0; i < c.count && !found; ++i)
        if (c.entries[i].hash == hash && !memcmp(&c.entries[i].key, &key, sizeof(key)))
        {
            out = c.entries[i].result;
            c.entries[i].used = ++c.clock;
            found = true;
        }
    if (found)
        ++c.hits;
    else
        ++c.misses;
    c.leave();
    return found;
}

void keepStock(const StockKey& key, const StockResult& result)
{
    if (!caching())
        return;
    const uint32_t hash = keyHash(key);
    Cache& c = cache();
    c.enter();
    int at = 0;
    if (c.count < Kept)
        at = c.count++;
    else
        for (int i = 1; i < Kept; ++i)
            if (c.entries[i].used < c.entries[at].used)
                at = i;
    c.entries[at].hash = hash;
    c.entries[at].key = key;
    c.entries[at].result = result;
    c.entries[at].used = ++c.clock;
    c.leave();
}

void logStock()
{
    static uint32_t said = 0;
    Cache& c = cache();
    c.enter();
    const uint32_t hits = c.hits, looked = c.hits + c.misses;
    const int count = c.count;
    c.leave();
    if (looked / 64 == said / 64)
        return;
    said = looked;
    pf::logInfo("carparts: stock parts kept: %u hits of %u (%d of %d kept)", unsigned(hits), unsigned(looked), count, Kept);
}

namespace
{

// roam_game.c's find_part: the part with this key and owner (owners: the name table).
reg32 findPart(reg32 type, reg32 slot, reg32 key, reg32 owner, const Ctx& ctx)
{
    const reg32 owners = rc::ld32(Names);
    reg32 prev = 0;
    for (int tries = 0; tries < 6; ++tries)
    {
        const reg32 p = getCarPart(Database, type, slot, key, prev, 0xffffffffu, nullptr, ctx).eax;
        if (!p)
            return 0;
        if (!owners || rc::ld32(owners + 4 * rc::ld8(p + 7)) == owner)
            return p;
        prev = p;
    }
    return 0;
}

}

void buildRide(uint8_t* bytes, reg32 at, const RideOrder& order, const Flow& flow, Index& groups, RideMade& made)
{
    made.missing = 0;
    made.miss[0] = 0;
    made.kept = made.strayed = false;
    Ride ride = copyRide(at, bytes);
    const Ctx ctx = {&begin(groups), made.pair};
    const StockKey key = stockKey(ride, 0, flow);
    StockResult stock;
    if (findStock(key, stock))
    {
        putResult(ride, made.pair, stock);
        made.kept = true;
    }
    else
    {
        if (!onceExact(ride))
        {
            made.strayed = true;
            return;
        }
        const Regs r = stockParts(ride, 0, ctx, flow, 0);
        if (ride.strayed)
        {
            made.strayed = true;
            return;
        }
        takeResult(ride, made.pair, r, stock);
        keepStock(key, stock);
    }
    if (order.stock)
        return;
    reg32 want[SlotCount] = {0};
    uint8_t named[SlotCount] = {0};
    int written = 0;
    for (int k = 0; k < order.count; ++k)
    {
        const reg32 slot = order.part[k].slot, key = order.part[k].key;
        const reg32 found = key ? findPart(order.type, slot, key, order.part[k].owner, ctx) : 0;
        named[slot] = 1;
        if (found)
            want[slot] = found;
        else if (key)
        {
            ++made.missing;
            if (written < int(sizeof(made.miss)) - 8)
                written += snprintf(made.miss + written, sizeof(made.miss) - size_t(written), " 0x%x", unsigned(slot));
        }
    }
    for (reg32 slot = 0; slot < SlotCount; ++slot)
    {
        if (named[slot] && want[slot])
            ride.st32(PartsAt + 4 * slot, want[slot]);
        else if (!named[slot])
            ride.st32(PartsAt + 4 * slot, 0);
    }
    for (int i = 0; i < 4; ++i)
        ride.st8(4 + reg32(i), order.look[i]);
    update(ride, ctx, flow, 0, 0);
    made.strayed = ride.strayed;
}

}}}
