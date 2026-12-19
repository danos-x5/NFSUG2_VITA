// RidePhysicsInfo::RebuildPhysicsInfo 0x5B4DC0 (thiscall, ret 0xC): NFSU2 Unlimiter's, track width from part attributes.

#include "unlimiter_guest.h"
#include "../mods_runtime.h"
#include <native/physics_ahead.h>
#include <platform/switches.h>

#ifdef DEV_TOOLS
#include <platform/log.h>
#endif

namespace ug2
{

void sub_5b4dc0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_61b500(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

using namespace unl;

namespace
{

float asFloat(reg32 value)
{
    float f;
    memcpy(&f, &value, 4);
    return f;
}

// Tire offsets of the RideInfo 16 bytes before the physics.
bool tireOffsets(win32::WinApplication* app, x86::CPU& cpu, reg32 physics, float* front, float* rear)
{
    const reg32 ride = physics - 16;
    const reg32 fender = rc::ld32(ride + 4 * (356 + 23)), quarter = rc::ld32(ride + 4 * (356 + 24));
    const reg32 wide = rc::ld32(ride + 4 * (356 + 6));
    auto read = [&](reg32 part, const char* key, float* out) {
        if (!call(app, cpu, sub_61b500, { hash(key), 0 }, part))
            return false;
        *out = asFloat(cpu.eax);
        return true;
    };
    *front = *rear = 0;
    if (wide && rc::ld8(ride + 2104 + 6) == 1)
        return read(wide, "FRONT_TIRE_OFFSET", front) && read(wide, "REAR_TIRE_OFFSET", rear);
    if (fender && rc::ld8(ride + 2104 + 23) == 1 && !read(fender, "FRONT_TIRE_OFFSET", front))
        return false;
    return !(quarter && rc::ld8(ride + 2104 + 24) == 1 && !read(quarter, "REAR_TIRE_OFFSET", rear));
}

void original(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 physics = cpu.ecx, type = rc::ld32(physics);
    if (!modrt::unlExtraCustomization || type == 0xffffffff)
    {
        sub_5b4dc0_guest(app, cpu);
        return;
    }
    float front = 0, rear = 0;
    if (!tireOffsets(app, cpu, physics, &front, &rear))
        return;
    cpu.ecx = physics;
    if (front == 0 && rear == 0)
    {
        sub_5b4dc0_guest(app, cpu);
        return;
    }
    // NFSU2 Unlimiter 3.1.1.1337 [Main] EnableExtraCustomization: deviation: the game's 0x5B4DC0 on offset car data
    const reg32 info = rc::ld32(unlimiter::CarTypeInfoArray) + type * unlimiter::CarTypeInfoSize + 0x110;
    static const int Index[8] = { 11, 12, 23, 24, 35, 36, 47, 48 };
    reg32 saved[8];
    for (int k = 0; k < 8; ++k)
    {
        const reg32 at = info + 4 * reg32(Index[k]);
        saved[k] = rc::ld32(at);
        const float offset = k < 4 ? front : rear;
        const bool add = k == 0 || k == 1 || k == 6 || k == 7;
        rc::stf32(at, add ? rc::ldf32(at) + offset : rc::ldf32(at) - offset);
    }
    sub_5b4dc0_guest(app, cpu);
    for (int k = 0; k < 8; ++k)
        rc::st32(info + 4 * reg32(Index[k]), saved[k]);
}

namespace ahead = physics_ahead;

// Cars' thread: records the call on the copy.
void record(win32::WinApplication* app, x86::CPU& cpu, ahead::Recorder& r)
{
    ahead::Plan& p = *r.plan;
    if (p.n >= ahead::Plan::Calls || modrt::unlExtraCustomization)
    {
        r.failed = true;
        original(app, cpu);
        return;
    }
    ahead::Call& c = p.calls[p.n];
    const reg32 ride = cpu.ecx - 0x10;
    c.mode = argument(cpu, 0);
    c.a = argument(cpu, 1);
    c.b = argument(cpu, 2);
    ahead::copyMoved(r, c.in, ride);
    const uint32_t curves = ahead::curves();
    ahead::scratchBelow() = false;
    original(app, cpu);
    ahead::copyMoved(r, c.out, ride);
    c.curve = ahead::curves() != curves;
    if (c.curve)
        memcpy(c.scratch, rc::host(ahead::scratch()), ahead::ScratchSize);
    if (ahead::scratchBelow())
        r.failed = true;
    c.eax = ahead::moved(r, cpu.eax);
    c.ecx = ahead::moved(r, cpu.ecx);
    c.edx = ahead::moved(r, cpu.edx);
    c.depth = cpu.fpu.count;
    ++p.n;
}

bool matches(const ahead::Call& c, x86::CPU& cpu, reg32 ride)
{
    return argument(cpu, 0) == c.mode && argument(cpu, 1) == c.a && argument(cpu, 2) == c.b &&
           !memcmp(rc::host(ride), c.in, ahead::Span);
}

#ifdef DEV_TOOLS
// free_roam_physics_check: runs in place, compares with the ahead result.
void compare(win32::WinApplication* app, x86::CPU& cpu, const ahead::Call& c, reg32 ride)
{
    static uint32_t s_compared, s_mismatches;
    original(app, cpu);
    int first = -1;
    for (reg32 o = 0; o < ahead::Span && first < 0; ++o)
        if (rc::ld8(ride + o) != c.out[o])
            first = int(o);
    const bool ok = first < 0 && cpu.eax == c.eax && cpu.ecx == c.ecx && cpu.edx == c.edx && cpu.fpu.count == c.depth &&
                    (!c.curve || !memcmp(rc::host(ahead::Scratch), c.scratch, ahead::ScratchSize));
    ++s_compared;
    if (!ok && ++s_mismatches <= 5)
        pf::logInfo("check physics ahead: mismatch at +0x%x (live %02x, ahead %02x), eax %08x/%08x ecx %08x/%08x edx "
                    "%08x/%08x depth %u/%u", unsigned(first < 0 ? 0 : first), first < 0 ? 0u : unsigned(rc::ld8(ride + reg32(first))),
                    first < 0 ? 0u : unsigned(c.out[first]), unsigned(cpu.eax), unsigned(c.eax), unsigned(cpu.ecx),
                    unsigned(c.ecx), unsigned(cpu.edx), unsigned(c.edx), unsigned(cpu.fpu.count), unsigned(c.depth));
    if (!ok || s_compared % 20 == 0)
        pf::logInfo("check physics ahead: %u compared, %u mismatches", unsigned(s_compared), unsigned(s_mismatches));
}
#endif

// Game thread: takes the ahead result if its inputs match.
bool taken(win32::WinApplication* app, x86::CPU& cpu, ahead::Plan& p)
{
    const reg32 ride = cpu.ecx - 0x10;
    if (ride != p.ride || p.next >= p.n)
        return false;
    const ahead::Call& c = p.calls[p.next++];
    if (!matches(c, cpu, ride))
    {
        ++p.missed;
        return false;
    }
    ++p.taken;
#ifdef DEV_TOOLS
    if (NFSU_DEV_BOOL_CACHED("free_roam_physics_check", false))
    {
        compare(app, cpu, c, ride);
        return true;
    }
#endif
    memcpy(rc::host(ride), c.out, ahead::Span);
    if (c.curve)
        memcpy(rc::host(ahead::Scratch), c.scratch, ahead::ScratchSize);
    cpu.eax = c.eax;
    cpu.ecx = c.ecx;
    cpu.edx = c.edx;
    cpu.fpu.count = c.depth;
    cpu.esp += 16;
    return true;
}

}

void sub_5b4dc0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (ahead::Recorder* r = ahead::recorder())
    {
        record(app, cpu, *r);
        return;
    }
    if (ahead::Plan* p = ahead::plan())
        if (taken(app, cpu, *p))
            return;
    original(app, cpu);
}

}

}
