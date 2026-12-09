// Native CarPartDatabase::NewGetCarPart 0x61B980 (thiscall; type, slot, key, previous part, class; ret 20).

#include <native/carparts.h>
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_61b980_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

void body(win32::WinApplication*, x86::CPU& cpu)
{
    reg32 args[2];
    carparts::begin();
    const carparts::Regs r = carparts::getCarPart(cpu.ecx, argument(cpu, 0), argument(cpu, 1), argument(cpu, 2),
                                                  argument(cpu, 3), argument(cpu, 4), args);
    // The guest keeps two locals in its first two argument slots.
    rc::st32(cpu.esp + 4, args[0]);
    rc::st32(cpu.esp + 8, args[1]);
    cpu.eax = r.eax;
    cpu.ecx = r.ecx;
    cpu.edx = r.edx;
    cpu.esp += 24;
}

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    spans.push_back({carparts::Pair, 8, false});
    spans.push_back({cpu.esp + 4, 8, false});
}

const shadow::Spec spec = {"sub_61b980", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false, true};

}

void sub_61b980(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_61b980_native"))
    {
        sub_61b980_guest(app, cpu);
        return;
    }
    carparts::watch(app);
    shadow::call(spec, app, cpu, body, sub_61b980_guest, declare);
}

}}
