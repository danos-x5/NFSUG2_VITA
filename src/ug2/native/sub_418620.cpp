// Native sub_418620: the player controller's road segment search (thiscall). Same segment, ties, floats and x87 state as
// the translated loop.

#include <native/common.h>
#include <native/shadow.h>
#include <platform/cached.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/switches.h>

#include <atomic>

namespace ug2
{

void sub_418620_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5e2e40(win32::WinApplication* app, x86::CPU& cpu);
void sub_40cd00(win32::WinApplication* app, x86::CPU& cpu);
void sub_411be0(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

using x86::reg32;

const reg32 SegmentArray = 0x883db0;
const reg32 SegmentCount = 0x883db4;
const reg32 SectionTable = 0x88a334;
const reg32 Route = 0x88f298;
const reg32 RouteReversed = 0x89e7a4;
const reg32 NormalScale = 0x81e7fc;

// Guest esp after the prologue's alignment, locals and pushes.
inline reg32 frameOf(reg32 entryEsp)
{
    return ((entryEsp - 4) & ~7u) - 0x48;
}

// Route point of a segment end (sub_5d3fb0, sub_5d3ff0).
inline reg32 point(reg32 segment, reg32 sectionField, reg32 indexField)
{
    const uint16_t section = rc::ld16(segment + sectionField);
    if (section == 0xffff)
        return 0;
    const uint16_t index = rc::ld16(segment + indexField);
    if (index == 0xffff)
        return 0;
    const int32_t s = int16_t(section);
    if (s < 0)
        return 0;
    const reg32 base = rc::ld32(SectionTable + reg32(s) * 4);
    if (!base)
        return 0;
    return reg32(int32_t(int16_t(index)) * 0x38) + base + 0x8c;
}

// Signed plane distance of p (sub_40cbc0, flag 0).
inline float plane(reg32 point, reg32 p, float scale)
{
    float nx = float(int32_t(int16_t(rc::ld16(point + 0x18))));
    nx *= scale;
    float ny = float(int32_t(int16_t(rc::ld16(point + 0x1a))));
    ny *= scale;
    float a = rc::ldf32a(p + 4);
    a -= rc::ldf32a(point + 4);
    a *= ny;
    float b = rc::ldf32a(p);
    b -= rc::ldf32a(point);
    b *= nx;
    a += b;
    return a;
}

// Heading against the point's direction (sub_401b20, then 0x41875f).
inline float heading(reg32 point, float scale, float vx, float vy)
{
    float dy = float(int32_t(int16_t(rc::ld16(point + 0x1a))));
    dy *= scale;
    float dx = float(int32_t(int16_t(rc::ld16(point + 0x18))));
    dx *= scale;
    float a = vy;
    a *= dy;
    float b = vx;
    b *= dx;
    a += b;
    return a;
}

struct Search
{
    reg32 best = 0;
    float bestDot = 0.0f;
    bool lastValid = false; // some segment has both points
    float lastDistance = 0.0f; // the guest's last x87 compare operand
};

// The loop 0x418650-0x4187dd: only route window hits can win.
Search search(x86::CPU& cpu, reg32 self, int32_t count)
{
    Search r;
    const reg32 segments = rc::ld32(SegmentArray);
    const reg32 car = rc::ld32(self + 4);
    const reg32 position = car + 0x60;
    const float scale = rc::ldf32a(NormalScale);

    for (int32_t i = count - 1; i >= 0; --i)
    {
        const reg32 segment = segments + reg32(i) * 0x20;
        const reg32 a = point(segment, 0x18, 0x1c);
        const reg32 b = point(segment, 0x1a, 0x1e);
        if (!a || !b)
            continue;
        r.lastValid = true;
        r.lastDistance = plane(a, position, scale);
        if (r.lastDistance < 0.0f)
            r.lastDistance = plane(b, position, scale);
        break;
    }

    if (!(rc::ldf32a(car + 0x42c) > 1.0f))
        return r;

    const float along = rc::ldf32a(car + 0x8fc);
    const bool wraps = rc::ld8(Route + 0x24) != 0;
    const float length = rc::ldf32a(Route + 0x18);
    const float half = rc::ldf32a(Route + 0x1c);
    const float minusHalf = -half;
    const bool reversed = rc::ld32(RouteReversed) != 0;
    // The guest negates d when reversed; 0 < -d < 300 is -300 < d < 0 exactly.
    const float low = reversed ? -300.0f : 0.0f;
    const float high = reversed ? 0.0f : 300.0f;
    bool haveVelocity = false;
    float vx = 0.0f, vy = 0.0f;

    auto consider = [&](reg32 segment) {
        const reg32 a = point(segment, 0x18, 0x1c);
        const reg32 b = point(segment, 0x1a, 0x1e);
        if (!a || !b)
            return;
        if (!(plane(a, position, scale) < 0.0f) || !(plane(b, position, scale) < 0.0f))
            return;
        if (!haveVelocity)
        {
            const reg32 v = car + 0x70;
            const float x = rc::ldf32a(v);
            const float y = rc::ldf32a(v + 4);
            float sq = y;
            sq *= y;
            float xx = x;
            xx *= x;
            sq += xx;
            const float length2 = cpu.fpu.sqrt(sq);
            if (length2 == 0.0f)
            {
                vx = 1.0f;
                vy = 0.0f;
            }
            else
            {
                float inverse = 1.0f;
                inverse /= length2;
                vx = inverse;
                vx *= x;
                vy = inverse;
                vy *= y;
            }
            haveVelocity = true;
        }
        const float dotB = heading(b, scale, vx, vy);
        const float dotA = heading(a, scale, vx, vy);
        if (dotA > r.bestDot)
        {
            r.bestDot = dotA;
            r.best = a;
        }
        if (dotB > r.bestDot)
        {
            r.bestDot = dotB;
            r.best = b;
        }
    };

    if (wraps)
    {
        for (int32_t i = 0; i < count; ++i)
        {
            const reg32 segment = segments + reg32(i) * 0x20;
            float d = along;
            d -= rc::ldf32a(segment);
            if (d < minusHalf)
                d += length;
            else if (d > half)
                d -= length;
            if (d > low && d < high)
                consider(segment);
        }
    }
    else
    {
        for (int32_t i = 0; i < count; ++i)
        {
            const reg32 segment = segments + reg32(i) * 0x20;
            float d = along;
            d -= rc::ldf32a(segment);
            if (d > low && d < high)
                consider(segment);
        }
    }
    return r;
}

// Section id of the current point, or -1 (0x4187ef).
inline reg32 currentSectionId(reg32 self)
{
    const reg32 current = rc::ld32(self + 0xc);
    if (!current)
        return 0xffffffffu;
    const reg32 section = rc::ld32(SectionTable + (rc::ld32(current + 0xc) & 0x7ff) * 4);
    return section ? reg32(rc::ld16(section + 0xa)) : 0xffffffffu;
}


struct Entry
{
    reg32 esp, ebx, ebp, esi, edi, fpuCount;
};

inline Entry entryOf(const x86::CPU& cpu)
{
    return {cpu.esp, cpu.ebx, cpu.ebp, cpu.esi, cpu.edi, cpu.fpu.count};
}

// The epilogue at 0x4188aa, edx as the guest leaves it.
void leave(x86::CPU& cpu, const Entry& e, reg32 edx)
{
    cpu.edx = edx;
    cpu.ebx = e.ebx;
    cpu.ebp = e.ebp;
    cpu.esi = e.esi;
    cpu.edi = e.edi;
    cpu.esp = e.esp + 4;
    cpu.fpu.count = e.fpuCount;
}

// Dead x87 slot and status word as the loop leaves them.
void loopFpuState(x86::CPU& cpu, const Search& r, reg32 fpuCount)
{
    if (!r.lastValid)
        return;
    cpu.fpu.regs[(fpuCount + 1) & 7] = r.lastDistance;
    cpu.fpu.compare(r.lastDistance, 0.0f);
}

// Point change (0x418824): nearest point, height check, virtual set.
void changePoint(win32::WinApplication* app, x86::CPU& cpu, const Entry& e, reg32 self, reg32 best, int32_t count)
{
    const reg32 frame = frameOf(e.esp);
    const reg32 last = rc::ld32(SegmentArray) + reg32(count - 1) * 0x20;
    const reg32 section = rc::ld32(SectionTable + (rc::ld32(best + 0xc) & 0x7ff) * 4);
    const reg32 car = rc::ld32(self + 4);
    rc::st32(frame - 4, 0);
    rc::st32(frame - 8, 1);
    rc::st32(frame - 12, 0x47c34f80u);
    rc::st32(frame - 16, car + 0x60);
    cpu.ecx = section;
    cpu.ebx = point(last, 0x1a, 0x1e);
    cpu.esp = frame - 20;
    cpu.ebp = self;
    cpu.esi = last;
    cpu.edi = point(last, 0x18, 0x1c);
    cpu.fpu.count = e.fpuCount;
    sub_5e2e40(app, cpu);
    const reg32 found = cpu.eax;
    reg32 edx = cpu.edx;
    reg32 esp = cpu.esp;
    reg32 ebp = cpu.ebp;
    if (!found)
    {
        leave(cpu, e, edx);
        return;
    }

    const reg32 edi = rc::ld32(ebp + 4);
    rc::st32(esp - 4, edi + 0x60);
    cpu.ecx = found;
    cpu.esp = esp - 8;
    cpu.fpu.count = e.fpuCount;
    sub_40cd00(app, cpu);
    reg32 eax = cpu.eax;
    edx = cpu.edx;
    if (!(float(cpu.fpu.regs[(e.fpuCount + 1) & 7]) < 0.0f))
    {
        leave(cpu, e, edx);
        return;
    }

    eax = reg32(int32_t(int16_t(rc::ld16(found + 0x12)))) << 13;
    rc::st32(esp + 0x2c, eax);
    float height = float(int32_t(eax));
    height *= 1.0f / 65536.0f;
    height -= rc::ldf32a(edi + 0x68);
    height = cpu.fpu.abs(height);
    cpu.fpu.compare(height, 5.0f);
    eax = (eax & 0xffff0000u) | x86::reg16(cpu.fpu.status.word);
    if (!(height <= 5.0f))
    {
        leave(cpu, e, edx);
        return;
    }

    edx = rc::ld32(ebp);
    rc::st32(esp - 4, found);
    cpu.ip = rc::ld32(edx + 0x18);
    cpu.eax = eax;
    cpu.ecx = ebp;
    cpu.edx = edx;
    cpu.esp = esp - 8;
    cpu.esi = found;
    cpu.edi = edi;
    cpu.fpu.count = e.fpuCount;
    app->dynamic_call(cpu.ip, cpu);
    if (cpu.terminate)
        return;
    esp = cpu.esp;
    ebp = cpu.ebp;
    RC_FPU_CALL(cpu, e.fpuCount, 0x41888eu);
    cpu.ecx = ebp + 0x68;
    cpu.esp = esp - 4;
    cpu.fpu.count = e.fpuCount;
    sub_411be0(app, cpu);
    if (cpu.terminate)
        return;
    edx = cpu.edx;
    ebp = cpu.ebp;
    for (reg32 slot = ebp + 0x14; slot != ebp + 0x54; slot += 4)
        rc::st32(slot, rc::ld32(slot) & 0xfffffffcu);
    leave(cpu, e, edx);
}

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    const Entry e = entryOf(cpu);
    const reg32 self = cpu.ecx;
    const int32_t count = int32_t(rc::ld32(SegmentCount));
    if (count <= 0)
    {
        leave(cpu, e, cpu.edx);
        return;
    }
    const Search r = search(cpu, self, count);
    loopFpuState(cpu, r, e.fpuCount);
    if (!r.best)
    {
        leave(cpu, e, reg32(count) * 0x20);
        return;
    }
    const reg32 bestSection = rc::ld32(r.best + 0xc) & 0x7ff;
    if (bestSection == currentSectionId(self))
    {
        leave(cpu, e, bestSection);
        return;
    }
    changePoint(app, cpu, e, self, r.best, count);
}

void declare(x86::CPU& cpu, shadow::Spans& spans)
{
    spans.push_back({cpu.ecx + 0x14, 0x40, false});
}

const shadow::Spec spec = {"sub_418620",
                           shadow::Edx | shadow::Ebx | shadow::Esp | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false,
                           false};

std::atomic<uint32_t> s_checked{0}, s_mismatches{0}, s_found{0}, s_changes{0};

// road_scan_check: native search against the guest's dead frame.
void checked(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::CPU entry = cpu;
    const reg32 self = cpu.ecx;
    const int32_t count = int32_t(rc::ld32(SegmentCount));
    Search r;
    reg32 edx = entry.edx;
    bool change = false;
    x86::CPU predicted = entry;
    if (count > 0)
    {
        r = search(predicted, self, count);
        loopFpuState(predicted, r, entry.fpu.count);
        edx = reg32(count) * 0x20;
        if (r.best)
        {
            edx = rc::ld32(r.best + 0xc) & 0x7ff;
            change = edx != currentSectionId(self);
        }
    }

    sub_418620_guest(app, cpu);
    if (cpu.terminate)
        return;

    const reg32 frame = frameOf(entry.esp);
    const reg32 guestBest = rc::ld32(frame + 0x1c);
    const reg32 guestDot = rc::ld32(frame + 0x14);
    const reg32 slot = (entry.fpu.count + 1) & 7;
    const float guestSlot = cpu.fpu.regs[slot], nativeSlot = predicted.fpu.regs[slot];
    bool same = guestBest == r.best && guestDot == bits(r.bestDot) && cpu.esp == entry.esp + 4 &&
                cpu.ebx == entry.ebx && cpu.ebp == entry.ebp && cpu.esi == entry.esi && cpu.edi == entry.edi &&
                cpu.fpu.count == entry.fpu.count;
    if (!change)
        same = same && cpu.edx == edx && cpu.fpu.status.word == predicted.fpu.status.word &&
               bits(guestSlot) == bits(nativeSlot);

    const uint32_t n = s_checked.fetch_add(1, std::memory_order_relaxed) + 1;
    if (r.best)
        s_found.fetch_add(1, std::memory_order_relaxed);
    if (change)
        s_changes.fetch_add(1, std::memory_order_relaxed);
    if (!same && s_mismatches.fetch_add(1, std::memory_order_relaxed) < 5)
    {
        const reg32 car = rc::ld32(self + 4);
        pf::logInfo("road scan check: mismatch at call %u: segments %d, car %08x at (%.3f, %.3f) speed %.3f along %.3f; "
                    "best native %08x %08x guest %08x %08x; edx native %08x guest %08x; status native %04x guest %04x; "
                    "slot native %08x guest %08x",
                    unsigned(n), int(count), car, double(rc::ldf32(car + 0x60)), double(rc::ldf32(car + 0x64)),
                    double(rc::ldf32(car + 0x42c)), double(rc::ldf32(car + 0x8fc)), r.best, bits(r.bestDot), guestBest,
                    guestDot, edx, cpu.edx, unsigned(predicted.fpu.status.word), unsigned(cpu.fpu.status.word),
                    bits(nativeSlot), bits(guestSlot));
    }
    if (n % 1000 == 0)
        pf::logInfo("road scan check: %u calls, %u mismatches, %u with a best point, %u point changes", unsigned(n),
                    unsigned(s_mismatches.load()), unsigned(s_found.load()), unsigned(s_changes.load()));
}

}

void sub_418620(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!NFSU_NATIVE("road_scan_native"))
    {
        sub_418620_guest(app, cpu);
        return;
    }
    if (NFSU_DEV_BOOL_CACHED("road_scan_check", false)) [[unlikely]]
    {
        checked(app, cpu);
        return;
    }
    shadow::call(spec, app, cpu, body, sub_418620_guest, declare);
}

}}
