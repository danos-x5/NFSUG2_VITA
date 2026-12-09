// Native sub_575330 (cdecl; name): hash 0x43DB50 of the name upper-cased (a-z only), '/' as '\', in a 160-byte stack
// buffer; the original measures the name at every character.

#include <native/common.h>
#include <native/probe_check.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_575330_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

const reg32 BufferSize = 0xa0;

reg32 lengthOf(reg32 name)
{
    reg32 length = 0;
    while (name && rc::ld8(name + length))
        ++length;
    return length;
}

// Registers as the original leaves them.
void body(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 name = argument(cpu, 0), length = lengthOf(name);
    if (length >= BufferSize)
    {
        sub_575330_guest(app, cpu);
        return;
    }
    const reg32 buffer = cpu.esp - BufferSize;
    reg32 hash = 0xffffffffu;
    for (reg32 i = 0; i < length; ++i)
    {
        x86::reg8 c = rc::ld8(name + i);
        if (c >= 'a' && c <= 'z')
            c &= 0x5f;
        if (c == '/')
            c = '\\';
        rc::st8(buffer + i, c);
        hash = hash * 33 + c;
    }
    rc::st8(buffer + length, 0);
    cpu.eax = hash;
    cpu.ecx = length ? 0 : name & 0xffffff00u;
    cpu.edx = buffer + length;
    cpu.esp += 4;
}

#ifdef DEV_TOOLS
probecheck::Counts s_counts;

void check(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::CPU entry = cpu;
    const reg32 buffer = cpu.esp - BufferSize;
    uint8_t before[BufferSize], written[BufferSize];
    for (reg32 i = 0; i < BufferSize; ++i)
        before[i] = rc::ld8(buffer + i);
    sub_575330_guest(app, cpu);
    const x86::CPU guest = cpu;
    for (reg32 i = 0; i < BufferSize; ++i)
    {
        written[i] = rc::ld8(buffer + i);
        rc::st8(buffer + i, before[i]);
    }
    cpu = entry;
    body(app, cpu);
    bool same = guest.eax == cpu.eax && guest.edx == cpu.edx && guest.ebx == cpu.ebx && guest.esi == cpu.esi;
    for (reg32 i = 0; i < BufferSize && same; ++i)
        same = written[i] == rc::ld8(buffer + i);
    probecheck::note(s_counts, "sub_575330", same, rc::ld32(entry.esp + 4), guest, cpu);
}
#endif

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    spans.push_back({cpu.esp - BufferSize, BufferSize, false});
}

const shadow::Spec spec = {"sub_575330", shadow::Eax | shadow::Edx | shadow::Ebx | shadow::Esi, 0, false, false};

}

void sub_575330(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_575330_native"))
    {
        sub_575330_guest(app, cpu);
        return;
    }
#ifdef DEV_TOOLS
    if (probecheck::on() && lengthOf(argument(cpu, 0)) < BufferSize) [[unlikely]]
    {
        check(app, cpu);
        return;
    }
#endif
    shadow::call(spec, app, cpu, body, sub_575330_guest, declare);
}

}}
