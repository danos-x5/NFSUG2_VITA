#ifndef UG2_NATIVE_NORMAL_MERGE_H_
#define UG2_NATIVE_NORMAL_MERGE_H_

// 0x488F10's vertex normal merge (0x489200 inlined), shared by its native and the cars' thread's merges done ahead
// (src/roam/ridemerge.cpp).

#include <native/common.h>

#include <atomic>
#include <cstring>
#include <utility>
#include <vector>

namespace ug2 { namespace native { namespace normals {

using x86::reg32;
using x86::sreg32;

const reg32 MaxSolids = 0x100;

struct Merge
{
    reg32 count = 0;                // solids copied by 0x488F10
    reg32 objects[MaxSolids];       // 0 once 0x489200 drops one
    reg32 models[MaxSolids];
    sreg32 total = 0;               // sum of the models' signed 16-bit entry counts
    reg32 picks[MaxSolids];         // entries taken from each solid
    std::vector<reg32> merged;      // entry addresses in merge order
    reg32 heads[MaxSolids], ids[MaxSolids], loser[MaxSolids], winner[2 * MaxSolids];   // the tournament, by leaf
    sreg32 sizes[MaxSolids];
    uint64_t keys[MaxSolids];
};

// 0x488F10's copy: solids whose object has a model.
inline void gather(Merge& g, reg32 list, reg32 n)
{
    g.count = 0;
    for (reg32 i = 0; i < n; ++i)
    {
        const reg32 solid = rc::ld32(list + 4 * i);
        const reg32 object = solid ? rc::ld32(solid + 0xc) : 0;
        if (object && rc::ld32(object + 0x84))
            g.objects[g.count++] = object;
    }
}

// 0x489200's first pass: drops modelless objects, sums entry counts.
inline void count(Merge& g)
{
    g.total = 0;
    for (reg32 i = 0; i < g.count; ++i)
    {
        const reg32 object = g.objects[i];
        const reg32 model = object ? rc::ld32(object + 0x84) : 0;
        if (!model)
            g.objects[i] = 0;
        else
            g.total += int16_t(rc::ld16(model + 8));
        g.models[i] = model;
        g.picks[i] = 0;
    }
}

// The merge's reads from guest memory.
struct Live
{
    reg32 head(const Merge& g, reg32 i) const { return rc::ld32(g.models[i]); }
    sreg32 size(const Merge& g, reg32 i) const { return int16_t(rc::ld16(g.models[i] + 8)); }
    reg32 key(reg32, reg32, reg32 at) const { return rc::ld32(at); }
};

// 0x489200's merge: smallest key first, lower solid on ties.
template <class Source>
inline void select(Merge& g, const Source& src)
{
    g.merged.clear();
    if (g.total <= 0)
        return;
    g.merged.reserve(reg32(g.total));
    reg32 *heads = g.heads, *ids = g.ids, *loser = g.loser, *winner = g.winner;
    sreg32* sizes = g.sizes;
    uint64_t* keys = g.keys;
    reg32 n = 0;
    for (reg32 i = 0; i < g.count; ++i)
    {
        if (!g.objects[i])
            continue;
        heads[n] = src.head(g, i);
        sizes[n] = src.size(g, i);
        if (sizes[n] <= 0)
            continue;
        ids[n] = i;
        keys[n] = uint64_t(src.key(i, heads[n], heads[n])) << 32 | i;
        ++n;
    }
    if (n == 0)
        return;
    reg32 leaves = 1;
    while (leaves < n)
        leaves <<= 1;
    for (reg32 j = n; j < leaves; ++j)
        keys[j] = ~uint64_t(0);
    for (reg32 j = 0; j < leaves; ++j)
        winner[leaves + j] = j;
    for (reg32 node = leaves - 1; node >= 1; --node)
    {
        const reg32 a = winner[2 * node], b = winner[2 * node + 1];
        const bool left = keys[a] < keys[b];
        winner[node] = left ? a : b;
        loser[node] = left ? b : a;
    }
    reg32 w = winner[1];
    const reg32 total = reg32(g.total);
    while (keys[w] != ~uint64_t(0) && g.merged.size() < total)
    {
        const reg32 i = ids[w];
        const reg32 at = heads[w] + g.picks[i] * 8;
        g.merged.push_back(at);
        keys[w] = sreg32(++g.picks[i]) < sizes[w] ? uint64_t(src.key(i, heads[w], at + 8)) << 32 | i : ~uint64_t(0);
        for (reg32 node = (leaves + w) >> 1; node; node >>= 1)
            if (keys[loser[node]] < keys[w])
                std::swap(loser[node], w);
    }
}

// One call's merge worked out ahead: its inputs as read then, and its results.
struct Ahead
{
    reg32 count = 0;
    reg32 objects[MaxSolids], models[MaxSolids], heads[MaxSolids];
    sreg32 sizes[MaxSolids];
    reg32 keyAt[MaxSolids];         // first of solid i's keys in keys
    std::vector<reg32> keys;        // each entry's first dword, the merge's sort key
    sreg32 total = 0;
    reg32 picks[MaxSolids];
    std::vector<reg32> merged;
};

// The merge's reads from an Ahead's copies.
struct Copied
{
    const Ahead& a;
    reg32 head(const Merge&, reg32 i) const { return a.heads[i]; }
    sreg32 size(const Merge&, reg32 i) const { return a.sizes[i]; }
    reg32 key(reg32 i, reg32 head, reg32 at) const { return a.keys[a.keyAt[i] + (at - head) / 8]; }
};

// Cars' thread: these solids' merge, its inputs copied first.
inline void work(Ahead& a, Merge& g, const reg32* solids, reg32 n)
{
    g.count = 0;
    for (reg32 i = 0; i < n && g.count < MaxSolids; ++i)
        if (solids[i] && rc::ld32(solids[i] + 0x84))
            g.objects[g.count++] = solids[i];
    count(g);
    a.count = g.count;
    a.total = g.total;
    a.keys.clear();
    for (reg32 i = 0; i < g.count; ++i)
    {
        a.objects[i] = g.objects[i];
        a.models[i] = g.models[i];
        a.keyAt[i] = reg32(a.keys.size());
        if (!g.objects[i])
            continue;
        a.heads[i] = rc::ld32(g.models[i]);
        a.sizes[i] = int16_t(rc::ld16(g.models[i] + 8));
        for (sreg32 j = 0; j < a.sizes[i]; ++j)
            a.keys.push_back(rc::ld32(a.heads[i] + 8 * reg32(j)));
    }
    select(g, Copied{a});
    std::memcpy(a.picks, g.picks, sizeof(reg32) * g.count);
    a.merged = g.merged;
}

// Game thread: whether a's inputs are g's live ones.
inline bool same(const Ahead& a, const Merge& g)
{
    if (a.count != g.count || a.total != g.total || std::memcmp(a.objects, g.objects, sizeof(reg32) * g.count) ||
        std::memcmp(a.models, g.models, sizeof(reg32) * g.count))
        return false;
    for (reg32 i = 0; i < g.count; ++i)
    {
        if (!g.objects[i])
            continue;
        const reg32 head = rc::ld32(g.models[i]);
        const sreg32 size = int16_t(rc::ld16(g.models[i] + 8));
        if (head != a.heads[i] || size != a.sizes[i])
            return false;
        const reg32* key = a.keys.data() + a.keyAt[i];
        if (uint64_t(head) + 8 * uint64_t(size > 0 ? size : 0) > 0x100000000ull)
            return false;
        const x86::reg8* at = rc::host(head);
        reg32 diff = 0;
        for (sreg32 j = 0; j < size; ++j, at += 8)
        {
            reg32 v;
            std::memcpy(&v, at, 4);
            diff |= v ^ key[j];
        }
        if (diff)
            return false;
    }
    return true;
}

// The merges of one SetRideInfo's render info, set by the roam code around the call.
struct Plan
{
    static const int Calls = 4;
    Ahead calls[Calls];
    bool used[Calls] = {};
    int n = 0;
};

struct Counts
{
    uint32_t taken, missed;
};

// Game thread only.
inline Plan*& plan()
{
    static Plan* value = nullptr;
    return value;
}

inline Counts& counts()
{
    static Counts value = {};
    return value;
}

}}}

#endif
