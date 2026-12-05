// Native sub_5ceb30: SubmitMesh (cdecl, 9 arguments) queues an entry under its material group, made and linked on
// first use; empty pools run the guest allocator.

#include <native/common.h>
#include <native/shadow.h>
#include <offload.h>
#include <platform/cached.h>
#include <platform/config.h>
#include <platform/switches.h>
#ifdef DEV_TOOLS
#include "../../dev/draw_objects.h"
#include <platform/log.h>
#include <atomic>
#include <vector>
#endif

namespace ug2
{

void sub_5ceb30_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_440e50(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

const reg32 GroupPool = 0x870918;
const reg32 EntryPool = 0x87091c;
const reg32 GroupCount = 0x87094c;

// The guest's 0x440e50 call, with the guest's registers.
__attribute__((noinline)) reg32 allocate(win32::WinApplication* app, x86::CPU& cpu, reg32 pool, reg32 E, reg32 ebp,
                                         reg32 esi, reg32 edi)
{
    const reg32 oebp = cpu.ebp, oesi = cpu.esi, oedi = cpu.edi;
    rc::st32(E - 4, oebp);
    rc::st32(E - 8, oesi);
    rc::st32(E - 0xc, oedi);
    rc::st32(E - 0x10, pool);
    cpu.esp = E - 0x14;
    cpu.ebp = ebp;
    cpu.esi = esi;
    cpu.edi = edi;
    sub_440e50(app, cpu);
    cpu.esp = E;
    cpu.ebp = oebp;
    cpu.esi = oesi;
    cpu.edi = oedi;
    return cpu.eax;
}

// bPool::Alloc (0x440d40) of the free list's first node.
inline void pop(reg32 pool, reg32 node)
{
    const reg32 next = rc::ld32(node);
    const reg32 used = rc::ld32(pool + 0x18) + 1;
    if (int32_t(used) > int32_t(rc::ld32(pool + 0x1c)))
        rc::st32(pool + 0x1c, used);
    rc::st32(pool + 0x18, used);
    const bool clear = (rc::ld8(pool + 0x14) & 2) != 0;
    rc::st32(pool + 0x10, next);
    if (clear) [[unlikely]]
    {
        const int32_t words = int32_t(rc::ld32(pool + 0x28)) >> 2;
        for (int32_t i = 0; i < words; ++i)
            rc::st32(node + 4 * reg32(i), 0);
    }
}

// Stack words: item, Q, flags, V, pm, matrix, w, e, pass.
[[gnu::always_inline]] inline void body(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("submit_mesh_native"))
    {
        sub_5ceb30_guest(app, cpu);
        return;
    }
    const reg32 E = cpu.esp;
    const auto arg = [E](int n) { return reg32(reinterpret_cast<const uint32_t*>(rc::host(E + 4))[n]); };
    const reg32 pm = arg(4);
    const reg32 head = rc::ld32(pm);
    const reg32 current = rc::ld32(head + 0x1c);
    const reg32 V = arg(3);
    if (current == 0 || rc::ld32(current + 0x14) != V)
    {
        const reg32 pool = rc::ld32(GroupPool);
        reg32 g = rc::ld32(pool + 0x10);
        if (g != 0) [[likely]]
            pop(pool, g);
        else
        {
            g = allocate(app, cpu, pool, E, head, pm, V);
            if (cpu.terminate)
                return;
        }
        if (g != 0)
        {
            const reg32 link = g + 0x18;
            rc::st32(link, link);
            rc::st32(link + 4, link);
            rc::st32(g + 0x10, pm);
            rc::st32(g + 8, 0);
            rc::st32(g + 0xc, 0);
        }
        rc::st32(head + 0x1c, g);
        const bool second = rc::ld8(pm + 0x54) != 0;
        const reg32 kind = rc::ld32(V + 4);
        const reg32 slot = reg32(int32_t(int8_t(rc::ld8(pm + 0x51)))) * 0x17 + kind;
        const reg32 list = slot * 8 + (second ? 0x8712f0u : 0x870d30u);
        const reg32 tail = rc::ld32(list + 4);
        rc::st32(tail, g);
        rc::st32(list + 4, g);
        rc::st32(g + 4, tail);
        rc::st32(g, list);
        rc::st32(GroupCount, rc::ld32(GroupCount) + 1);
    }
    const reg32 pool = rc::ld32(EntryPool);
    const reg32 group = rc::ld32(head + 0x1c);
    reg32 entry = rc::ld32(pool + 0x10);
    if (entry != 0) [[likely]]
        pop(pool, entry);
    else
    {
        entry = allocate(app, cpu, pool, E, head, group, V);
        if (cpu.terminate)
            return;
    }
    const reg32 item = arg(0);
    if (entry != 0)
    {
        rc::st32(entry + 0x10, arg(1));
        rc::st32(entry + 0x14, arg(2));
        rc::st32(entry + 0x1c, arg(6));
        rc::st32(entry + 0x20, arg(7));
        rc::st32(entry + 8, item);
        rc::st32(entry + 0xc, 0);
        rc::st32(entry + 0x24, arg(5));
        rc::st32(entry + 0x18, V);
        rc::st32(entry + 0x28, arg(8));
    }
    const reg32 last = rc::ld32(group + 0x1c);
    rc::st32(last, entry);
    rc::st32(group + 0x1c, entry);
    rc::st32(entry, group + 0x18);
    rc::st32(entry + 4, last);
    const reg32 count = rc::ld32(group + 8);
    const reg32 size = rc::ld32(group + 0xc);
    rc::st32(group + 0x14, V);
    rc::st32(group + 8, count + 1);
    rc::st32(group + 0xc, size + rc::ld32(item + 0xc));
    cpu.esp = E + 4;
}

reg32 nodeBytes(reg32 pool, reg32 fields)
{
    const int32_t words = (rc::ld8(pool + 0x14) & 2) ? int32_t(rc::ld32(pool + 0x28)) >> 2 : 0;
    return words > int32_t(fields / 4) ? reg32(words) * 4 : fields;
}

// Ranges one call writes; false if a pool is empty.
template< typename F >
bool forWrites(x86::CPU& cpu, F add)
{
    const reg32 gp = rc::ld32(GroupPool), ep = rc::ld32(EntryPool);
    const reg32 g = rc::ld32(gp + 0x10), e = rc::ld32(ep + 0x10);
    if (g == 0 || e == 0 || (gp == ep && rc::ld32(g) == 0))
        return false;
    const reg32 pm = argument(cpu, 4), V = argument(cpu, 3);
    const reg32 head = rc::ld32(pm);
    const reg32 current = rc::ld32(head + 0x1c);
    add(gp + 0x10, 0x10);
    add(ep + 0x10, 0x10);
    add(head + 0x1c, 4);
    add(GroupCount, 4);
    add(g, nodeBytes(gp, 0x20));
    add(e, nodeBytes(ep, 0x2c));
    if (gp == ep)
        add(rc::ld32(g), nodeBytes(ep, 0x2c));
    if (current != 0)
    {
        add(current, 0x20);
        add(rc::ld32(current + 0x1c), 4);
    }
    const reg32 slot = reg32(int32_t(int8_t(rc::ld8(pm + 0x51)))) * 0x17 + rc::ld32(V + 4);
    const reg32 list = slot * 8 + (rc::ld8(pm + 0x54) ? 0x8712f0u : 0x870d30u);
    add(list, 8);
    add(rc::ld32(list + 4), 4);
    return true;
}

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    forWrites(cpu, [&](reg32 address, reg32 size) { spans.push_back({address, size, false}); });
}

// Callers read ebx, esp and esi (ug2_layout.h).
const shadow::Spec spec = {"sub_5ceb30", shadow::Ebx | shadow::Esp | shadow::Esi, 0, false, false};

#ifdef DEV_TOOLS
std::atomic<uint32_t> s_checked{0}, s_mismatches{0}, s_skipped{0};

struct Saved
{
    reg32 address, size;
    uint8_t before[64], guest[64];
};

void addSpan(std::vector<Saved>& spans, reg32 address, reg32 size)
{
    for (reg32 at = 0; at < size; at += 64)
    {
        Saved s;
        s.address = address + at;
        s.size = size - at < 64 ? size - at : 64;
        spans.push_back(s);
    }
}

// submit_mesh_check: guest, spans put back, native, compare.
void checked(win32::WinApplication* app, x86::CPU& cpu)
{
    std::vector<Saved> spans;
    if (!forWrites(cpu, [&](reg32 address, reg32 size) { addSpan(spans, address, size); }))
    {
        s_skipped.fetch_add(1, std::memory_order_relaxed);
        body(app, cpu);
        return;
    }
    for (Saved& s : spans)
        memcpy(s.before, rc::host(s.address), s.size);
    const x86::CPU entry = cpu;
    sub_5ceb30_guest(app, cpu);
    if (cpu.terminate)
        return;
    const reg32 gebx = cpu.ebx, gesp = cpu.esp, gesi = cpu.esi;
    for (Saved& s : spans)
        memcpy(s.guest, rc::host(s.address), s.size);
    for (auto s = spans.rbegin(); s != spans.rend(); ++s)
        memcpy(rc::host(s->address), s->before, s->size);
    cpu = entry;
    body(app, cpu);
    if (cpu.terminate)
        return;
    bool same = cpu.ebx == gebx && cpu.esp == gesp && cpu.esi == gesi;
    reg32 at = 0;
    for (const Saved& s : spans)
        if (memcmp(s.guest, rc::host(s.address), s.size) != 0)
        {
            same = false;
            at = s.address;
            break;
        }
    const uint32_t n = s_checked.fetch_add(1, std::memory_order_relaxed) + 1;
    if (!same && s_mismatches.fetch_add(1, std::memory_order_relaxed) < 5)
        pf::logInfo("submit mesh check: mismatch at call %u: span %08x; ebx %08x/%08x esp %08x/%08x esi %08x/%08x",
                    unsigned(n), unsigned(at), unsigned(cpu.ebx), unsigned(gebx), unsigned(cpu.esp), unsigned(gesp),
                    unsigned(cpu.esi), unsigned(gesi));
    if (n % 20000 == 0)
        pf::logInfo("submit mesh check: %u calls, %u mismatches, %u skipped (empty pool)", unsigned(n),
                    unsigned(s_mismatches.load()), unsigned(s_skipped.load()));
}
#endif

}

void sub_5ceb30(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_TOOLS
    const bool objects = drawobj::on();
#else
    const bool objects = false;
#endif
    const x86::reg32 info = offload::counting() || objects ? argument(cpu, 4) : 0;
#ifdef DEV_TOOLS
    if (NFSU_DEV_BOOL_CACHED("submit_mesh_check", false)) [[unlikely]]
        checked(app, cpu);
    else
#endif
        shadow::call(spec, app, cpu, body, sub_5ceb30_guest, declare);
    if (info && offload::counting())
        offload::submitted(info);
#ifdef DEV_TOOLS
    if (info && objects)
        drawobj::submitted(info);
#endif
}

}}
