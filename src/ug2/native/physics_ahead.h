#ifndef UG2_NATIVE_PHYSICS_AHEAD_H_
#define UG2_NATIVE_PHYSICS_AHEAD_H_

// 0x5B4DC0 calls of a SetRideInfo run ahead on a ride copy on the cars' thread (src/roam/ridemerge.cpp), taken by
// sub_5b4dc0 if their inputs match.

#include <native/common.h>

#include <cstring>

namespace ug2 { namespace native { namespace physics_ahead {

using x86::reg32;

const reg32 Span = 0x8f0;   // the RideInfo, from 16 bytes before the physics info
const reg32 Scratch = 0x86b620, ScratchSize = 0x5c * 4;    // 0x5B5AB0's static torque curve, 92 floats

struct Call
{
    reg32 mode, a, b;       // 0x5B4DC0's stack arguments
    reg32 eax, ecx, edx;    // as it leaves them
    uint32_t depth;         // x87 depth after
    bool curve;             // 0x5B5AB0 ran: its scratch as the call left it
    uint8_t in[Span], out[Span], scratch[ScratchSize];
};

struct Plan
{
    static const int Calls = 2;
    reg32 ride = 0;         // the live RideInfo
    Call calls[Calls];
    int n = 0, next = 0;
    uint32_t taken = 0, missed = 0;
};

// Where a copy's calls are recorded: the copy's RideInfo and the addresses its pointers are moved to.
struct Recorder
{
    reg32 copy = 0, ride = 0;               // the copy, the live RideInfo it stands for
    reg32 source = 0, sourceLive = 0;       // the copied ride, and the one it stands for
    Plan* plan = nullptr;
    bool failed = false;
};

// 0x5B5AB0's scratch on this thread; 0: the game's.
inline reg32& scratch()
{
    static thread_local reg32 value = 0;
    return value;
}

// 0x5B5AB0 calls on this thread.
inline uint32_t& curves()
{
    static thread_local uint32_t value = 0;
    return value;
}

// A 0x5B5AB0 call wrote below its scratch (no samples).
inline bool& scratchBelow()
{
    static thread_local bool value = false;
    return value;
}

// The game thread's offered plan.
inline Plan*& plan()
{
    static thread_local Plan* value = nullptr;
    return value;
}

// The cars' thread's recorder.
inline Recorder*& recorder()
{
    static thread_local Recorder* value = nullptr;
    return value;
}

// A copy's pointer moved to what it stands for.
inline reg32 moved(const Recorder& r, reg32 v)
{
    if (v - r.copy < Span + 0x10)
        return v - r.copy + r.ride;
    if (r.source && v - r.source < Span + 0x10)
        return v - r.source + r.sourceLive;
    return v;
}

inline void copyMoved(const Recorder& r, uint8_t* to, reg32 from)
{
    std::memcpy(to, rc::host(from), Span);
    for (reg32 o = 0; o + 4 <= Span; o += 4)
    {
        reg32 v;
        std::memcpy(&v, to + o, 4);
        v = moved(r, v);
        std::memcpy(to + o, &v, 4);
    }
}

}}}

#endif
