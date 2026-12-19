#ifndef UG2_NATIVE_CARPARTS_H_
#define UG2_NATIVE_CARPARTS_H_

// CarPartDatabase lookups of 0x61B670, 0x6101E0, 0x61B980 and 0x61BC80 on guest memory, with the registers the guest
// leaves.

#include <native/common.h>
#include <platform/log.h>
#include <platform/switches.h>

#include <algorithm>
#include <atomic>
#include <vector>

namespace ug2 { namespace native { namespace carparts {

using x86::reg32;

const reg32 Database = 0x8a2b68, Names = 0x8a1cb8, NameCount = 0x8a1cbc, Table = 0x8a1cc8, CarTypes = 0x8a1ccc,
            Pairs = 0x8a1ce8, Overrides = 0x8a1cec, OverrideCount = 0x8a1cf0, Pair = 0x8a0380, SlotKinds = 0x802960;

struct Regs
{
    reg32 eax, ecx, edx;
};

// Bumped around every load and unload of the database's chunks (watch).
inline std::atomic<uint32_t>& generation()
{
    static std::atomic<uint32_t> value{0};
    return value;
}

// sub_610020: name in set A.
inline bool inSetA(reg32 v)
{
    switch (v)
    {
    case 0x3455d6b: case 0x163087: case 0xdb7c: case 0xdc00: case 0xac6d1: case 0x150fb80: case 0x290c04d:
    case 0x2ca04df: case 0x72b2e513: case 0x3b8c48a: case 0x4fd0522: case 0x545aec60: case 0x7502da84:
    case 0x79aebfec: case 0xbe48375e:
        return true;
    }
    return false;
}

// sub_6100a0: name in set B.
inline bool inSetB(reg32 v)
{
    switch (v)
    {
    case 0x30236ee: case 0xacc9: case 0x453: case 0x6e7: case 0xa86e: case 0xdc01: case 0x293fad7:
    case 0x4b10070a: case 0x9d2eff6: case 0x2d7c9b5d: case 0x35165819: case 0xcf4458f8: case 0xf77c13eb:
        return true;
    }
    return false;
}

// bStringHash 0x43DB50.
inline reg32 hashString(reg32 at)
{
    reg32 h = 0xffffffffu;
    for (reg32 c; (c = rc::ld8(at)) != 0; ++at)
        h = h * 33 + c;
    return h;
}

// sub_488c50(key, base, count, 7, 14), with its ecx and edx.
inline reg32 bsearch(reg32 key, reg32 base, reg32 count, reg32& ecx, reg32& edx)
{
    if (base == 0 || int32_t(count) <= 0)
        return 0;
    reg32 lo = 0, hi = count - 1;
    for (;;)
    {
        const reg32 sum = lo + hi;
        const reg32 sign = int32_t(sum) < 0 ? 0xffffffffu : 0;
        const reg32 mid = reg32(int32_t(sum - sign) >> 1);
        edx = (sign & 0xffffff00u) | key;
        reg32 p = mid * 14 + base;
        ecx = rc::ld8(p + 7);
        if (key < ecx)
            hi = mid - 1;
        else if (key == ecx)
        {
            if (int32_t(mid) <= 0)
                return p;
            ecx = p - 14 + 7;
            for (reg32 left = mid; rc::ld8(ecx) == key;)
            {
                p -= 14;
                ecx -= 14;
                if (int32_t(--left) <= 0)
                    break;
            }
            return p;
        }
        else
            lo = mid + 1;
        if (int32_t(lo) > int32_t(hi))
            return 0;
    }
}

// Entry hash-list lookup; ecx as the guest leaves it.
inline reg32 findEntry(reg32 entry, reg32 hash, reg32& ecx)
{
    const reg32 cx = rc::ld16(entry + 0xa);
    ecx = (entry & 0xffff0000u) | cx;
    if (cx == 0xffff)
        return 0;
    const reg32 table = rc::ld32(Table);
    const reg32 list = rc::ld32(table + 0x14) + cx * 2;
    const int32_t count = int16_t(rc::ld16(list));
    ecx = list;
    if (count <= 0)
        return 0;
    const reg32 entries = rc::ld32(table + 0x1c);
    reg32 at = list + 2;
    for (int32_t i = 0; i < count; ++i, at += 2)
    {
        const reg32 e = entries + reg32(int32_t(int16_t(rc::ld16(at)))) * 8;
        if (hash == 0 || rc::ld32(e) == hash)
        {
            ecx = at;
            return e == 0 ? 0 : rc::ld32(e + 4);
        }
    }
    ecx = at;
    return 0;
}

// A node's entries sorted by name index (byte 7) and kind (byte 4), each group in table order.
struct Groups
{
    reg32 node = 0, table = 0, count = 0;
    std::vector<uint16_t> keys;              // name index << 8 | kind, ascending
    std::vector<uint32_t> entries, scratch;  // entry numbers, in the order of keys
    bool present[256];
    struct Name
    {
        int group, matches;
    };
    // Names looked up, open addressing on the name (kept between builds, so no allocation once it is big enough).
    struct Seen
    {
        reg32 name;
        int16_t group, matches;
        bool used;
    };
    reg32 seenNames = 0;
    std::vector<Seen> seen;
    uint32_t seenCount = 0;

    void forget()
    {
        for (Seen& e : seen)
            e.used = false;
        seenCount = 0;
    }

    Seen* slotOf(reg32 name)
    {
        const uint32_t mask = uint32_t(seen.size()) - 1;
        for (uint32_t i = (name * 0x9e3779b1u) >> 7 & mask;; i = (i + 1) & mask)
            if (!seen[i].used || seen[i].name == name)
                return &seen[i];
    }

    // This name's one name index (-1 none), and the count.
    Name lookup(reg32 name, reg32 names)
    {
        if (names != seenNames)
        {
            forget();
            seenNames = names;
        }
        if (seen.empty())
            seen.resize(512);
        Seen* e = slotOf(name);
        if (e->used)
            return Name{e->group, e->matches};
        Name n = {-1, 0};
        for (int b = 0; b < 256 && n.matches < 2; ++b)
            if (present[b] && rc::ld32(names + 4 * b) == name)
            {
                n.group = b;
                ++n.matches;
            }
        if (2 * (seenCount + 1) > seen.size())
        {
            std::vector<Seen> old(seen.size() * 2);
            old.swap(seen);
            seenCount = 0;
            for (const Seen& o : old)
                if (o.used)
                {
                    *slotOf(o.name) = o;
                    ++seenCount;
                }
            e = slotOf(name);
        }
        *e = Seen{name, int16_t(n.group), int16_t(n.matches), true};
        ++seenCount;
        return n;
    }

    // An entry's name index or kind differs from the index.
    bool stale() const
    {
        for (reg32 i = 0; i < count; ++i)
        {
            const reg32 e = table + 14 * entries[i];
            if (keys[i] != uint16_t(rc::ld8(e + 7) << 8 | rc::ld8(e + 4)))
                return true;
        }
        return false;
    }

    // Two stable counting passes: by kind, then by name index.
    void build(reg32 at, reg32 n)
    {
        table = at;
        count = n;
        forget();
        seenNames = 0;
        std::fill(present, present + 256, false);
        entries.resize(n);
        scratch.resize(n);
        keys.resize(n);
        uint32_t start[257];
        for (int pass = 0; pass < 2; ++pass)
        {
            const reg32 offset = pass == 0 ? 4 : 7;
            std::fill(start, start + 257, 0u);
            for (reg32 i = 0; i < n; ++i)
                ++start[rc::ld8(table + 14 * (pass == 0 ? i : scratch[i]) + offset) + 1];
            for (int b = 1; b < 257; ++b)
                start[b] += start[b - 1];
            for (reg32 i = 0; i < n; ++i)
            {
                const reg32 e = pass == 0 ? i : scratch[i];
                (pass == 0 ? scratch : entries)[start[rc::ld8(table + 14 * e + offset)]++] = e;
            }
        }
        for (reg32 i = 0; i < n; ++i)
        {
            const reg32 e = table + 14 * entries[i];
            keys[i] = uint16_t(rc::ld8(e + 7) << 8 | rc::ld8(e + 4));
            present[rc::ld8(e + 7)] = true;
        }
    }
};

// Groups of the database's nodes, kept until the database's chunks change (one per thread that searches).
struct Index
{
    uint32_t built = ~0u;
    reg32 names = 0, nameCount = 0;
    std::vector<Groups> nodes;

    // Dropped when the database changed; carparts_index_check: also when an entry differs.
    void check()
    {
        const uint32_t now = generation().load(std::memory_order_acquire);
        const reg32 n = rc::ld32(Names), c = rc::ld32(NameCount);
        if (now != built || n != names || c != nameCount)
        {
            for (Groups& g : nodes)
                g.node = 0;
            built = now;
            names = n;
            nameCount = c;
        }
        else if (NFSU_DEV_BOOL_CACHED("carparts_index_check", false))
            for (Groups& g : nodes)
                if (g.node && g.stale())
                {
                    pf::logInfo("carparts: the index of node 0x%08x was stale with the generation unchanged", unsigned(g.node));
                    g.node = 0;
                }
    }

    Groups* find(reg32 node, reg32 table, reg32 count)
    {
        for (Groups& g : nodes)
            if (g.node == node)
            {
                if (g.table != table || g.count != count)
                    g.build(table, count);
                return &g;
            }
        for (Groups& g : nodes)
            if (g.node == 0)
            {
                g.node = node;
                g.build(table, count);
                return &g;
            }
        nodes.emplace_back();
        nodes.back().node = node;
        nodes.back().build(table, count);
        return &nodes.back();
    }
};

// The game thread's index.
inline Index& index()
{
    static Index value;
    return value;
}

// A lookup from outside begins: the index is checked (carparts_fresh: dropped first).
inline Index& begin(Index& groups = index())
{
    if (NFSU_DEV_BOOL_CACHED("carparts_fresh", false))
        generation().fetch_add(1, std::memory_order_acq_rel);
    groups.check();
    return groups;
}

// The database's chunk loader 0x636BE0 and unloader 0x61B460, hooked to bump the generation.
struct Watch
{
    win32::MethodPtr loader = nullptr, unloader = nullptr;
    void (*quiet[4])() = {};
    std::atomic<bool> on{false};
    bool tried = false;
};

inline Watch& watched()
{
    static Watch value;
    return value;
}

template <int Unload>
void changing(win32::WinApplication* app, x86::CPU& cpu)
{
    Watch& w = watched();
    for (auto quiet : w.quiet)
        if (quiet)
            quiet();
    generation().fetch_add(1, std::memory_order_acq_rel);
    (Unload ? w.unloader : w.loader)(app, cpu);
    generation().fetch_add(1, std::memory_order_acq_rel);
}

// Hooks them once (they are reached only through the method table); null app: no hooks.
inline void watch(win32::WinApplication* app)
{
    Watch& w = watched();
    if (w.tried || !app)
        return;
    w.tried = true;
    const reg32 Loader = 0x636be0, Unloader = 0x61b460;
    if (!app->getMethodName(Loader) || !app->getMethodName(Unloader))
        return;
    w.loader = app->replaceMethod(Loader, &changing<0>);
    w.unloader = app->replaceMethod(Unloader, &changing<1>);
    generation().fetch_add(1, std::memory_order_acq_rel);
    w.on.store(true, std::memory_order_release);
}

inline bool watching()
{
    return watched().on.load(std::memory_order_acquire);
}

// Runs before the database changes: no reader may be left on another thread.
inline void onChange(void (*quiet)())
{
    for (auto& q : watched().quiet)
        if (!q || q == quiet)
        {
            q = quiet;
            return;
        }
}

// sub_61b670 (thiscall; name, kind, id, resume, class).
inline Regs search(reg32 self, reg32 name, reg32 kind, reg32 id, reg32 resume, reg32 klass, reg32 edxIn,
                   Index* groups = nullptr)
{
    reg32 ecx = self, edx = edxIn, result = 0;
    const reg32 keyString = inSetA(name)   ? 0x7a8550
                            : inSetB(name) ? 0x7a8544
                            : name == 0x219c94a || name == 0x6126dd4d || name == 0xcf704771 ? 0x7a8538
                                                                                         : 0;
    reg32 keyHash = 0, thirdHash = 0;
    bool haveKey = false, haveThird = false;
    auto check = [&](reg32 entry, reg32 names) {
        ecx = rc::ld8(entry + 7);
        edx = names;
        if (rc::ld32(names + ecx * 4) != name || reg32(int32_t(int8_t(rc::ld8(entry + 4)))) != kind)
            return false;
        if (id != 0)
        {
            edx = rc::ld16(entry);
            ecx = (reg32(rc::ld16(entry + 2)) << 16) | edx;
            if (ecx != id)
                return false;
        }
        if (keyString != 0)
        {
            if (!haveKey)
            {
                keyHash = hashString(keyString);
                haveKey = true;
            }
            reg32 unused;
            if (findEntry(entry, keyHash, unused) != 0)
            {
                if (!haveThird)
                {
                    thirdHash = keyString == 0x7a8538 ? keyHash : hashString(0x7a8538);
                    haveThird = true;
                }
                edx = findEntry(entry, thirdHash, ecx);
                return false;
            }
        }
        ecx = entry;
        edx = reg32(int8_t(rc::ld8(entry + 5) >> 5));
        return edx == klass || klass == 0xffffffffu;
    };
    reg32 node = rc::ld32(self);
    if (node != self)
    {
        reg32 index = 0xff;
        if (resume == 0)
        {
            const reg32 n = rc::ld32(NameCount);
            if (n != 0)
            {
                const reg32 names = rc::ld32(Names);
                for (reg32 i = 0; i < n; ++i)
                    if (rc::ld32(names + 4 * i) == name)
                    {
                        index = i & 0xff;
                        break;
                    }
            }
        }
        do
        {
            const reg32 count = rc::ld32(node + 0x38), table = rc::ld32(node + 0x34);
            edx = count;
            ecx = table;
            const reg32 end = edx * 14 + ecx;
            reg32 entry;
            if (resume != 0)
            {
                if (resume < ecx || resume >= end)
                    continue;
                entry = resume + 14;
            }
            else
            {
                entry = bsearch(index, ecx, edx, ecx, edx);
                if (entry == 0)
                    continue;
            }
            if (entry >= end)
                continue;
            const reg32 names = rc::ld32(Names);
            Groups* g = groups && end == table + 14 * count && (entry - table) % 14 == 0
                            ? groups->find(node, table, count)
                            : nullptr;
            int found = -1, matches = 2;
            if (g)
            {
                const Groups::Name n = g->lookup(name, names);
                found = n.group;
                matches = n.matches;
            }
            if (matches < 2)
            {
                const reg32 first = (entry - table) / 14, last = count - 1;
                bool lastDone = false, stale = false;
                if (found >= 0 && kind == reg32(int32_t(int8_t(kind))))
                {
                    const uint16_t key = uint16_t(found << 8 | (kind & 0xff));
                    const auto range = std::equal_range(g->keys.begin(), g->keys.end(), key);
                    const uint32_t* all = g->entries.data();
                    const uint32_t* stop = all + (range.second - g->keys.begin());
                    const uint32_t* at = std::lower_bound(all + (range.first - g->keys.begin()), stop, uint32_t(first));
                    for (; at != stop; ++at)
                    {
                        const reg32 e = table + 14 * *at;
                        if (rc::ld8(e + 7) != reg32(found) || rc::ld8(e + 4) != (kind & 0xff))
                        {
                            stale = true;
                            break;
                        }
                        lastDone = *at == last;
                        if (check(e, names))
                        {
                            result = e;
                            goto done;
                        }
                    }
                }
                if (!stale)
                {
                    if (!lastDone)
                    {
                        ecx = rc::ld8(table + 14 * last + 7);
                        edx = names;
                    }
                    continue;
                }
            }
            do
            {
                if (check(entry, names))
                {
                    result = entry;
                    goto done;
                }
            } while ((entry += 14) < end);
        } while ((node = rc::ld32(node)) != self);
    }
done:
    return Regs{result, ecx, edx};
}

// sub_6101e0 (cdecl; slot, car type): the slot's two names, also into two; pair: Pair's bytes (null: guest memory).
inline Regs names(reg32 type, reg32 slot, reg32* two = nullptr, reg32* pair = nullptr)
{
    const reg32 hash = hashString(type * 0x890 + rc::ld32(CarTypes));
    const reg32 count = rc::ld32(OverrideCount);
    reg32 ecx = rc::ld32(Overrides);
    for (reg32 i = 0; int32_t(i) < int32_t(count); ++i, ecx += 16)
        if (rc::ld32(ecx) == hash && rc::ld32(ecx + 4) == slot)
        {
            if (two)
            {
                two[0] = rc::ld32(ecx + 8);
                two[1] = rc::ld32(ecx + 12);
            }
            return Regs{ecx + 8, ecx, i};
        }
    const reg32 pairs = rc::ld32(Pairs);
    reg32 value[2] = {rc::ld32(pairs + 8 * slot), rc::ld32(pairs + 8 * slot + 4)};
    for (reg32& v : value)
        if (v == 0xffffffffu)
            v = hash;
    if (pair)
    {
        pair[0] = value[0];
        pair[1] = value[1];
    }
    else
    {
        rc::st32(Pair, value[0]);
        rc::st32(Pair + 4, value[1]);
    }
    if (two)
    {
        two[0] = value[0];
        two[1] = value[1];
    }
    return Regs{Pair, Pair + 8, pairs};
}

// Where a lookup's index and Pair are: the game thread's and guest memory by default.
struct Ctx
{
    Index* groups;
    reg32* pair;
};

inline Ctx gameCtx()
{
    return Ctx{&index(), nullptr};
}

// NewGetCarPart 0x61B980 (thiscall; type, slot, key, prev, class).
inline Regs getCarPart(reg32 self, reg32 type, reg32 slot, reg32 key, reg32 prev, reg32 klass, reg32* args = nullptr,
                       const Ctx& ctx = gameCtx())
{
    reg32 two[2];
    const reg32 at = names(type, slot, two, ctx.pair).eax;
    const reg32 kind = rc::ld32(SlotKinds + 4 * slot);
    if (args)
    {
        args[0] = kind;
        args[1] = at;
    }
    reg32 edx = kind, first = 0;
    if (prev != 0)
    {
        edx = rc::ld32(Names);
        const reg32 name = rc::ld32(edx + 4 * rc::ld8(prev + 7));
        while (first < 2 && name != two[first])
            ++first;
        if (first == 2)
            return Regs{0, self, edx};
    }
    for (reg32 i = first; i < 2; ++i)
    {
        const reg32 name = two[i];
        if (name == 0)
            continue;
        if (i != first)
            prev = 0;
        const Regs r = search(self, name, kind, key, prev, klass, kind, ctx.groups);
        if (r.eax != 0)
            return Regs{r.eax, self, r.edx};
        edx = r.edx;
    }
    return Regs{0, self, edx};
}

// sub_61bc80 (cdecl; type, slot, class): its first part.
inline Regs stockPart(reg32 type, reg32 slot, reg32 klass, const Ctx& ctx = gameCtx())
{
    Regs r = getCarPart(Database, type, slot, 0, 0, 0xffffffffu, nullptr, ctx);
    while (r.eax != 0)
    {
        const reg32 c = rc::ld8(r.eax + 5) >> 5;
        r.ecx = (r.ecx & 0xffffff00u) | c;
        r.edx = c;
        if (c == klass)
            return r;
        r = getCarPart(Database, type, slot, 0, r.eax, 0xffffffffu, nullptr, ctx);
    }
    return r;
}

}}}

#endif /* !UG2_NATIVE_CARPARTS_H_ */
