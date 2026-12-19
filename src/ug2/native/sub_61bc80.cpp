// Native sub_61bc80 (cdecl; car type, slot, class): the slot's first part of that class, or 0.

#include "../../dev/cartime.h"
#include <native/carparts.h>
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_61bc80_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

void body(win32::WinApplication*, x86::CPU& cpu)
{
    carparts::begin();
    const carparts::Regs r = carparts::stockPart(argument(cpu, 0), argument(cpu, 1), argument(cpu, 2));
    cpu.eax = r.eax;
    cpu.ecx = r.ecx;
    cpu.edx = r.edx;
    cpu.esp += 4;
}

void declare(x86::CPU&, shadow::Spans& spans)
{
    spans.push_back({carparts::Pair, 8, false});
}

const shadow::Spec spec = {"sub_61bc80", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false, true};

}

void sub_61bc80(win32::WinApplication* app, x86::CPU& cpu)
{
    dev::CarTime t(0x61bc80);
    if (!NFSU_NATIVE("sub_61bc80_native"))
    {
        sub_61bc80_guest(app, cpu);
        return;
    }
    carparts::watch(app);
    shadow::call(spec, app, cpu, body, sub_61bc80_guest, declare);
}

}}
