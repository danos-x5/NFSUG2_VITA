// Native sub_5b5ab0 (cdecl; table, physics): a torque curve built in the static scratch 0x86B620, sampled into the
// table; the cars' thread passes its own scratch (physics_ahead.h).

#include <native/common.h>
#include <native/physics_ahead.h>
#include <platform/switches.h>

namespace ug2
{

void sub_5b5ab0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5ac7d0(win32::WinApplication* app, x86::CPU& cpu);
void sub_5764d0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::Float;
using x86::reg32;
using x86::sreg32;

Float ldf(reg32 address)
{
    return Float(rc::ldf32a(address));
}

// The guest's frame: F is esp after its four pushes.
void body(win32::WinApplication* app, x86::CPU& cpu, reg32 scratch)
{
    const reg32 entry = cpu.esp, ebp = cpu.ebp, esi = cpu.esi, edi = cpu.edi, depth = cpu.fpu.count;
    const reg32 F = entry - 0x98, physics = rc::ld32(entry + 8), table = rc::ld32(entry + 4);
    const reg32 front = physics + 0x1e0, back = physics + 0x220;

    const Float a = ldf(physics + 0x1f0);
    Float b = Float(rc::bitsF32(0x3f800000u));
    b -= a;
    Float mixed = a;
    mixed *= ldf(physics + 0xb0);
    Float other = b;
    other *= ldf(physics + 0x50);
    mixed += other;
    rc::st32(F - 4, F + 0x74);
    rc::st32(F - 8, F + 0x50);
    rc::st32(F - 12, back);
    rc::st32(F - 16, front);
    rc::st32(F + 0x14, rc::ld32(physics + 0x140));
    rc::stf32a(F + 0x20, float(mixed));
    b *= ldf(front + 0x8);
    Float c = a;
    c *= ldf(front + 0xc);
    b += c;
    rc::stf32a(F + 0x18, float(b));
    cpu.esp = F - 20;
    cpu.ebp = physics;
    cpu.esi = front;
    cpu.edi = back;
    cpu.fpu.count = depth;
    sub_5ac7d0(app, cpu);
    if (cpu.terminate)
        return;

    Float x = ldf(back + 0x8);
    rc::stf32a(F + 0x30, float(x));
    rc::st32(F + 0x2c, rc::ld32(back));
    x -= ldf(F + 0x2c);
    x = Float(Float(rc::bitsF32(0x41000000u))) / Float(x);
    rc::st32(F + 0x38, back + 0x10);
    rc::st32(F + 0x28, 9);
    rc::st32(F + 0x1c, 0);
    rc::st32(F + 0x10, 0);
    rc::stf32a(F + 0x34, float(x));
    x = Float(rc::bitsF32(0x3f800000u));
    x /= ldf(F + 0x20);
    rc::stf32a(F + 0x20, float(x));

    reg32 point = 2, weight = front + 0x28, count = 0;
    for (;;)
    {
        Float y = ldf(F + 0x20);
        y *= ldf(F + 0x10);
        y *= ldf(weight);
        y *= ldf(F + 0x18);
        y *= Float(rc::bitsF32(0x4118c9f3u));
        rc::stf32a(F + 0x24, float(y));
        if (double(y) >= double(ldf(F + point * 4 + 0x50)))
        {
            const reg32 last = rc::ld32(front + 0x18) + 2;
            ++point;
            weight += 4;
            if (sreg32(point) >= sreg32(last))
                break;
        }
        rc::st32(F - 4, rc::ld32(F + 0x24));
        cpu.ecx = F + 0x28;
        cpu.esp = F - 8;
        cpu.edi = point;
        cpu.fpu.count = depth;
        sub_5764d0(app, cpu);
        if (cpu.terminate)
            return;
        Float v = cpu.fpu.regs[(depth + 1) & 7];
        v *= ldf(weight);
        count = rc::ld32(F + 0x1c) + 1;
        v *= ldf(F + 0x18);
        rc::st32(F + 0x1c, count);
        v *= ldf(F + 0x20);
        v /= ldf(F + 0x14);
        rc::stf32a(count * 4 + scratch - 4, float(v));
        Float step = ldf(F + 0x10);
        step += Float(rc::bitsF32(0x3faba892u));
        rc::stf32a(F + 0x10, float(step));
        if (sreg32(count) >= 0x5c)
            break;
    }

    count = rc::ld32(F + 0x1c);
    const reg32 used = count - 1;
    rc::st32(F + 0x14, used);
    if (sreg32(used) < 0x5c)
    {
        if (sreg32(used) < 0)
            physics_ahead::scratchBelow() = true;
        const reg32 n = 0x5c - used;
        reg32 at = used * 4 + scratch;
        if (rc::repStore(cpu.flags.df, cpu.ees + at, n, 4, 0))
            at += n * 4;
        else
            for (reg32 k = n; k != 0; --k)
            {
                rc::st32(cpu.ees + at, 0);
                at += cpu.flags.df ? 0u - 4u : 4u;
            }
    }

    const reg32 span = rc::ld32(F + 0x10);
    Float scale = Float(sreg32(rc::ld32(F + 0x14)));
    rc::st32(F + 0x18, span);
    scale /= ldf(F + 0x18);
    rc::st32(F + 0x44, span);
    rc::st32(F + 0x3c, count);
    rc::st32(F + 0x40, 0);
    rc::st32(F + 0x4c, scratch);
    rc::st32(F + 0x1c, 0);
    rc::stf32a(F + 0x48, float(scale));
    reg32 ecx = span, k = 0;
    if (sreg32(rc::ld32(table)) > 0)
    {
        rc::st32(F + 0x18, span);
        do
        {
            Float at = Float(sreg32(rc::ld32(F + 0x1c)));
            rc::st32(F + 0x14, rc::ld32(table) - 1);
            at *= ldf(F + 0x10);
            at /= Float(sreg32(rc::ld32(F + 0x14)));
            rc::stf32a(F - 4, float(at));
            cpu.ecx = F + 0x3c;
            cpu.esp = F - 8;
            cpu.esi = table;
            cpu.edi = k;
            cpu.fpu.count = depth;
            sub_5764d0(app, cpu);
            if (cpu.terminate)
                return;
            ecx = cpu.ecx;
            rc::stf32a(rc::ld32(table + 0x10) + k * 4, float(cpu.fpu.regs[(depth + 1) & 7]));
            ++k;
            rc::st32(F + 0x1c, k);
        } while (sreg32(k) < sreg32(rc::ld32(table)));
    }

    const reg32 last = rc::ld32(table) - 1;
    rc::st32(F + 0x14, last);
    Float end = Float(sreg32(rc::ld32(F + 0x14)));
    const reg32 at = rc::ld32(F + 0x10);
    rc::st32(table + 0x4, 0);
    end /= ldf(F + 0x18);
    rc::st32(table + 0x8, at);
    rc::stf32a(table + 0xc, float(end));
    rc::st32(physics + 0x10, at);
    (void)ecx;
    cpu.eax = at;
    cpu.ecx = at;
    cpu.edx = last;
    cpu.ebp = ebp;
    cpu.esi = esi;
    cpu.edi = edi;
    cpu.fpu.count = depth;
    cpu.esp = entry + 4;
}

}

void sub_5b5ab0(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 scratch = physics_ahead::scratch();
    if (!NFSU_NATIVE("sub_5b5ab0_native") && !scratch)
    {
        sub_5b5ab0_guest(app, cpu);
        return;
    }
    ++physics_ahead::curves();
    body(app, cpu, scratch ? scratch : physics_ahead::Scratch);
}

}}
