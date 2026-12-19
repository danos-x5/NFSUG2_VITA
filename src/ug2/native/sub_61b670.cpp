// Native sub_61b670: walks entry tables for a hash, kind, id and class; returns the matching entry or 0.

#include <native/carparts.h>
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>
#include <platform/cached.h>
#include <platform/config.h>

namespace ug2
{

void sub_61b670_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{
namespace
{

void body(win32::WinApplication*, x86::CPU& cpu)
{
    const carparts::Regs r = carparts::search(cpu.ecx, argument(cpu, 0), argument(cpu, 1), argument(cpu, 2),
                                              argument(cpu, 3), argument(cpu, 4), cpu.edx, &carparts::begin());
    cpu.eax = r.eax;
    cpu.ecx = r.ecx;
    cpu.edx = r.edx;
    cpu.esp += 24;
}

void declare(x86::CPU&, shadow::Spans&) {}

const shadow::Spec spec = {"sub_61b670", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_61b670(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_61b670_native"))
    {
        sub_61b670_guest(app, cpu);
        return;
    }
    carparts::watch(app);
    shadow::call(spec, app, cpu, body, sub_61b670_guest, declare);
}

}}
