// Native sub_75ded8 (cdecl; character): the C runtime's tolower. With the thread's data made and the C locale current
// it runs here; anything else runs the translated original.

#include <lib/teb.h>
#include <native/common.h>
#include <native/probe_check.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_75ded8_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

const reg32 TlsIndex = 0x0081a314;      // the CRT's thread data slot
const reg32 GlobalLocale = 0x00819d24;  // __ptlocinfo
const reg32 DataLocale = 0x64;          // the thread data's locale
const reg32 LocaleCtype = 0x14;         // LC_CTYPE handle, 0 in the C locale

// The thread's data made and the C locale current.
bool usual(const x86::CPU& cpu)
{
    const reg32 index = rc::ld32(TlsIndex);
    const reg32 data = index < win32::teb::TlsSlotCount ? rc::ld32(cpu.efs + win32::teb::TlsSlots + 4 * index) : 0;
    const reg32 locale = data ? rc::ld32(data + DataLocale) : 0;
    return locale && locale == rc::ld32(GlobalLocale) && rc::ld32(locale + LocaleCtype) == 0;
}

// _getptd leaves the last error as it was.
void body(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!usual(cpu))
    {
        sub_75ded8_guest(app, cpu);
        return;
    }
    const x86::sreg32 c = x86::sreg32(argument(cpu, 0));
    cpu.eax = reg32(c >= 0x41 && c <= 0x5a ? c + 0x20 : c);
    cpu.ecx = reg32(c);
    cpu.esp += 4;
}

#ifdef DEV_TOOLS
probecheck::Counts s_counts;

void check(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::CPU entry = cpu;
    const reg32 lastError = cpu.efs + win32::teb::LastError, error = rc::ld32(lastError);
    sub_75ded8_guest(app, cpu);
    const x86::CPU guest = cpu;
    const reg32 guestError = rc::ld32(lastError);
    rc::st32(lastError, error);
    cpu = entry;
    body(app, cpu);
    const bool same = guest.eax == cpu.eax && guest.ecx == cpu.ecx && guest.edx == cpu.edx && guest.ebx == cpu.ebx
        && guest.esp == cpu.esp && guest.ebp == cpu.ebp && guest.esi == cpu.esi && guest.edi == cpu.edi
        && guestError == rc::ld32(lastError);
    probecheck::note(s_counts, "sub_75ded8", same, rc::ld32(entry.esp + 4), guest, cpu);
}
#endif

void declare(x86::CPU&, shadow::Spans&) {}

const shadow::Spec spec = {"sub_75ded8", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Esp | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

void sub_75ded8(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("sub_75ded8_native"))
    {
        sub_75ded8_guest(app, cpu);
        return;
    }
#ifdef DEV_TOOLS
    if (probecheck::on() && usual(cpu)) [[unlikely]]
    {
        check(app, cpu);
        return;
    }
#endif
    shadow::call(spec, app, cpu, body, sub_75ded8_guest, declare);
}

}}
