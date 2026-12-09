// A merged read's end 0x57C3F0 (thiscall, ret 4): each read's copy, callback and record freed; copies made ahead
// skipped (merged_read.h).

#include "merged_read.h"
#include "../../dev/cartime.h"
#include <native/common.h>
#include <lib/guest.h>
#include <platform/switches.h>

#include <cstdio>

namespace ug2
{

void sub_43f920(win32::WinApplication* app, x86::CPU& cpu);
void sub_57c3f0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace merged
{
Hooks g_hooks;
}

namespace
{

using x86::reg32;

void move(x86::CPU& cpu, reg32& esi, reg32& edi, reg32 count, reg32 size)
{
    const reg32 step = cpu.flags.df ? 0u - size : size;
    if (rc::repMove(cpu.flags.df, cpu.ees + edi, esi, count, size))
    {
        esi += count * size;
        edi += count * size;
        return;
    }
    for (reg32 n = count; n != 0; --n)
    {
        if (size == 4)
            rc::st32(cpu.ees + edi, rc::ld32(esi));
        else
            rc::st8(cpu.ees + edi, rc::ld8(esi));
        esi += step;
        edi += step;
    }
}

#ifdef DEV_TOOLS
// A stale or overwritten read record traps here.
void checkRecords(win32::WinApplication* app, const x86::CPU& cpu, reg32 merged)
{
    if (!win32::MemMap::isGuestRange(merged, 0x14))
        app->badCall(&cpu, 0, "a merged read outside guest memory (0x57C3F0's ecx)", __builtin_return_address(0));
    const reg32 count = rc::ld32(merged + 0x10);
    for (reg32 i = 0; i < count && i < 4096; ++i)
    {
        const reg32 one = rc::ld32(merged + 0x14 + 4 * i);
        const bool inside = win32::MemMap::isGuestRange(one, 0x70) && one >= 0x10000;
        const reg32 callback = inside ? rc::ld32(one + 0x5c) : 0;
        if (inside && (!callback || app->hasMethod(callback)))
            continue;
        char what[200];
        snprintf(what, sizeof(what), "a merged read's record (0x57C3F0: merged %08x, read %u of %u at %08x%s: to %08x, "
                 "from %08x, %u bytes, param %08x)", unsigned(merged), unsigned(i), unsigned(count), unsigned(one),
                 inside ? "" : ", outside guest memory", inside ? unsigned(rc::ld32(one + 8)) : 0u,
                 inside ? unsigned(rc::ld32(one + 0x48)) : 0u, inside ? unsigned(rc::ld32(one + 0x4c)) : 0u,
                 inside ? unsigned(rc::ld32(one + 0x60)) : 0u);
        app->badCall(&cpu, callback, what, __builtin_return_address(0));
    }
}
#endif

// One read's copy, callback (second argument 0) and record freed.
bool one(win32::WinApplication* app, x86::CPU& cpu, reg32 merged, reg32 index)
{
    const reg32 fpuCount = cpu.fpu.count;
    reg32 esp = (cpu.esp - 1024u) & ~15u;
    const reg32 ebx = rc::ld32(merged + 0x14 + 4 * index);
    reg32 esi = rc::ld32(ebx + 0x48) - rc::ld32(merged + 4) + rc::ld32(merged);
    reg32 ecx = rc::ld32(ebx + 0x4c);
    reg32 edi = rc::ld32(ebx + 8);
    const reg32 edx = ecx;
    if (!cpu.flags.df && merged::g_hooks.copied && merged::g_hooks.copied(merged, index, edi, esi, ecx))
    {
        esi += ecx;
        edi += ecx;
    }
    else
    {
        const uint64_t token = merged::g_hooks.begin ? merged::g_hooks.begin() : 0;
        move(cpu, esi, edi, ecx >> 2, 4);
        move(cpu, esi, edi, ecx & 3, 1);
        if (merged::g_hooks.end)
            merged::g_hooks.end(token, edx);
    }
    const reg32 eax = rc::ld32(ebx + 0x5c);
    if (eax)
    {
        reg32 pushed;
        if (rc::ld32(ebx + 0x68))
        {
            rc::st32(esp - 4, rc::ld32(ebx + 0x64));
            rc::st32(esp - 8, 0);
            rc::st32(esp - 12, rc::ld32(ebx + 0x60));
            pushed = 12;
        }
        else
        {
            rc::st32(esp - 4, 0);
            rc::st32(esp - 8, rc::ld32(ebx + 0x60));
            pushed = 8;
        }
        cpu.eax = eax;
        cpu.ecx = rc::ld32(ebx + 0x60);
        cpu.edx = 0;
        cpu.ebx = ebx;
        cpu.esp = esp - pushed;
        cpu.ebp = merged;
        cpu.esi = esi;
        cpu.edi = edi;
        ::native::callGuest(app, cpu, eax);
        if (cpu.terminate)
            return false;
        RC_FPU_CALL(cpu, fpuCount, pushed == 12 ? 0x57c455u : 0x57c461u);
    }
    rc::st32(esp - 4, ebx);
    rc::st32(esp - 8, rc::ld32(0x8650f0u));
    cpu.esp = esp - 12;
    cpu.esi = esi;
    sub_43f920(app, cpu);
    return !cpu.terminate;
}

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 fpuCount = cpu.fpu.count;
    const reg32 merged = cpu.ecx, savedEbp = cpu.ebp;
    reg32 esp = cpu.esp - 12;
    reg32 eax = rc::ld32(merged + 0x10), ecx = cpu.ecx, edx = cpu.edx, ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi;
    reg32 ebp = merged;
    if (x86::sreg32(eax) > 0)
    {
        rc::st32(esp - 4, ebx);
        rc::st32(esp - 8, esi);
        rc::st32(esp - 12, edi);
        esp -= 12;
        if (merged::g_hooks.enter)
            merged::g_hooks.enter(merged);
        reg32 index = 0, list = ebp + 0x14;
        do
        {
            if (merged::g_hooks.early && merged::g_hooks.early(ebp, index))
            {
                eax = index + 1;
                edx = list + 4;
                ecx = rc::ld32(ebp + 0x10);
                index = eax;
                list = edx;
                continue;
            }
            ebx = rc::ld32(list);
            esi = rc::ld32(ebx + 0x48) - rc::ld32(ebp + 4) + rc::ld32(ebp);
            ecx = rc::ld32(ebx + 0x4c);
            edi = rc::ld32(ebx + 8);
            edx = ecx;
            if (!cpu.flags.df && merged::g_hooks.copied && merged::g_hooks.copied(ebp, index, edi, esi, ecx))
            {
                esi += ecx;
                edi += ecx;
            }
            else
            {
                const uint64_t token = merged::g_hooks.begin ? merged::g_hooks.begin() : 0;
                move(cpu, esi, edi, ecx >> 2, 4);
                move(cpu, esi, edi, ecx & 3, 1);
                if (merged::g_hooks.end)
                    merged::g_hooks.end(token, edx);
            }
            ecx = 0;
            eax = rc::ld32(ebx + 0x5c);
            if (eax)
            {
                reg32 pushed;
                ecx = rc::ld32(ebx + 0x68);
                edx = rc::ld32(esp + 0x1c);
                if (ecx)
                {
                    ecx = rc::ld32(ebx + 0x64);
                    rc::st32(esp - 4, ecx);
                    ecx = rc::ld32(ebx + 0x60);
                    rc::st32(esp - 8, edx);
                    rc::st32(esp - 12, ecx);
                    pushed = 12;
                }
                else
                {
                    ecx = rc::ld32(ebx + 0x60);
                    rc::st32(esp - 4, edx);
                    rc::st32(esp - 8, ecx);
                    pushed = 8;
                }
                cpu.eax = eax;
                cpu.ecx = ecx;
                cpu.edx = edx;
                cpu.ebx = ebx;
                cpu.esp = esp - pushed;
                cpu.ebp = ebp;
                cpu.esi = esi;
                cpu.edi = edi;
                ::native::callGuest(app, cpu, eax);
                if (cpu.terminate)
                    return;
                ebx = cpu.ebx;
                esp = cpu.esp + pushed;
                ebp = cpu.ebp;
                esi = cpu.esi;
                RC_FPU_CALL(cpu, fpuCount, pushed == 12 ? 0x57c455u : 0x57c461u);
            }
            edx = rc::ld32(0x8650f0u);
            rc::st32(esp - 4, ebx);
            rc::st32(esp - 8, edx);
            cpu.esp = esp - 12;
            cpu.esi = esi;
            sub_43f920(app, cpu);
            eax = index + 1;
            edx = list + 4;
            ecx = rc::ld32(ebp + 0x10);
            index = eax;
            list = edx;
            if (x86::sreg32(eax) < x86::sreg32(ecx))
                app->allowPreemption(cpu);
        }
        while (x86::sreg32(eax) < x86::sreg32(ecx));
        if (merged::g_hooks.over)
            merged::g_hooks.over(ebp);
        edi = rc::ld32(esp);
        esi = rc::ld32(esp + 4);
        ebx = rc::ld32(esp + 8);
        esp += 12;
    }
    cpu.eax = eax;
    cpu.ecx = ecx;
    cpu.edx = edx;
    cpu.ebx = ebx;
    cpu.esp = esp + 20;
    cpu.ebp = savedEbp;
    cpu.esi = esi;
    cpu.edi = edi;
}

}

namespace merged
{

bool native()
{
    return NFSU_NATIVE("sub_57c3f0_native");
}

bool endOne(win32::WinApplication* app, x86::CPU& cpu, uint32_t merged, uint32_t index)
{
    const x86::CPU save = cpu;
    const bool ok = one(app, cpu, merged, index);
    if (!ok)
        return false;
    cpu = save;
    return true;
}

}

void sub_57c3f0(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x57c3f0);
#ifdef DEV_TOOLS
    checkRecords(app, cpu, cpu.ecx);
#endif
    if (NFSU_NATIVE("sub_57c3f0_native"))
    {
        body(app, cpu);
        return;
    }
    if (merged::g_hooks.enter && x86::sreg32(rc::ld32(cpu.ecx + 0x10)) > 0)
        merged::g_hooks.enter(cpu.ecx);
    sub_57c3f0_guest(app, cpu);
}

}

}
