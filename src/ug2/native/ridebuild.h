#ifndef UG2_NATIVE_RIDEBUILD_H_
#define UG2_NATIVE_RIDEBUILD_H_

// A RideInfo's stock parts (0x637040) on guest memory or a copy of it, and a small cache of their results keyed by
// everything they read: the car type, the slots, the flag, the game's flow state and the database's generation.

#include <native/carparts.h>

#include <cstring>

namespace ug2 { namespace native { namespace carparts {

const reg32 RideSize = 0x8f0, PartsAt = 0x590, VisibleAt = 0x838, StyleAt = 0x581, SlotCount = 0xaa;

// A RideInfo's bytes: guest memory at at, or a copy of them; strayed: a write fell outside a copy.
struct Ride
{
    reg32 at;
    uint8_t* bytes;
    bool copy = false, strayed = false;

    reg32 ld32(reg32 at) const
    {
        reg32 v;
        memcpy(&v, bytes + at, 4);
        return v;
    }
    void st32(reg32 at, reg32 v) { memcpy(bytes + at, &v, 4); }
    uint8_t ld8(reg32 at) const { return bytes[at]; }
    void st8(reg32 at, uint8_t v) { bytes[at] = v; }
    reg32 part(reg32 slot) const { return ld32(PartsAt + 4 * slot); }
    // A byte at any offset, as the guest writes it.
    void poke8(reg32 offset, uint8_t v)
    {
        if (offset < RideSize)
            st8(offset, v);
        else if (copy)
            strayed = true;
        else
            rc::st8(at + offset, v);
    }
};

inline Ride guestRide(reg32 at)
{
    return Ride{at, rc::host(at)};
}

inline Ride copyRide(reg32 at, uint8_t* bytes)
{
    return Ride{at, bytes, true};
}

// What UpdatePartsEnabled reads of the game besides the ride and the database.
struct Flow
{
    reg32 state;        // GameFlowManager 0x8654A4
    uint8_t hidden;     // 0x839BC1
};

inline Flow flowNow()
{
    return Flow{rc::ld32(0x8654a4), uint8_t(rc::ld8(0x839bc1))};
}

// Stock parts' inputs: everything 0x637040 and one UpdatePartsEnabled read off the ride and the game.
struct StockKey
{
    uint32_t generation;
    reg32 type, flag, flow;
    uint8_t hidden, style, pad[2];
    reg32 parts[SlotCount];
};

// Stock parts' outputs: the ride's slots, shown flags and slot 0xA1's kind byte, Pair, and the registers left.
struct StockResult
{
    reg32 parts[SlotCount];
    uint8_t visible[SlotCount];
    uint8_t style, pad[1];
    reg32 pair[2];
    Regs regs;
};

// RideInfo::UpdatePartsEnabled 0x61BCD0, the game's own (thiscall; frame: its esp - 0x98): eax, ecx, edx as left.
Regs update(Ride& ride, const Ctx& ctx, const Flow& flow, reg32 frame, reg32 edx);

// One UpdatePartsEnabled at the end leaves what one after each part does: each rewrites the slots it reads after
// writing them, except the wide body's decal slots, written only while slot 6 is a wide body; so slot 6 must not be one
// to begin with.
inline bool onceExact(const Ride& ride)
{
    const reg32 body = ride.part(6);
    return !body || !(rc::ld8(body + 5) >> 5);
}

// RideInfo stock parts 0x637040 with one UpdatePartsEnabled at the end (onceExact; frame: its esp - 0x20).
Regs stockParts(Ride& ride, reg32 flag, const Ctx& ctx, const Flow& flow, reg32 frame);

// The hashes of the four kit names 0x637040 searches with.
void kitHashes(reg32* kit);

StockKey stockKey(const Ride& ride, reg32 flag, const Flow& flow);
void takeResult(const Ride& ride, const reg32* pair, const Regs& regs, StockResult& out);
void putResult(Ride ride, reg32* pair, const StockResult& in);

// Kept results (stock_parts_cache); find copies a hit out.
bool findStock(const StockKey& key, StockResult& out);
void keepStock(const StockKey& key, const StockResult& result);
// Game thread: the cache's numbers in the log now and then.
void logStock();

// A remote car's parts as roam_game.c's build_ride makes them after RideInfo::Init and the performance parts: the
// stock parts, then the record's by key and owner (NewGetCarPart, six tries), then UpdatePartsEnabled.
struct RideOrder
{
    reg32 type;
    bool stock;                 // the stock parts only
    int count;
    struct
    {
        uint8_t slot;
        uint32_t key, owner;
    } part[SlotCount];
    uint8_t look[4];            // RideInfo +4..+7
};

struct RideMade
{
    int missing;
    char miss[48];              // the missing slots, " 0x%x" each
    reg32 pair[2];
    bool kept, strayed;         // stock parts from the cache; not made (a write outside the copy, or not onceExact)
};

// On bytes, a copy of the ride at at; reads only the database and constant game data. Any thread, its own index.
void buildRide(uint8_t* bytes, reg32 at, const RideOrder& order, const Flow& flow, Index& groups, RideMade& made);

}}}

#endif /* !UG2_NATIVE_RIDEBUILD_H_ */
