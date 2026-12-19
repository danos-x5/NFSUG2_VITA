// AI opponents' parts in 0x6374B0 (issue #40): the call switches of MOD_SWITCHES skip parts the car has no model for.

#include "../aiparts.h"
#include <lib/file.h>
#include <native/common.h>
#include <platform/log.h>
#include <initializer_list>
#include <vector>

namespace ug2
{

void sub_61b980(win32::WinApplication* app, x86::CPU& cpu);
void sub_61bc80(win32::WinApplication* app, x86::CPU& cpu);
void sub_43c1c0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

typedef x86::reg32 reg32;
typedef void (*Guest)(win32::WinApplication*, x86::CPU&);

// Guest call keeping ebx, esi, edi, ebp; false on terminate.
bool call(win32::WinApplication* app, x86::CPU& cpu, Guest callee, std::initializer_list<reg32> words, reg32 self = 0)
{
    const reg32 ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp, saved = cpu.esp;
    for (const reg32* w = words.end(); w != words.begin();)
    {
        cpu.esp -= 4;
        rc::st32(cpu.esp, *--w);
    }
    cpu.ecx = self;
    cpu.esp -= 4;
    callee(app, cpu);
    cpu.esp = saved;
    cpu.ebx = ebx;
    cpu.esi = esi;
    cpu.edi = edi;
    cpu.ebp = ebp;
    return !cpu.terminate;
}

std::string hostPath(const char* guestPath)
{
    return win32::File::hostPath(guestPath, true);
}

aiparts::Car car(reg32 type)
{
    if (!aiparts::hostPath)
        aiparts::hostPath = hostPath;
    return aiparts::Car(int32_t(type));
}

#ifdef DEV_TOOLS
std::string partName(reg32 part)
{
    if (!part)
        return "none";
    std::string name;
    for (reg32 at = rc::ld32(aiparts::PartNames) + 4 * rc::ld16(part + 8); rc::ld8(at) && name.size() < 64; ++at)
        name += char(rc::ld8(at));
    return name;
}
#endif

}

// 0x631CB0 (thiscall: slot, level; ret 8), skipping unfit upgrades.
void aiPartsPick(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 ride = cpu.ecx, slot = argument(cpu, 0), level = argument(cpu, 1), type = rc::ld32(ride);
    cpu.esp += 12;
    std::vector<reg32> parts;
    for (reg32 part = 0;;)
    {
        if (!call(app, cpu, sub_61b980, { type, slot, 0, part, level }, aiparts::CarPartDatabase))
            return;
        if (!(part = cpu.eax))
            break;
        parts.push_back(part);
    }
    if (parts.empty())
    {
        cpu.eax = 0;
        return;
    }
    const aiparts::Car model = car(type);
    std::vector<reg32> fit;
    for (reg32 part : parts)
        if (model.fits(part))
            fit.push_back(part);
#ifdef DEV_TOOLS
    const reg32 unfiltered = parts[rc::ld32(aiparts::RandomSeed) % parts.size()];
#endif
    // bRandom 0x43C1C0 steps the seed once whatever the range: no fit part keeps the stock stream
    if (!call(app, cpu, sub_43c1c0, { reg32(fit.empty() ? parts.size() : fit.size()) }))
        return;
    reg32 picked = fit.empty() ? 0 : fit[cpu.eax];
    if (fit.empty())
    {
        if (!call(app, cpu, sub_61bc80, { type, slot, 0 }))
            return;
        picked = cpu.eax;
    }
    cpu.eax = picked;
#ifdef DEV_TOOLS
    if (fit.size() != parts.size())
        pf::logInfo("aiparts: %s slot %u level %u: %u of %u parts fit, picked %s (unfiltered: %s%s)",
                    model.name().c_str(), unsigned(slot), unsigned(level), unsigned(fit.size()), unsigned(parts.size()),
                    partName(picked).c_str(), partName(unfiltered).c_str(), model.fits(unfiltered) ? "" : ", no model");
#endif
}

// NewGetCarPart 0x61B980 of a kit part: none when unfit.
void aiPartsKitPart(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 type = argument(cpu, 0);
    sub_61b980(app, cpu);
    if (cpu.terminate || !cpu.eax)
        return;
    const reg32 part = cpu.eax;
    const aiparts::Car model = car(type);
    if (!model.fits(part))
    {
#ifdef DEV_TOOLS
        pf::logInfo("aiparts: %s kit part %s has no model: stock bumpers and skirt", model.name().c_str(),
                    partName(part).c_str());
#endif
        cpu.eax = 0;
    }
}

}}
