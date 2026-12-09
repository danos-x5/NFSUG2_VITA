// Native sub_5b06a0, ComputeMiscStats (thiscall): a launch stepped at 60 Hz sets the 0-60, 0-100 and quarter-mile
// stats. Exact to the guest, NFSU2 Unlimiter's loop exit included.

#include <native/check.h>
#include <native/common.h>
#include <native/physics.h>
#include <native/shadow.h>
#include <platform/switches.h>

#include "../unlimiter.h"
#include "../../dev/cartime.h"

namespace ug2
{

void sub_5b06a0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_59a350(win32::WinApplication* app, x86::CPU& cpu);
void sub_5ac7d0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

bool unlimiterMiscStatsSettled(x86::reg32 stats);

namespace
{

using x86::reg32;

constexpr reg32 Steps = 0xf423f;
constexpr reg32 CaveAt = 0x5b0983, CaveExit = 0x5b0994;

float asFloat(reg32 value)
{
    float f;
    memcpy(&f, &value, 4);
    return f;
}

// sub_5764d0 on the torque curve (9 points) the guest builds in its frame; ecx as it leaves it.
struct Curve
{
    Real base, scale, zero, one;
    float table[9];

    Real at(float argument, reg32& ecx) const
    {
        Real p = Real(argument);
        p -= base;
        p *= scale;
        const float stored = float(p);
        reg32 idx;
        if (__builtin_expect((bits(stored) & 0x7fffffffu) < 0x4f000000u, 1))
            idx = reg32(x86::sreg32(p));
        else
        {
            idx = reg32(physics::wideTrunc(stored));
            p = Real(stored);
        }
        ecx = idx;
        if (x86::sreg32(idx) < 0 || p < zero)
            return Real(table[0]);
        if (!(x86::sreg32(idx) < 8))
            return Real(table[8]);
        Real fi = Real(x86::sreg32(idx));
        if (fi > p)
            fi -= one;
        fi = p - fi;
        Real w = one;
        w -= fi;
        w *= Real(table[idx]);
        fi *= Real(table[idx + 1]);
        Real r = w;
        r += fi;
        return r;
    }
};

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("physics_stats_native"))
    {
        sub_5b06a0_guest(app, cpu);
        return;
    }
    const reg32 entry = cpu.esp, self = cpu.ecx, fpuCount = cpu.fpu.count;
    const reg32 ebx = cpu.ebx, ebp = cpu.ebp, esi = cpu.esi, edi = cpu.edi;
    const reg32 frame = entry - 0x98;
    const reg32 shiftPoints = frame + 0x50, gearOut = frame + 0x74;

    Real scale = ld(self + 0x228);
    const reg32 low = rc::ld32(self + 0x220);
    scale -= Real(asFloat(low));
    scale = ld(0x7881f4) / scale;
    const float curveScale = float(scale);

    cpu.ecx = self;
    cpu.ebp = self + 0x220;
    cpu.esi = self;
    cpu.edi = self + 0x1e0;
    cpu.esp = frame - 4;
    cpu.fpu.count = fpuCount;
    sub_59a350(app, cpu);
    if (cpu.terminate)
        return;
    rc::stf32(self + 0xc, float(Real(cpu.fpu.regs[(fpuCount + 1) & 7])));
    rc::st32(self + 0x14, 0);
    rc::st32(self + 0x18, 0);
    rc::st32(self + 0x20, 0);
    rc::st32(self + 0x1c, 0);

    const Real blend = ld(self + 0x1f0);
    Real rest = ld(0x784250);
    const reg32 mass = rc::ld32(self + 0x140);
    rest -= blend;
    Real ratio = blend;
    ratio *= ld(self + 0xb0);
    Real other = rest;
    other *= ld(self + 0x50);
    ratio += other;
    const float finalRatio = float(ratio);
    rest *= ld(self + 0x1e8);
    Real tyre = blend;
    tyre *= ld(self + 0x1ec);
    rest += tyre;
    const float radius = float(rest);

    cpu.ebx = 0;
    cpu.esp = frame - 0x14;
    rc::st32(frame - 0x10, self + 0x1e0);
    rc::st32(frame - 0xc, self + 0x220);
    rc::st32(frame - 8, shiftPoints);
    rc::st32(frame - 4, gearOut);
    cpu.fpu.count = fpuCount;
    sub_5ac7d0(app, cpu);
    if (cpu.terminate)
        return;
    reg32 ecx = cpu.ecx, edx = cpu.edx;

    const Real one = ld(0x784250), zero = ld(0x7d7d3c), half = ld(0x784260), dt = ld(0x7a1ac4);
    const Real toRpm = ld(0x7a1d28), shiftMargin = ld(0x7fc294), toMph = ld(0x78426c);
    const Real sixty = ld(0x787590), hundred = ld(0x784258), quarterMile = ld(0x7a20b8);
    const Real drag = ld(self + 0x290), weight = ld(self + 0x140), massAtStart = Real(asFloat(mass));
    const bool cave = unlimiter::miscStatsExit;
    Curve torque = {Real(asFloat(low)), Real(curveScale), zero, one, {}};
    for (reg32 k = 0; k < 9; ++k)
        torque.table[k] = rc::ldf32(self + 0x230 + 4 * k);

    Real inverse = one;
    inverse /= Real(finalRatio);
    const float inverseRatio = float(inverse);
    float speed = 0, time = 0, distance = 0, clutch = 1;
    reg32 stat14 = 0, stat18 = 0, stat1c = 0, stat20 = 0;
    reg32 gear = self + 0x208, shift = frame + 0x58, step = 0;
    float gearRatio = rc::ldf32(gear), shiftPoint = rc::ldf32(shift);
    bool clutchOut = true, shifted = false, caveRan = false, caveExit = false;
    Real lastCompared = zero;
    while (x86::sreg32(step) < x86::sreg32(Steps))
    {
        Real rpm = inverse;
        rpm *= Real(speed);
        rpm *= Real(gearRatio);
        rpm *= Real(radius);
        rpm *= toRpm;
        const float engine = float(rpm);
        Real force;
        Real point = shiftMargin;
        if (!shifted && (point += Real(shiftPoint), point <= Real(engine)))
        {
            shifted = true;
            Real c = dt;
            c *= ld(clutchOut ? 0x7fc298 : 0x7fc2a0);
            c += Real(clutch);
            clutch = float(c);
            if (c <= zero)
            {
                clutch = 0;
                clutchOut = false;
            }
            else if (Real(clutch) >= one)
            {
                shifted = false;
                shift += 4;
                clutch = 1.0f;
                clutchOut = true;
                gear += 4;
                gearRatio = rc::ldf32(gear);
                shiftPoint = rc::ldf32(shift);
            }
            force = zero;
        }
        else
        {
            shifted = false;
            force = torque.at(engine, ecx);
            force *= Real(gearRatio);
            force *= Real(radius);
            force *= Real(inverseRatio);
            force /= massAtStart;
        }
        Real resist = Real(speed);
        resist *= drag;
        resist *= Real(speed);
        resist /= weight;
        force -= resist;
        Real clock = dt;
        clock += Real(time);
        time = float(clock);
        force *= dt;
        Real travel = half;
        travel *= force;
        travel += Real(speed);
        travel *= dt;
        travel += Real(distance);
        distance = float(travel);
        force += Real(speed);
        speed = float(force);

        if (Real(asFloat(stat14)) == zero && Real(speed) * toMph >= sixty)
        {
            ecx = rc::ld32(self);
            Real at = Real(time);
            at *= ld(0x7fc120 + ecx * 4);
            stat14 = bits(float(at));
            rc::st32(self + 0x14, stat14);
        }
        if (Real(asFloat(stat18)) == zero && Real(speed) * toMph >= hundred)
        {
            edx = rc::ld32(self);
            Real at = Real(time);
            at *= ld(0x7fc1d8 + edx * 4);
            stat18 = bits(float(at));
            rc::st32(self + 0x18, stat18);
        }
        if (Real(asFloat(stat1c)) == zero && Real(distance) >= quarterMile)
        {
            stat1c = bits(time);
            stat20 = bits(speed);
            ecx = stat20;
            rc::st32(self + 0x1c, stat1c);
            rc::st32(self + 0x20, stat20);
        }
        const reg32 stats[4] = {stat14, stat18, stat1c, stat20};
        bool done = true;
        for (int k = 0; k < 4 && done; ++k)
        {
            lastCompared = Real(asFloat(stats[k]));
            done = !(lastCompared == zero);
        }
        if (!done && cave)
        {
            caveRan = true;
            // NFSU2 Unlimiter 3.1.1.1337 [Car capacity] ComputeMiscStats: deviation (performance only): native::unlimiterMiscStatsLoop
            if ((stat1c << 1) != 0 && (stat20 << 1) != 0 && unlimiterMiscStatsSettled(self))
            {
                edx = Steps;
                caveExit = true;
                break;
            }
        }
        edx = ++step;
        if (done)
            break;
    }
    if (caveRan)
        cpu.ip = caveExit ? CaveExit : CaveAt;
    cpu.fpu.compare(lastCompared, zero);
    cpu.ecx = ecx;
    cpu.edx = edx;
    cpu.ebx = ebx;
    cpu.ebp = ebp;
    cpu.esi = esi;
    cpu.edi = edi;
    cpu.esp = entry + 4;
    cpu.fpu.count = fpuCount;
}

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    spans.push_back({cpu.ecx + 0xc, 4, false});
    spans.push_back({cpu.ecx + 0x14, 16, false});
}

const x86::reg8 compared = shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Esp | shadow::Ebp | shadow::Esi |
                           shadow::Edi;
const shadow::Spec spec = {"sub_5b06a0", compared, 0, false, false};
check::Stats s_check = {"sub_5b06a0"};

}

void sub_5b06a0(win32::WinApplication* app, x86::CPU& cpu)
{
    dev::CarTime t(0x5b06a0);
    if (NFSU_DEV_BOOL_CACHED("physics_stats_check", false)) [[unlikely]]
        check::compare(s_check, compared, app, cpu, body, sub_5b06a0_guest, declare);
    else
        shadow::call(spec, app, cpu, body, sub_5b06a0_guest, declare);
}

}}
