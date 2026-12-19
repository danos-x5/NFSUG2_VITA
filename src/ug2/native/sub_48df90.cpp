// Native sub_48df90 (cdecl; name hash, pack): a solid by hash from the first solid pack at 0x830D1C holding it
// (moved to the front), past the filter 0x830DA4; timed into 0x82DAC0.

#include <native/pack_index.h>

namespace ug2
{

void sub_48df90_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_43bdf0(win32::WinApplication* app, x86::CPU& cpu);
void sub_43be20(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void sub_48df90(win32::WinApplication* app, x86::CPU& cpu)
{
    using x86::reg32;
    const reg32 at = cpu.esp, hash = argument(cpu, 0);
    if (!packs::enabled() || argument(cpu, 1) != 0 || !packs::owner())
    {
        sub_48df90_guest(app, cpu);
        return;
    }
    const reg32 filter = rc::ld8(packs::SolidFilter + (hash & 0x1fff));
    if (!filter)
    {
        rc::st32(at - 4, cpu.edi);
        cpu.eax = 0;
        cpu.ecx &= 0xffffff00u;
        cpu.esp = at + 4;
        return;
    }
    packs::Plan p;
    if (!packs::plan(packs::index(packs::SolidList, packs::Solid), hash, packs::Solid, p))
    {
        sub_48df90_guest(app, cpu);
        return;
    }
    if (packs::checking())
        packs::check(packs::SolidList, hash, packs::Solid, p);
    const reg32 ebx = cpu.ebx, ebp = cpu.ebp, esi = cpu.esi, edi = cpu.edi, depth = cpu.fpu.count;
    rc::st32(at - 4, edi);
    rc::st32(at - 8, ebp);
    cpu.eax = hash & 0x1fff;
    cpu.ecx = (cpu.ecx & 0xffffff00u) | filter;
    cpu.edi = hash;
    cpu.esp = at - 12;
    sub_43bdf0(app, cpu);
    if (cpu.terminate)
        return;
    rc::st32(at + 4, cpu.eax);
    rc::st32(at - 12, ebx);
    rc::st32(at - 16, esi);
    reg32 solid = 0;
    if (p.hit)
    {
        const reg32 node = p.hit, table = rc::ld32(node + 0x74), count = rc::ld32(node + 0xc);
        rc::st32(at - 20, 8);
        rc::st32(at - 24, 0);
        rc::st32(at - 28, count);
        rc::st32(at - 32, table);
        rc::st32(at - 36, hash);
        cpu.eax = count;
        cpu.ecx = table;
        cpu.ebx = packs::SolidList;
        cpu.ebp = 0;
        cpu.esi = node;
        lookup::search(cpu, at - 40);
        solid = rc::ld32(cpu.eax + 4);
        const reg32 next = rc::ld32(node), previous = rc::ld32(node + 4);
        rc::st32(previous, next);
        rc::st32(next + 4, previous);
        const reg32 first = rc::ld32(packs::SolidList);
        rc::st32(packs::SolidList, node);
        rc::st32(first + 4, node);
        rc::st32(node + 4, packs::SolidList);
        rc::st32(node, first);
        cpu.eax = first;
        cpu.ecx = previous;
    }
    cpu.ebx = ebx;
    cpu.esi = esi;
    cpu.ebp = solid;
    cpu.esp = at - 12;
    cpu.fpu.count = depth;
    sub_43bdf0(app, cpu);
    if (cpu.terminate)
        return;
    rc::st32(at - 12, cpu.eax);
    rc::st32(at - 16, rc::ld32(at + 4));
    cpu.esp = at - 20;
    cpu.fpu.count = depth;
    sub_43be20(app, cpu);
    x86::Float time = cpu.fpu.regs[(depth + 1) & 7];
    time += x86::Float(x86::Float(rc::ldf32(packs::SolidTime)));
    rc::stf32(packs::SolidTime, float(time));
    cpu.eax = solid;
    cpu.ebp = ebp;
    cpu.edi = edi;
    cpu.esp = at + 4;
    cpu.fpu.count = depth;
}

}}
