// Native sub_5d64d0: pixel size of a sphere (cull info, position, radius; cdecl) as k * r / distance, 0 when behind the view.

#include <native/common.h>
#include <native/shadow.h>
#include <native/sphere_pixels.h>

namespace ug2
{

void sub_5d64d0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

void body(win32::WinApplication*, x86::CPU& cpu)
{
    const x86::reg32 info = argument(cpu, 0);
    const x86::reg32 pos = argument(cpu, 1);
    const float radius = rc::ldf32(cpu.esp + 12);
    cpu.esp += 4;
    x86::reg64 wide;
    if (!spherePixels(info, pos, radius, wide))
    {
        cpu.eax = 0;
        return;
    }
    cpu.ecx = info;
    cpu.eax = x86::reg32(wide);
    cpu.edx = x86::reg32(wide >> 32);
}

void declare(x86::CPU&, shadow::Spans&)
{
}

const shadow::Spec spec = {"sub_5d64d0", shadow::Eax, 0, false, false};

}

void sub_5d64d0(win32::WinApplication* app, x86::CPU& cpu)
{
    shadow::call(spec, app, cpu, body, sub_5d64d0_guest, declare);
}

}}
