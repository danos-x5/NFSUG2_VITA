// Native sub_6101e0 (cdecl; slot, car type): the slot's two part names, from the type's override or the default pair.

#include <native/carparts.h>
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_6101e0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

void body(win32::WinApplication*, x86::CPU& cpu)
{
    const carparts::Regs r = carparts::names(argument(cpu, 1), argument(cpu, 0));
    cpu.eax = r.eax;
    cpu.ecx = r.ecx;
    cpu.edx = r.edx;
    cpu.esp += 4;
}

void declare(x86::CPU&, shadow::Spans& spans)
{
    spans.push_back({carparts::Pair, 8, false});
}

const shadow::Spec spec = {"sub_6101e0", shadow::Eax | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_6101e0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_6101e0_native"))
    {
        sub_6101e0_guest(app, cpu);
        return;
    }
    shadow::call(spec, app, cpu, body, sub_6101e0_guest, declare);
}

}}
