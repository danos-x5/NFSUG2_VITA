// Native sub_48fe00 (thiscall; name hash; ret 4): a texture pack's texture by hash, past the 8 KB filter 0x833784,
// through its table (0x488BC0); 0 when missing or without its image.

#include <native/common.h>
#include <native/lookup.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_48fe00_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

void body(win32::WinApplication*, x86::CPU& cpu)
{
    const reg32 at = cpu.esp, hash = rc::ld32(at + 4), pack = cpu.ecx;
    rc::st32(at - 4, cpu.ebx);
    cpu.edx = hash;
    cpu.eax = 0;
    if (!rc::ld8(0x833784u + (hash & 0x1fffu)))
        return;
    const reg32 owner = rc::ld32(pack + 0x70);
    if (!owner)
        return;
    const reg32 table = rc::ld32(owner + 0x74);
    if (!table)
        return;
    const reg32 count = rc::ld32(pack + 0x74);
    rc::st32(at - 4, 8);
    rc::st32(at - 8, 0);
    rc::st32(at - 12, count);
    rc::st32(at - 16, table);
    rc::st32(at - 20, hash);
    cpu.ecx = count;
    cpu.esp = at - 24;
    lookup::search(cpu, at - 24);
    reg32 entry = cpu.eax;
    if (!entry)
        return;
    entry = rc::ld32(entry + 4);
    cpu.eax = entry;
    if (!entry)
        return;
    cpu.ecx = rc::ld32(entry + 0x70);
    if (!cpu.ecx)
    {
        cpu.eax = 0;
        return;
    }
    cpu.ecx = rc::ld32(entry + 0x3c);
    if (!cpu.ecx)
        return;
    cpu.ecx = rc::ld32(entry + 0x74);
    if (!cpu.ecx)
        cpu.eax = 0;
}

void declare(x86::CPU&, shadow::Spans&) {}

const shadow::Spec spec = {"sub_48fe00", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_48fe00(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_48fe00_native"))
    {
        sub_48fe00_guest(app, cpu);
        return;
    }
    shadow::call(spec, app, cpu, body, sub_48fe00_guest, declare);
}

}}
