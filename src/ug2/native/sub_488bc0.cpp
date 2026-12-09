// Native sub_488bc0 (cdecl; key, table, count, offset, stride): binary search of a sorted table, the first entry with
// that key, or 0.

#include <native/common.h>
#include <native/lookup.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_488bc0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace lookup
{

void search(x86::CPU& cpu, x86::reg32 at)
{
    using x86::reg32;
    using x86::sreg32;
    const reg32 key = rc::ld32(at + 4), table = rc::ld32(at + 8), count = rc::ld32(at + 12);
    const reg32 offset = rc::ld32(at + 16), stride = rc::ld32(at + 20);
    rc::st32(at - 4, cpu.ebx);
    rc::st32(at - 8, cpu.ebp);
    rc::st32(at - 12, cpu.esi);
    rc::st32(at - 16, cpu.edi);
    cpu.eax = 0;
    if (!table || sreg32(count) <= 0 || offset + 4 > stride)
        return;
    reg32 low = 0, high = count - 1, eax = 0, ecx = cpu.ecx, edx = cpu.edx;
    while (sreg32(low) <= sreg32(high))
    {
        const sreg32 sum = sreg32(high + low);
        ecx = reg32((sum - (sum >> 31)) >> 1);
        eax = ecx * stride + table;
        edx = rc::ld32(eax + offset);
        if (key < edx)
            high = ecx - 1;
        else if (key == edx)
        {
            cpu.ecx = ecx;
            cpu.edx = edx;
            cpu.eax = eax;
            if (sreg32(ecx) <= 0)
                return;
            edx = eax - stride + offset;
            do
            {
                if (rc::ld32(edx) != key)
                    break;
                eax -= stride;
                edx -= stride;
                --ecx;
            }
            while (sreg32(ecx) > 0);
            cpu.eax = eax;
            cpu.ecx = ecx;
            cpu.edx = edx;
            return;
        }
        else
            low = ecx + 1;
    }
    cpu.ecx = ecx;
    cpu.edx = edx;
}

}

namespace
{

void body(win32::WinApplication*, x86::CPU& cpu)
{
    lookup::search(cpu, cpu.esp);
}

void declare(x86::CPU&, shadow::Spans&) {}

const shadow::Spec spec = {"sub_488bc0", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_488bc0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_488bc0_native"))
    {
        sub_488bc0_guest(app, cpu);
        return;
    }
    shadow::call(spec, app, cpu, body, sub_488bc0_guest, declare);
}

}}
