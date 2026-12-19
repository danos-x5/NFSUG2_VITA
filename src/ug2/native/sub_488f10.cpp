// Native sub_488f10 (cdecl; solids, count): a car model's vertex normals, with 0x489200 inlined. Its merge of the
// solids' sorted entries takes a tournament tree instead of a scan of every solid per entry.

#include "../../dev/cartime.h"
#include <native/common.h>
#include <native/normal_merge.h>
#include <platform/switches.h>

#include <cstring>
#include <vector>

#ifdef DEV_TOOLS
#include <platform/log.h>
#endif

namespace ug2
{

void sub_488f10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_43bdf0(win32::WinApplication* app, x86::CPU& cpu);
void sub_488ff0(win32::WinApplication* app, x86::CPU& cpu);
void sub_575620(win32::WinApplication* app, x86::CPU& cpu);
void sub_575630(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

#ifdef DEV_TOOLS
namespace normals
{
extern void (*tap)(x86::CPU& cpu);
}
#endif

namespace
{

using x86::reg32;
using x86::sreg32;
using normals::Merge;
using normals::MaxSolids;

Merge s_merge;

#ifdef DEV_TOOLS
// free_roam_merge_check: compares a taken merge with the live one.
void compare(const normals::Ahead& a, Merge& g)
{
    static uint32_t s_compared, s_mismatches;
    select(g, normals::Live{});
    const bool ok = g.merged == a.merged && !memcmp(g.picks, a.picks, sizeof(reg32) * g.count);
    ++s_compared;
    if (!ok)
        ++s_mismatches;
    if (!ok || s_compared % 50 == 0)
        pf::logInfo("check merge ahead: %u compared, %u mismatches", unsigned(s_compared), unsigned(s_mismatches));
}
#endif

// The ahead merge for this call, if its inputs match.
const normals::Ahead* taken(Merge& g)
{
    normals::Plan* plan = normals::plan();
    if (!plan)
        return nullptr;
    for (int k = 0; k < plan->n; ++k)
        if (!plan->used[k] && normals::same(plan->calls[k], g))
        {
            plan->used[k] = true;
            ++normals::counts().taken;
#ifdef DEV_TOOLS
            if (NFSU_DEV_BOOL_CACHED("free_roam_merge_check", false))
                compare(plan->calls[k], g);
#endif
            return &plan->calls[k];
        }
    ++normals::counts().missed;
    return nullptr;
}

void call(win32::WinApplication* app, x86::CPU& cpu, void (*callee)(win32::WinApplication*, x86::CPU&), reg32 esp)
{
    cpu.esp = esp - 4;
    callee(app, cpu);
}

// Callees see the guest's esp: entry esp less 0x438.
void body(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 entry = cpu.esp, ebx = cpu.ebx, ebp = cpu.ebp, esi = cpu.esi;
    const reg32 list = argument(cpu, 0), n = argument(cpu, 1);
    cpu.esp = entry + 4;
    if (!list || sreg32(n) >= sreg32(MaxSolids) || sreg32(n) < 0)
    {
        cpu.eax = 0;
        return;
    }
    cpu.eax = 1;
    Merge& g = s_merge;
    gather(g, list, n);
    if (g.count == 0)
        return;
    const reg32 frame = entry - 0x438;
    rc::st32(frame - 4, g.count * 4);
    call(app, cpu, sub_575620, frame - 4);
    if (cpu.terminate)
        return;
    const reg32 counts = cpu.eax;
    count(g);
    call(app, cpu, sub_43bdf0, frame);
    if (cpu.terminate)
        return;
    rc::st32(frame - 4, reg32(g.total) * 4);
    call(app, cpu, sub_575620, frame - 4);
    if (cpu.terminate)
        return;
    const reg32 merged = cpu.eax;
    const normals::Ahead* ahead = taken(g);
    if (!ahead)
        select(g, normals::Live{});
    const reg32* picks = ahead ? ahead->picks : g.picks;
    const std::vector<reg32>& order = ahead ? ahead->merged : g.merged;
    memcpy(rc::host(counts), picks, sizeof(reg32) * g.count);
    memcpy(rc::host(merged), order.data(), sizeof(reg32) * order.size());
    const reg32 picked = reg32(order.size());
    for (reg32 i = 0; i < g.count; ++i)
    {
        if (!g.objects[i])
            continue;
        rc::st32(frame - 4, picked);
        rc::st32(frame - 8, merged);
        cpu.ecx = g.objects[i];
        cpu.ebx = merged;
        cpu.ebp = g.count;
        cpu.esi = i;
        call(app, cpu, sub_488ff0, frame - 8);
        if (cpu.terminate)
            return;
    }
    rc::st32(frame - 4, counts);
    call(app, cpu, sub_575630, frame - 4);
    if (cpu.terminate)
        return;
    rc::st32(frame - 8, merged);
    call(app, cpu, sub_575630, frame - 8);
    if (cpu.terminate)
        return;
    cpu.eax = 1;
    cpu.ebx = ebx;
    cpu.ebp = ebp;
    cpu.esi = esi;
    cpu.esp = entry + 4;
}

#ifdef DEV_TOOLS
struct Seen
{
    std::vector<reg32> objects;
    std::vector<reg32> merged;
    reg32 picked = 0;
    bool same = true;           // every call had the first call's list and count
};

Seen s_seen;
uint32_t s_compared = 0, s_mismatches = 0;

void record(x86::CPU& cpu)
{
    const reg32 merged = argument(cpu, 0), picked = argument(cpu, 1);
    if (s_seen.objects.empty())
    {
        s_seen.picked = picked;
        s_seen.merged.resize(picked);
        for (reg32 k = 0; k < picked; ++k)
            s_seen.merged[k] = rc::ld32(merged + 4 * k);
    }
    else if (picked != s_seen.picked)
        s_seen.same = false;
    s_seen.objects.push_back(cpu.ecx);
}

// Guest runs; its 0x488FF0 calls checked against the native merge.
void check(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 list = argument(cpu, 0), n = argument(cpu, 1);
    Merge& g = s_merge;
    std::vector<reg32> objects;
    if (list && sreg32(n) < sreg32(MaxSolids) && sreg32(n) >= 0)
    {
        gather(g, list, n);
        count(g);
        select(g, normals::Live{});
        for (reg32 i = 0; i < g.count; ++i)
            if (g.objects[i])
                objects.push_back(g.objects[i]);
    }
    else
        g.merged.clear();
    s_seen = Seen();
    normals::tap = record;
    sub_488f10_guest(app, cpu);
    normals::tap = nullptr;
    const bool ok = s_seen.same && s_seen.objects == objects &&
                    (objects.empty() || (s_seen.picked == g.merged.size() && s_seen.merged == g.merged));
    ++s_compared;
    if (!ok && ++s_mismatches <= 5)
        pf::logInfo("check sub_488f10: mismatch: %u solids (guest %u calls), total %d, native %u entries, guest %u",
                    unsigned(objects.size()), unsigned(s_seen.objects.size()), int(g.total), unsigned(g.merged.size()),
                    unsigned(s_seen.picked));
    if (!ok || s_compared % 20 == 0)
        pf::logInfo("check sub_488f10: %u compared, %u mismatches", unsigned(s_compared), unsigned(s_mismatches));
}
#endif

}

void sub_488f10(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x488f10);
#ifdef DEV_TOOLS
    if (NFSU_DEV_BOOL_CACHED("sub_488f10_check", false))
    {
        check(app, cpu);
        return;
    }
#endif
    if (!NFSU_NATIVE("sub_488f10_native"))
    {
        sub_488f10_guest(app, cpu);
        return;
    }
    body(app, cpu);
}

}}
