// Native sub_637040 (thiscall RideInfo; flag; ret 4): the stock part of every slot and one RideInfo::UpdatePartsEnabled,
// its result kept (ridebuild.h); with Unlimiter's Extra Customization, UpdatePartsEnabled after each part as the game.

#include "../mods_runtime.h"
#include "../../dev/cartime.h"
#include <native/carparts.h>
#include <native/common.h>
#include <native/ridebuild.h>
#include <native/shadow.h>
#include <platform/switches.h>

namespace ug2
{

void sub_637040_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_61bcd0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

const reg32 Parts = 0x590, Spoiler = 0x68c, Kits = 0x7a8cd4;

bool kept(reg32 slot)
{
    return !(slot >= 0x61 && slot <= 0x68) && slot != 0x19;
}

// RideInfo::UpdatePartsEnabled with the registers the guest call has.
void update(win32::WinApplication* app, x86::CPU& cpu, reg32 frame, const carparts::Regs& r, reg32 ride)
{
    cpu.eax = r.eax;
    cpu.ecx = ride;
    cpu.edx = r.edx;
    cpu.esp = frame - 4;
    sub_61bcd0(app, cpu);
}

void kitNames(reg32 frame, reg32* kit)
{
    for (int i = 0; i < 4; ++i)
    {
        kit[i] = carparts::hashString(Kits - 0x14 * reg32(i));
        rc::st32(frame + 0x10 + 4 * i, kit[i]);
    }
}

void run(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 E = cpu.esp, ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp;
    const reg32 ride = cpu.ecx, flag = argument(cpu, 0), frame = E - 0x20;
    cpu.ebp = ride;
    cpu.edi = flag;
    for (reg32 slot = 0; slot < 0xaa && !cpu.terminate; ++slot)
    {
        if ((slot >= 0x40 && slot <= 0x43) || (slot >= 0x61 && slot <= 0x98))
            continue;
        cpu.esi = slot;
        const reg32 type = rc::ld32(ride);
        if (slot == 0x3f)
        {
            cpu.ebx = rc::ld32(carparts::CarTypes);
            const reg32 key = rc::ld32(type * 0x890 + cpu.ebx + (flag ? 0x850 : 0x84c));
            const carparts::Regs r = carparts::getCarPart(carparts::Database, type, 0x3f, key, 0, 0xffffffffu);
            cpu.eax = r.eax;
            cpu.ecx = r.ecx;
            cpu.edx = r.edx;
            if (!r.eax)
                continue;
            rc::st32(ride + Spoiler, r.eax);
            update(app, cpu, frame, r, ride);
            continue;
        }
        const carparts::Regs r = carparts::stockPart(type, slot, 0);
        cpu.eax = r.eax;
        cpu.ecx = r.ecx;
        cpu.edx = r.edx;
        if (!r.eax || !kept(slot))
            continue;
        rc::st32(ride + Parts + 4 * slot, r.eax);
        update(app, cpu, frame, r, ride);
    }
    reg32 kit[4];
    kitNames(frame, kit);
    for (reg32 slot = 0x4d; slot < 0x5d && !cpu.terminate;)
        for (int i = 0; i < 4 && !cpu.terminate; ++i, ++slot)
        {
            cpu.esi = slot;
            cpu.edi = reg32(i);
            cpu.ebx = ride + Parts + 4 * slot;
            const carparts::Regs r = carparts::getCarPart(carparts::Database, rc::ld32(ride), slot, kit[i], 0, 0xffffffffu);
            cpu.eax = r.eax;
            cpu.ecx = r.ecx;
            cpu.edx = r.edx;
            if (!kept(slot))
                continue;
            rc::st32(cpu.ebx, r.eax);
            update(app, cpu, frame, r, ride);
        }
    cpu.ebx = ebx;
    cpu.esi = esi;
    cpu.edi = edi;
    cpu.ebp = ebp;
    cpu.esp = E + 8;
}

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    carparts::begin();
    const bool once = !modrt::unlExtraCustomization && NFSU_NATIVE("sub_61bcd0_native") &&
                      NFSU_DEV_BOOL_CACHED("stock_parts_update_once", true);
    const carparts::Ride ride = carparts::guestRide(cpu.ecx);
    if (!once || !carparts::onceExact(ride))
    {
        run(app, cpu);
        return;
    }
    const carparts::StockKey key = carparts::stockKey(ride, argument(cpu, 0), carparts::flowNow());
    carparts::StockResult kept;
    const bool hit = carparts::findStock(key, kept);
    carparts::logStock();
    reg32 kit[4];
    kitNames(cpu.esp - 0x20, kit);
    if (hit)
    {
        carparts::putResult(ride, nullptr, kept);
        cpu.eax = kept.regs.eax;
        cpu.ecx = kept.regs.ecx;
        cpu.edx = kept.regs.edx;
        cpu.esp += 8;
        return;
    }
    carparts::Ride at = ride;
    const carparts::Regs r = carparts::stockParts(at, argument(cpu, 0), carparts::gameCtx(), carparts::flowNow(), cpu.esp - 0x20);
    cpu.eax = r.eax;
    cpu.ecx = r.ecx;
    cpu.edx = r.edx;
    cpu.esp += 8;
    carparts::takeResult(ride, nullptr, r, kept);
    carparts::keepStock(key, kept);
}

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    spans.push_back({cpu.ecx, 0x8f0, false});
    spans.push_back({carparts::Pair, 8, false});
}

const shadow::Spec spec = {"sub_637040", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Esp | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false, true};

}

void sub_637040(win32::WinApplication* app, x86::CPU& cpu)
{
    dev::CarTime t(0x637040);
    if (!NFSU_NATIVE("sub_637040_native"))
    {
        sub_637040_guest(app, cpu);
        return;
    }
    carparts::watch(app);
    shadow::call(spec, app, cpu, body, sub_637040_guest, declare);
}

}}
