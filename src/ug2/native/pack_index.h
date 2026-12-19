#ifndef UG2_NATIVE_PACK_INDEX_H_
#define UG2_NATIVE_PACK_INDEX_H_

// Kept indexes of the game's pack lists (streaming 0x82DBC8/0x83579C, solid 0x830D1C): the packs that may hold a
// name hash, until a pack load or unload.

#include <native/common.h>
#include <native/lookup.h>
#include <platform/log.h>
#include <platform/switches.h>

#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ug2 { namespace native { namespace packs {

using x86::reg32;
using x86::sreg32;

// A list's pack layout: table and count offsets, entry stride, skip flag (0: none), value that must be set (0: none).
struct Layout
{
    reg32 table, count, stride, flag, value;
    reg32 live;  // a pack whose table changes in place: searched at every lookup, never indexed
};

const Layout Streaming = {0xa0, 0xa4, 0x18, 0x8a, 0, 0x830b18};
const Layout Solid = {0x74, 0x0c, 8, 0, 4, 0x830c78};
const reg32 SolidList = 0x830d1c, SolidFilter = 0x830da4, SolidTime = 0x82dac0;
const reg32 MaxCount = 1u << 18, MaxNodes = 1u << 16;

// 0x488BC0's result: the first entry with key hash, else 0.
inline reg32 find(reg32 hash, reg32 table, reg32 count, reg32 stride)
{
    if (!table || sreg32(count) <= 0)
        return 0;
    reg32 low = 0, high = count - 1;
    while (sreg32(low) <= sreg32(high))
    {
        const sreg32 sum = sreg32(high + low);
        const reg32 mid = reg32((sum - (sum >> 31)) >> 1);
        reg32 entry = mid * stride + table;
        const reg32 key = rc::ld32(entry);
        if (hash < key)
            high = mid - 1;
        else if (hash == key)
        {
            for (reg32 n = mid; sreg32(n) > 0 && rc::ld32(entry - stride) == hash; --n)
                entry -= stride;
            return entry;
        }
        else
            low = mid + 1;
    }
    return 0;
}

// Whether the walk searches this pack.
inline bool searched(reg32 node, const Layout& l)
{
    return !l.flag || (rc::ld8(node + l.flag) == 0 && rc::ld32(node + l.table) != 0);
}

// The walk's hit in this pack: its entry, or 0.
inline reg32 hitIn(reg32 node, reg32 hash, const Layout& l)
{
    const reg32 entry = find(hash, rc::ld32(node + l.table), rc::ld32(node + l.count), l.stride);
    return entry && (!l.value || rc::ld32(entry + l.value)) ? entry : 0;
}

// A walk's outcome: the pack found, else the last pack searched and the last before it with a positive count.
struct Plan
{
    reg32 hit, last, before;
};

// The game's walk, pack by pack.
inline Plan walk(reg32 head, reg32 hash, const Layout& l)
{
    Plan p = {0, 0, 0};
    reg32 positive = 0;
    for (reg32 node = rc::ld32(head); node != head; node = rc::ld32(node))
    {
        if (!searched(node, l))
            continue;
        if (hitIn(node, hash, l))
        {
            p.hit = node;
            return p;
        }
        p.last = node;
        if (sreg32(rc::ld32(node + l.count)) > 0)
            positive = node;
    }
    if (p.last && sreg32(rc::ld32(p.last + l.count)) <= 0)
        p.before = positive;
    return p;
}

struct Shared
{
    std::atomic<uint32_t> generation{0}, taken{0};
    std::unordered_map<reg32, uint32_t> serials;  // node -> its last reload (Loading: being read)
    uint32_t reloads = 0;
};

const uint32_t Loading = 0x80000000u;

inline Shared& shared()
{
    static Shared value;
    return value;
}

struct Lock
{
    Lock()
    {
        while (shared().taken.exchange(1, std::memory_order_acquire))
            while (shared().taken.load(std::memory_order_relaxed))
                ;
    }
    ~Lock() { shared().taken.store(0, std::memory_order_release); }
};

// A pack list changed: indexes look at their lists again.
inline void changed()
{
    shared().generation.fetch_add(1, std::memory_order_acq_rel);
}

inline void mark(reg32 node, uint32_t flag)
{
    {
        const Lock lock;
        shared().serials[node] = (++shared().reloads & ~Loading) | flag;
    }
    changed();
}

// A pack's table is being read: searched live until reloaded().
inline void loading(reg32 node)
{
    mark(node, Loading);
}

// A pack (re)loaded at this node: its table is reread.
inline void reloaded(reg32 node)
{
    mark(node, 0);
}

inline uint32_t serialOf(reg32 node)
{
    const Lock lock;
    const auto it = shared().serials.find(node);
    return it == shared().serials.end() ? 0 : it->second;
}

// One list's index: hash -> the packs whose tables hold it. A dropped pack's entries stay, dead, until the table is
// rebuilt.
class Index
{
public:
    static const int Max = 8;
    struct Candidate
    {
        reg32 node, table, count;
        bool live;
    };

    Index(reg32 head, const Layout& layout) : head_(head), layout_(layout) {}

    reg32 head() const { return head_; }

    // Up to date; false: null node or no end (walk decides).
    bool refresh()
    {
        const uint32_t now = shared().generation.load(std::memory_order_acquire);
        if (now == built_)
            return usable_;
        built_ = now;
        usable_ = rescan();
        if (!usable_)
            forget();
        return usable_;
    }

    // Packs that may hold hash, live last; -1 past Max.
    int candidates(reg32 hash, Candidate* out) const
    {
        int n = 0;
        if (!slots_.empty())
            for (uint32_t i = home(hash);; i = (i + 1) & mask())
            {
                const Slot& s = slots_[i];
                if (s.pack == Empty)
                    break;
                if (s.key != hash)
                    continue;
                const Pack& p = packs_[s.pack];
                if (p.generation != s.generation)
                    continue;
                if (n == Max)
                    return -1;
                out[n++] = Candidate{p.node, p.table, p.count, false};
            }
        for (const reg32 node : live_)
        {
            if (n == Max)
                return -1;
            out[n++] = Candidate{node, 0, 0, true};
        }
        return n;
    }

    // Read the list again at the next lookup.
    void stale() { built_ = ~0u; }

    void forget()
    {
        packs_.clear();
        free_.clear();
        where_.clear();
        live_.clear();
        slots_.clear();
        occupied_ = dead_ = 0;
    }

private:
    static const uint16_t Empty = 0xffff;
    static const size_t MaxPacks = Empty;
    struct Slot
    {
        reg32 key;
        uint16_t pack, generation;  // pack: Empty when the slot was never used
    };
    struct Pack
    {
        reg32 node, table, count;
        uint32_t serial, keys;
        uint16_t generation;  // wraps: a dead entry taken for live only adds a candidate
        bool used, live, seen;
    };

    uint32_t mask() const { return uint32_t(slots_.size()) - 1; }
    uint32_t home(reg32 key) const { return (key * 0x9e3779b1u) >> shift_; }
    bool alive(const Slot& s) const { return packs_[s.pack].generation == s.generation; }

    bool rescan()
    {
        for (Pack& p : packs_)
            p.seen = false;
        live_.clear();
        reg32 n = 0;
        for (reg32 node = rc::ld32(head_); node != head_; node = rc::ld32(node))
        {
            if (node == 0 || ++n > MaxNodes)
                return false;
            const reg32 table = rc::ld32(node + layout_.table), count = rc::ld32(node + layout_.count);
            const uint32_t serial = serialOf(node);
            const auto it = where_.find(node);
            if (it != where_.end())
            {
                Pack& p = packs_[it->second];
                if (p.seen)
                    return false;
                if (p.table == table && p.count == count && p.serial == serial)
                {
                    p.seen = true;
                    if (p.live)
                        live_.push_back(node);
                    continue;
                }
                drop(uint16_t(it->second));
            }
            if (free_.empty() && packs_.size() >= MaxPacks)
                return false;
            if (add(node, table, count, serial))
                live_.push_back(node);
        }
        for (uint32_t i = 0; i < packs_.size(); ++i)
            if (packs_[i].used && !packs_[i].seen)
                drop(uint16_t(i));
        return true;
    }

    // True when the pack is live.
    bool add(reg32 node, reg32 table, reg32 count, uint32_t serial)
    {
        uint16_t id;
        if (!free_.empty())
        {
            id = free_.back();
            free_.pop_back();
        }
        else
        {
            id = uint16_t(packs_.size());
            packs_.push_back(Pack{0, 0, 0, 0, 0, 0, false, false, false});
        }
        Pack& p = packs_[id];
        p.node = node;
        p.table = table;
        p.count = count;
        p.serial = serial;
        p.keys = 0;
        p.used = p.seen = true;
        p.live = node == layout_.live || (serial & Loading) || (table && sreg32(count) > 0 && count > MaxCount);
        where_[node] = id;
        if (p.live || !table || sreg32(count) <= 0)
            return p.live;
        for (reg32 i = 0, previous = 0; i < count; ++i)
        {
            const reg32 key = rc::ld32(table + i * layout_.stride);
            if (i && key == previous)
                continue;
            previous = key;
            insert(key, id);
        }
        return false;
    }

    void drop(uint16_t id)
    {
        Pack& p = packs_[id];
        where_.erase(p.node);
        ++p.generation;
        dead_ += p.keys;
        p.keys = 0;
        p.used = false;
        free_.push_back(id);
    }

    void insert(reg32 key, uint16_t id)
    {
        if (2 * (occupied_ + 1) > slots_.size())
            rebuild();
        uint32_t i = home(key);
        for (;; i = (i + 1) & mask())
        {
            const Slot& s = slots_[i];
            if (s.pack == Empty)
            {
                ++occupied_;
                break;
            }
            if (!alive(s))
            {
                --dead_;
                break;
            }
        }
        Pack& p = packs_[id];
        slots_[i] = Slot{key, id, p.generation};
        ++p.keys;
    }

    // Live entries only, in a table at most a quarter full.
    void rebuild()
    {
        const uint32_t live = occupied_ - dead_;
        size_t size = 16;
        while (size < 4 * (size_t(live) + 1))
            size *= 2;
        std::vector<Slot> old(size, Slot{~0u, Empty, Empty});
        old.swap(slots_);
        shift_ = 32 - __builtin_ctz(uint32_t(slots_.size()));
        for (const Slot& s : old)
            if (s.pack != Empty && alive(s))
            {
                uint32_t i = home(s.key);
                while (slots_[i].pack != Empty)
                    i = (i + 1) & mask();
                slots_[i] = s;
            }
        occupied_ = live;
        dead_ = 0;
    }

    reg32 head_;
    Layout layout_;
    uint32_t built_ = ~0u;
    bool usable_ = false;
    std::vector<Pack> packs_;
    std::vector<uint16_t> free_;
    std::unordered_map<reg32, uint32_t> where_;  // node -> its pack
    std::vector<reg32> live_;
    std::vector<Slot> slots_;
    uint32_t occupied_ = 0, dead_ = 0, shift_ = 32;
};

inline std::vector<std::unique_ptr<Index>>& indexes()
{
    static std::vector<std::unique_ptr<Index>> all;
    return all;
}

// The index of the list at head.
inline Index& index(reg32 head, const Layout& layout)
{
    static Index* last = nullptr;
    if (last && last->head() == head)
        return *last;
    for (const auto& i : indexes())
        if (i->head() == head)
            return *(last = i.get());
    indexes().emplace_back(new Index(head, layout));
    return *(last = indexes().back().get());
}

// Drops every index (host tests: each input is another world).
inline void reset()
{
    for (const auto& i : indexes())
        i->forget();
    {
        const Lock lock;
        shared().serials.clear();
    }
    changed();
}

// The first thread to look up owns the indexes.
inline bool owner()
{
    static std::atomic<int> claimed{0};
    thread_local int role = -1;
    if (role < 0)
    {
        int expected = 0;
        role = claimed.compare_exchange_strong(expected, 1) ? 1 : 0;
        if (!role)
            pf::logInfo("packs: a lookup on another thread walks the list");
    }
    return role == 1;
}

// The walk's miss registers from the tail; false: bad link.
inline bool lastSearched(reg32 head, const Layout& l, Plan& p)
{
    reg32 n = 0;
    for (reg32 node = head;;)
    {
        const reg32 previous = rc::ld32(node + 4);
        if (previous == head)
            return true;
        if (rc::ld32(previous) != node || ++n > MaxNodes)
            return false;
        node = previous;
        if (!searched(node, l))
            continue;
        if (!p.last)
        {
            p.last = node;
            if (sreg32(rc::ld32(node + l.count)) > 0)
                return true;
        }
        else if (sreg32(rc::ld32(node + l.count)) > 0)
        {
            p.before = node;
            return true;
        }
    }
}

// The walk's outcome from the index; false: run the walk.
inline bool plan(Index& index, reg32 hash, const Layout& l, Plan& p)
{
    p = Plan{0, 0, 0};
    if (!index.refresh())
        return false;
    Index::Candidate c[Index::Max];
    const int n = index.candidates(hash, c);
    if (n < 0)
    {
        p = walk(index.head(), hash, l);
        return true;
    }
    reg32 hits[Index::Max];
    int found = 0;
    for (int i = 0; i < n; ++i)
    {
        const reg32 node = c[i].node;
        if (!c[i].live && (rc::ld32(node + l.table) != c[i].table || rc::ld32(node + l.count) != c[i].count))
        {
            index.stale();
            return false;
        }
        if (searched(node, l) && hitIn(node, hash, l))
            hits[found++] = node;
    }
    if (found == 1)
        p.hit = hits[0];
    else if (found > 1)
    {
        for (reg32 node = rc::ld32(index.head()); !p.hit && node != index.head(); node = rc::ld32(node))
            for (int i = 0; i < found; ++i)
                if (hits[i] == node)
                    p.hit = node;
        if (!p.hit)
            return false;
    }
    else if (!lastSearched(index.head(), l, p))
        p = walk(index.head(), hash, l);
    return true;
}

// pack_index_check: the plan against the game's walk, mismatches logged.
inline void check(reg32 head, reg32 hash, const Layout& l, const Plan& p)
{
    const Plan w = walk(head, hash, l);
    const bool same = w.hit == p.hit && (w.hit || (w.last == p.last && w.before == p.before));
    static uint32_t lookups = 0, mismatches = 0;
    ++lookups;
    if (!same && ++mismatches <= 20)
        pf::logInfo("packs: list 0x%08x hash 0x%08x: index hit 0x%08x last 0x%08x/0x%08x, walk hit 0x%08x last "
                    "0x%08x/0x%08x",
                    unsigned(head), unsigned(hash), unsigned(p.hit), unsigned(p.last), unsigned(p.before),
                    unsigned(w.hit), unsigned(w.last), unsigned(w.before));
    if ((lookups & 0x3ff) == 0)
        pf::logInfo("packs: index check: %u lookups, %u mismatches", unsigned(lookups), unsigned(mismatches));
}

inline bool enabled()
{
    return NFSU_NATIVE("pack_index_native");
}

inline bool checking()
{
    return NFSU_DEV_BOOL_CACHED("pack_index_check", false);
}

// 0x48CF40 (front: 0x48CED0, moved to front); false: run the guest.
inline bool streamingSearch(x86::CPU& cpu, bool front)
{
    const reg32 at = cpu.esp, hash = rc::ld32(at + 4), head = cpu.ecx + 0x18;
    Index& in = index(head, Streaming);
    Plan p;
    if (!plan(in, hash, Streaming, p))
        return false;
    if (checking())
        check(head, hash, Streaming, p);
    const reg32 ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi;
    rc::st32(at - 4, ebx);
    rc::st32(at - 8, esi);
    rc::st32(at - 12, edi);
    auto search = [&](reg32 node) {
        const reg32 table = rc::ld32(node + 0xa0), count = rc::ld32(node + 0xa4);
        rc::st32(at - 16, 0x18);
        rc::st32(at - 20, 0);
        rc::st32(at - 24, count);
        rc::st32(at - 28, table);
        rc::st32(at - 32, hash);
        cpu.eax = table;
        cpu.ecx = count;
        cpu.esi = node;
        cpu.ebx = front ? hash : head;
        cpu.edi = front ? head : hash;
        lookup::search(cpu, at - 36);
    };
    if (p.hit)
    {
        search(p.hit);
        if (front)
        {
            const reg32 node = p.hit, next = rc::ld32(node), previous = rc::ld32(node + 4);
            rc::st32(previous, next);
            rc::st32(next + 4, previous);
            const reg32 first = rc::ld32(head);
            rc::st32(head, node);
            rc::st32(first + 4, node);
            rc::st32(node + 4, head);
            rc::st32(node, first);
            cpu.eax = node;
            cpu.ecx = previous;
        }
    }
    else
    {
        if (p.before)
            search(p.before);
        if (p.last)
            search(p.last);
        cpu.eax = 0;
    }
    cpu.ebx = ebx;
    cpu.esi = esi;
    cpu.edi = edi;
    // As the translated function leaves it (its callers keep esp themselves): its last call's.
    cpu.esp = p.hit || p.last ? at - 36 : at;
    return true;
}

}}}

#endif /* !UG2_NATIVE_PACK_INDEX_H_ */
