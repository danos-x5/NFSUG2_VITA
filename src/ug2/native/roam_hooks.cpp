// Free roam's hooks (src/roam/game.h): the translated original unless this trip is online; car memory hooks while
// activated. Flags stand in for th0mk's return-address checks; message handlers for his dispatch patches.

#include "../../roam/game.h"
#include <native/common.h>
#include <platform/time.h>

namespace ug2
{

#ifdef DEV_SETTINGS
void sub_5114f0_guest(win32::WinApplication* app, x86::CPU& cpu);
#endif
void sub_60aee0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4ec5a0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5f46a0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_404890_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5b2610_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_44ac10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_42cd60_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_440df0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63a6f0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_610750_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63a1b0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63a280_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63a880_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63a920_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63aa20_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63ab70_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63ace0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_63ae70_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_633c10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_611f10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_612ee0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_57ef60_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_499c00_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4c2170_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4af3a0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_558790_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

// Inside the null brain's wake-up 0x404890, whose only calls are its two SetPhysicsMode calls.
thread_local bool s_wakeUp;
// Inside a CarLoader load step whose only purge calls are its memory checks; Load 0x63AE70 clears it for its own.
thread_local bool s_loadCheck;

struct Flag
{
    bool& flag;
    bool was;
    Flag(bool& f, bool value) : flag(f), was(f) { flag = value; }
    ~Flag() { flag = was; }
};

template< void (*Guest)(win32::WinApplication*, x86::CPU&) >
void loadCheck(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!roam::game::activated())
    {
        Guest(app, cpu);
        return;
    }
    const Flag f(s_loadCheck, true);
    Guest(app, cpu);
}

}

void sub_60aee0(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::frame(app, cpu);
    sub_60aee0_guest(app, cpu);
}

#ifdef DEV_SETTINGS
void sub_5114f0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::g_packageList) [[unlikely]]
        roam::game::g_packageList(cpu.ecx);
    sub_5114f0_guest(app, cpu);
}
#endif

void sub_4ec5a0(win32::WinApplication* app, x86::CPU& cpu)
{
    sub_4ec5a0_guest(app, cpu);
    roam::game::hud(app, cpu);
}

void sub_5f46a0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::refusePhysicsMode(cpu, s_wakeUp))
    {
        cpu.esp += 8;
        return;
    }
    sub_5f46a0_guest(app, cpu);
}

void sub_404890(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!roam::game::on())
    {
        sub_404890_guest(app, cpu);
        return;
    }
    const Flag f(s_wakeUp, true);
    sub_404890_guest(app, cpu);
}

void sub_5b2610(win32::WinApplication* app, x86::CPU& cpu)
{
    switch (roam::game::contact(app, cpu, &sub_5b2610_guest))
    {
    case 0:
        sub_5b2610_guest(app, cpu);
        break;
    case 1:
        cpu.esp += 4;
        break;
    default:
        break;
    }
}

void sub_44ac10(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::cameraCars(app, cpu, &sub_44ac10_guest);
}

void sub_42cd60(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::goals(app, cpu, &sub_42cd60_guest);
}

void sub_440df0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::activated())
        rc::st32(cpu.esp + 8, roam::game::pool(rc::ld32(cpu.esp + 12), rc::ld32(cpu.esp + 8)));
    sub_440df0_guest(app, cpu);
}

void sub_63a6f0(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::loaderUse(app, cpu);
    if (roam::game::loaderRelease(app, cpu))
        sub_63a6f0_guest(app, cpu);
    else
        cpu.esp += 4;
}

void sub_610750(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::poolGrow(rc::ld32(cpu.esp + 4)))
        sub_610750_guest(app, cpu);
    else
        cpu.esp += 8;
}

void sub_63a1b0(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::loaderUse(app, cpu);
    if (roam::game::purge(app, cpu, s_loadCheck))
    {
        cpu.eax = 1;
        cpu.esp += 8;
        return;
    }
    sub_63a1b0_guest(app, cpu);
}

void sub_63a280(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63a280_guest>(app, cpu); }
void sub_63a880(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63a880_guest>(app, cpu); }
void sub_63a920(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63a920_guest>(app, cpu); }
void sub_63aa20(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63aa20_guest>(app, cpu); }
void sub_63ab70(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63ab70_guest>(app, cpu); }
void sub_63ace0(win32::WinApplication* app, x86::CPU& cpu) { loadCheck<sub_63ace0_guest>(app, cpu); }

void sub_63ae70(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::loaderUse(app, cpu);
    if (!roam::game::activated())
    {
        sub_63ae70_guest(app, cpu);
        return;
    }
    const Flag f(s_loadCheck, false);
    sub_63ae70_guest(app, cpu);
}

void sub_633c10(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::on() && roam::game::paintLater(rc::ld32(cpu.esp + 4)))
        cpu.esp += 8;
    else
        sub_633c10_guest(app, cpu);
}

static void paintLoop(win32::WinApplication* app, x86::CPU& cpu, roam::game::Guest guest)
{
    const uint64_t start = roam::game::paintTimed() ? pf::ticksUs() : 0;
    guest(app, cpu);
    if (start)
        roam::game::paintTook(uint32_t(pf::ticksUs() - start));
}

// A paint's loops (cdecl): taken over while it is handed to its thread.
void sub_611f10(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::paintSkin(rc::ld32(cpu.esp + 4)))
    {
        cpu.eax = 1;
        cpu.esp += 4;
        return;
    }
    paintLoop(app, cpu, &sub_611f10_guest);
}

void sub_612ee0(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 at = cpu.esp + 4;
    if (roam::game::paintRim(rc::ld32(at), rc::ld32(at + 4), rc::ld32(at + 8), rc::ld32(at + 12)))
    {
        cpu.eax = 1;
        cpu.esp += 4;
        return;
    }
    paintLoop(app, cpu, &sub_612ee0_guest);
}

void sub_57ef60(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::on())
        roam::game::readService(app, cpu, &sub_57ef60_guest);
    else
        sub_57ef60_guest(app, cpu);
}

// The message handlers (thiscall msg, obj, a3, a4; ret 0x10): a message taken returns without the guest.
void sub_499c00(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::card(app, cpu))
    {
        cpu.esp += 0x14;
        return;
    }
    sub_499c00_guest(app, cpu);
}

void sub_4c2170(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::pauseMessage(app, cpu);
    sub_4c2170_guest(app, cpu);
}

void sub_4af3a0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::cribMessage(app, cpu))
    {
        cpu.esp += 0x14;
        return;
    }
    sub_4af3a0_guest(app, cpu);
}

// The generic dialog with a language text (cdecl from, dialog, label1, label2, yes, no, back, first, text).
void sub_558790(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::cribDialog(app, cpu))
    {
        cpu.esp += 4;
        return;
    }
    sub_558790_guest(app, cpu);
}

}

}
