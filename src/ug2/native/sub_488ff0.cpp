// Native sub_488ff0 (thiscall; list, count; ret 8): each vertex's summed normal goes to the empty 0x50D290, so only
// the registers remain.

#include "../../dev/cartime.h"
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_488ff0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

#ifdef DEV_TOOLS
namespace normals
{
void (*tap)(x86::CPU& cpu) = nullptr;   // sees each call first (sub_488f10_check)
}
#endif

namespace
{

using x86::reg32;

// Early exits pop unsaved slots: those run the guest.
bool plain(x86::CPU& cpu, reg32& count)
{
    const reg32 model = rc::ld32(cpu.ecx + 0x84);
    if (model == 0 || argument(cpu, 0) == 0 || int32_t(argument(cpu, 1)) <= 0)
        return false;
    count = reg32(int32_t(int16_t(rc::ld16(model + 0xa))));
    return int32_t(count) > 0;
}

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    reg32 count;
    if (!plain(cpu, count))
    {
        sub_488ff0_guest(app, cpu);
        return;
    }
    cpu.eax = 0;
    cpu.ecx = count * 0xc;
    cpu.esp += 12;
}

void declare(x86::CPU&, shadow::Spans&) {}

const shadow::Spec spec = {"sub_488ff0", shadow::Ebx | shadow::Esp | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_488ff0(win32::WinApplication* app, x86::CPU& cpu)
{
    dev::CarTime t(0x488ff0);
#ifdef DEV_TOOLS
    if (normals::tap)
        normals::tap(cpu);
#endif
    if (!NFSU_NATIVE("sub_488ff0_native"))
    {
        sub_488ff0_guest(app, cpu);
        return;
    }
    shadow::call(spec, app, cpu, body, sub_488ff0_guest, declare);
}

}}
