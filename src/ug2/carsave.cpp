// A loaded profile's car records against the car types in play; see carsave.h.

#include "carsave.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>

namespace ug2 { namespace carsave {

namespace
{

const char* const Header = "NFSU2 Vita parked cars 1";
const char* const KindNames[3] = { "stock", "tuned", "career" };
const uint32_t Strides[3] = { StockStride, TunedStride, CareerStride };
const uint32_t Sizes[3] = { StockBytes, TunedBytes, CareerBytes };
const uint32_t Slots[3] = { StockSlots, TunedSlots, CareerSlots };

uint32_t ld32(const std::vector<uint8_t>& v, size_t at)
{
    uint32_t x;
    memcpy(&x, &v[at], 4);
    return x;
}

void st32(std::vector<uint8_t>& v, size_t at, uint32_t x)
{
    memcpy(&v[at], &x, 4);
}

void zero(std::vector<uint8_t>& v, size_t from, size_t to)
{
    memset(&v[from], 0, to - from);
}

std::string hex8(uint32_t x)
{
    char text[16];
    snprintf(text, sizeof(text), "%08X", unsigned(x));
    return text;
}

std::string slotHandle(const char* prefix, uint32_t slot)
{
    return std::string(prefix) + std::to_string(slot);
}

struct Types
{
    std::map<uint32_t, uint32_t> stock;     // STOCK_<name> hash: car type index
    std::map<uint32_t, std::string> names;  // name hash: name
    std::vector<std::string> byIndex;

    explicit Types(const std::vector<CarType>& types)
    {
        for (uint32_t i = 0; i < types.size(); ++i)
        {
            stock.emplace(stringHash("STOCK_" + types[i].name), i);
            names.emplace(types[i].hash, types[i].name);
            byIndex.push_back(types[i].name);
        }
    }

    bool resolves(uint32_t hash) const { return names.count(hash) != 0; }

    std::string typeName(uint32_t index) const
    {
        return index < byIndex.size() ? byIndex[index] : "car type " + std::to_string(index);
    }

    std::string name(uint32_t hash) const
    {
        const auto found = names.find(hash);
        return found != names.end() ? found->second : "car type " + hex8(hash);
    }
};

struct Editor
{
    Tables& t;
    const Types& types;
    std::vector<Parked>& side;
    Outcome& out;
    uint64_t stamp;

    std::vector<uint8_t>& table(Kind kind) { return kind == Stock ? t.stock : kind == Tuned ? t.tuned : t.career; }

    std::vector<uint8_t> bytes(Kind kind, uint32_t slot)
    {
        const std::vector<uint8_t>& v = table(kind);
        const size_t at = slot * Strides[kind] + 4;
        return std::vector<uint8_t>(v.begin() + at, v.begin() + at + Sizes[kind]);
    }

    void put(Kind kind, uint32_t slot, const std::vector<uint8_t>& bytes)
    {
        memcpy(&table(kind)[slot * Strides[kind] + 4], bytes.data(), Sizes[kind]);
    }

    uint32_t field(Kind kind, uint32_t slot, uint32_t offset)
    {
        return ld32(table(kind), slot * Strides[kind] + offset);
    }
    bool owned(uint32_t slot) { return t.career[slot * CareerStride + CareerOwned] != 0; }
    bool locked(uint32_t slot) { return t.career[slot * CareerStride + CareerLocked] != 0; }

    // The side file's entry for these bytes; new if none.
    size_t park(Kind kind, uint32_t slot)
    {
        std::vector<uint8_t> b = bytes(kind, slot);
        for (size_t i = 0; i < side.size(); ++i)
        {
            if (side[i].kind == kind && !side[i].returned && side[i].bytes == b)
                return i;
        }
        Parked p;
        p.kind = kind;
        p.slot = slot;
        p.bytes = std::move(b);
        side.push_back(std::move(p));
        return side.size() - 1;
    }

    // As the game's new FEPlayerCarDB leaves an unused entry.
    void clearStock(uint32_t slot)
    {
        const size_t r = slot * StockStride;
        zero(t.stock, r + 4, r + 0x14);
        st32(t.stock, r + 0x14, 1);
        st32(t.stock, r + StockType, 0xFFFFFFFF);
    }

    // As the game's delete of a tuned car (0x52A6C0).
    void clearTuned(uint32_t slot)
    {
        const size_t r = slot * TunedStride;
        zero(t.tuned, r + 4, r + 0x14);
        st32(t.tuned, r + 0x14, 2);
        zero(t.tuned, r + 0x18, r + 0x430);
    }

    // A new career slot (0x516480, 0x503E70), its lock kept.
    void clearCareer(uint32_t slot)
    {
        const size_t r = slot * CareerStride;
        st32(t.career, r + 4, 0);
        st32(t.career, r + 0xC, 0);
        st32(t.career, r + 0x10, 1);
        st32(t.career, r + 0x14, 4);
        zero(t.career, r + 0x18, r + CareerLocked);
        t.career[r + CareerOwned] = 0;
    }

    void moveStock(uint32_t to, uint32_t from)
    {
        memmove(&t.stock[to * StockStride + 4], &t.stock[from * StockStride + 4], StockBytes);
    }

    void parkCareer()
    {
        std::vector<size_t> drivenNow;
        for (uint32_t i = 0; i < CareerSlots; ++i)
        {
            const uint32_t type = field(Career, i, TypeHash);
            if (!owned(i) || !type || types.resolves(type))
                continue;
            const size_t e = park(Career, i);
            side[e].driven = field(Career, i, Handle) == t.driven;
            if (side[e].driven)
                drivenNow.push_back(e);
            clearCareer(i);
            ++out.parked;
            out.notes.push_back("career slot " + std::to_string(i + 1) + ": " + types.name(type) + " parked"
                                + (side[e].driven ? " (the career's car)" : ""));
        }
        for (size_t e : drivenNow)
        {
            side[e].replacement = 0;
            for (uint32_t j = 0; j < CareerSlots && !side[e].replacement; ++j)
            {
                if (owned(j) && types.resolves(field(Career, j, TypeHash)))
                    side[e].replacement = field(Career, j, Handle);
            }
            if (side[e].replacement)
            {
                t.driven = side[e].replacement;
                out.notes.push_back("the career now drives garage slot " + std::to_string(careerSlotOf(t.driven) + 1));
            }
            else
                out.notes.push_back("no other career car to drive: the career's car slot stays empty until the car "
                                    "returns");
        }
    }

    void parkTuned()
    {
        for (uint32_t i = 0; i < TunedSlots; ++i)
        {
            const uint32_t type = field(Tuned, i, TypeHash);
            if (!field(Tuned, i, Handle) || !type || types.resolves(type))
                continue;
            park(Tuned, i);
            clearTuned(i);
            ++out.parked;
            out.notes.push_back("tuned car " + std::to_string(i + 1) + ": " + types.name(type) + " parked");
        }
    }

    void parkStock()
    {
        uint32_t removed = 0;
        for (uint32_t i = 0; i < t.stockCount && i < StockSlots;)
        {
            const uint32_t handle = field(Stock, i, Handle);
            const auto found = types.stock.find(handle);
            if (found != types.stock.end())
            {
                if (field(Stock, i, StockType) != found->second)
                {
                    st32(t.stock, i * StockStride + StockType, found->second);
                    ++out.remapped;
                    out.notes.push_back("stock car " + types.typeName(found->second) + ": car type index now "
                                        + std::to_string(found->second));
                }
                ++i;
                continue;
            }
            const uint32_t type = field(Stock, i, StockType);
            side[park(Stock, i)].slot = i + removed++;
            for (uint32_t j = i; j + 1 < t.stockCount; ++j)
                moveStock(j, j + 1);
            clearStock(--t.stockCount);
            ++out.parked;
            out.notes.push_back("stock car " + hex8(handle) + " (car type index " + std::to_string(type) + ") parked");
        }
    }

    int careerSlotOf(uint32_t handle)
    {
        for (uint32_t i = 0; i < CareerSlots; ++i)
        {
            if (field(Career, i, Handle) == handle)
                return int(i);
        }
        return -1;
    }

    int stockSlotOf(uint32_t handle)
    {
        for (uint32_t i = 0; i < t.stockCount; ++i)
        {
            if (field(Stock, i, Handle) == handle)
                return int(i);
        }
        return -1;
    }

    void returned(Parked& p, const std::string& what)
    {
        p.returned = true;
        p.stamp = stamp;
        ++out.returned;
        out.notes.push_back(what);
    }

    // The entry follows its record, so a memory copy matches.
    void moved(Parked& p, uint32_t slot, uint32_t handle)
    {
        p.slot = slot;
        st32(p.bytes, Handle - 4, handle);
    }

    void returnStock(Parked& p)
    {
        const uint32_t handle = ld32(p.bytes, Handle - 4);
        const auto found = types.stock.find(handle);
        if (found == types.stock.end())
            return;
        const std::string name = "stock car " + types.typeName(found->second);
        if (stockSlotOf(handle) >= 0)
            return returned(p, name + " is in the profile already");
        if (t.stockCount >= StockSlots)
            return out.notes.push_back(name + " stays parked: the stock car table is full");
        const uint32_t at = p.slot < t.stockCount ? p.slot : t.stockCount;
        for (uint32_t j = t.stockCount; j > at; --j)
            moveStock(j, j - 1);
        ++t.stockCount;
        put(Stock, at, p.bytes);
        st32(t.stock, at * StockStride + StockType, found->second);
        returned(p, name + " returned");
    }

    void returnTuned(Parked& p)
    {
        const uint32_t handle = ld32(p.bytes, Handle - 4), type = ld32(p.bytes, TypeHash - 4);
        if (!types.resolves(type))
            return;
        const std::string name = types.name(type);
        for (uint32_t i = 0; i < TunedSlots; ++i)
        {
            if (field(Tuned, i, Handle) == handle && field(Tuned, i, TypeHash) == type)
                return returned(p, "tuned car " + name + " is in the profile already");
        }
        int target = field(Tuned, p.slot, Handle) == 0 ? int(p.slot) : -1;
        for (uint32_t i = 0; i < TunedSlots && target < 0; ++i)
        {
            if (field(Tuned, i, Handle) == 0)
                target = int(i);
        }
        if (target < 0)
            return out.notes.push_back("tuned car " + name + " stays parked: all " + std::to_string(TunedSlots)
                                       + " tuned car slots are in use");
        if (uint32_t(target) != p.slot)
            moved(p, uint32_t(target), stringHash(slotHandle("TUNED_CAR_", uint32_t(target))));
        put(Tuned, uint32_t(target), p.bytes);
        returned(p, "tuned car " + name + " returned to slot " + std::to_string(target + 1));
    }

    void returnCareer(Parked& p)
    {
        const uint32_t handle = ld32(p.bytes, Handle - 4), type = ld32(p.bytes, TypeHash - 4);
        if (!types.resolves(type))
            return;
        const std::string name = types.name(type);
        for (uint32_t i = 0; i < CareerSlots; ++i)
        {
            if (owned(i) && field(Career, i, Handle) == handle && field(Career, i, TypeHash) == type)
                return returned(p, "career car " + name + " is in the profile already");
        }
        int target = !owned(p.slot) ? int(p.slot) : -1;
        for (uint32_t i = 0; i < CareerSlots && target < 0; ++i)
        {
            if (!owned(i) && !locked(i))
                target = int(i);
        }
        if (target < 0)
            return out.notes.push_back("career car " + name + " stays parked: no free garage slot");
        const bool drive = p.driven
                           && (p.replacement ? t.driven == p.replacement : t.driven == handle && !owned(p.slot));
        const uint32_t now = stringHash(slotHandle("CAREER_SLOT_", uint32_t(target)));
        if (uint32_t(target) != p.slot)
            moved(p, uint32_t(target), now);
        put(Career, uint32_t(target), p.bytes);
        if (drive)
            t.driven = now;
        returned(p, "career car " + name + " returned to garage slot " + std::to_string(target + 1)
                    + (drive ? ", the career's car again" : ""));
    }

    void merge(const Tables& defaults, uint32_t stockTypes)
    {
        for (uint32_t i = 0; i < defaults.stockCount && i < StockSlots; ++i)
        {
            const size_t r = i * StockStride;
            const uint32_t handle = ld32(defaults.stock, r + Handle), type = ld32(defaults.stock, r + StockType);
            if (type < stockTypes || stockSlotOf(handle) >= 0)
                continue;
            if (t.stockCount >= StockSlots)
            {
                out.notes.push_back("stock car table: " + types.typeName(type) + " not added, the table is full");
                continue;
            }
            memcpy(&t.stock[t.stockCount * StockStride + 4], &defaults.stock[r + 4], StockBytes);
            ++t.stockCount;
            ++out.added;
            out.notes.push_back("stock car table: " + types.typeName(type) + " added");
        }
    }
};

}

Tables::Tables()
    : stock(StockSlots * StockStride), tuned(TunedSlots * TunedStride), career(CareerSlots * CareerStride)
{
}

uint32_t stringHash(const std::string& text)
{
    uint32_t hash = 0xFFFFFFFF;
    for (unsigned char c : text)
        hash = hash * 33 + c;
    return hash;
}

Outcome apply(Tables& tables, const Tables& defaults, const std::vector<CarType>& types, uint32_t stockTypes,
              std::vector<Parked>& side, uint64_t profileStamp)
{
    const uint64_t stamp = profileStamp;
    Outcome out;
    const Types known(types);
    const std::string sideBefore = serialize(side);
    const Tables before = tables;

    for (size_t i = 0; i < side.size();)
    {
        if (side[i].returned && side[i].stamp != stamp)
        {
            out.notes.push_back(std::string(KindNames[side[i].kind]) + " car of slot "
                                + std::to_string(side[i].slot + 1)
                                + ": the profile was saved with it returned, no longer kept");
            side.erase(side.begin() + long(i));
            ++out.dropped;
            continue;
        }
        side[i].returned = false;
        ++i;
    }

    Editor edit{ tables, known, side, out, stamp };
    edit.parkCareer();
    edit.parkTuned();
    edit.parkStock();
    for (Parked& p : side)
    {
        if (p.returned)
            continue;
        if (p.kind == Stock)
            edit.returnStock(p);
        else if (p.kind == Tuned)
            edit.returnTuned(p);
        else
            edit.returnCareer(p);
    }
    edit.merge(defaults, stockTypes);

    out.sideChanged = serialize(side) != sideBefore;
    out.tablesChanged = tables.stock != before.stock || tables.stockCount != before.stockCount
                        || tables.tuned != before.tuned || tables.career != before.career
                        || tables.driven != before.driven;
    return out;
}

std::string serialize(const std::vector<Parked>& side)
{
    std::string text = std::string(Header) + "\n";
    for (const Parked& p : side)
    {
        char head[96];
        snprintf(head, sizeof(head), "%s %u %s %d %08X %016llX ", KindNames[p.kind], unsigned(p.slot),
                 p.returned ? "returned" : "parked", p.driven ? 1 : 0, unsigned(p.replacement),
                 static_cast<unsigned long long>(p.stamp));
        text += head;
        static const char Digits[] = "0123456789ABCDEF";
        for (uint8_t b : p.bytes)
        {
            text += Digits[b >> 4];
            text += Digits[b & 15];
        }
        text += '\n';
    }
    return text;
}

bool parse(const std::string& text, std::vector<Parked>* side)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != Header)
        return false;
    std::vector<Parked> cars;
    while (std::getline(in, line))
    {
        std::istringstream fields(line);
        std::string kind, state, replacement, stamp, hex, extra;
        long long slot = -1;
        int driven = -1;
        if (!(fields >> kind >> slot >> state >> driven >> replacement >> stamp >> hex) || (fields >> extra))
            return false;
        Parked p;
        int k = 0;
        while (k < 3 && kind != KindNames[k])
            ++k;
        if (k == 3 || slot < 0 || slot >= static_cast<long long>(Slots[k]) || (state != "parked" && state != "returned")
            || (driven != 0 && driven != 1) || replacement.size() != 8 || stamp.size() != 16
            || hex.size() != 2 * Sizes[k] || hex.find_first_not_of("0123456789ABCDEF") != std::string::npos
            || replacement.find_first_not_of("0123456789ABCDEF") != std::string::npos
            || stamp.find_first_not_of("0123456789ABCDEF") != std::string::npos)
            return false;
        p.kind = Kind(k);
        p.slot = uint32_t(slot);
        p.returned = state == "returned";
        p.driven = driven == 1;
        p.replacement = uint32_t(strtoul(replacement.c_str(), nullptr, 16));
        p.stamp = strtoull(stamp.c_str(), nullptr, 16);
        p.bytes.resize(Sizes[k]);
        for (size_t i = 0; i < p.bytes.size(); ++i)
            p.bytes[i] = uint8_t(strtoul(hex.substr(2 * i, 2).c_str(), nullptr, 16));
        cars.push_back(std::move(p));
    }
    *side = std::move(cars);
    return true;
}

}}
