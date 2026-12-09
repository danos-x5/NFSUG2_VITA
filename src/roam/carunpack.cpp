// Online free roam: a car read's JDLZ, HUFF and COMP blocks unpacked and merged copies made on the cars' thread before
// the game ends it, which then uses them; vinyl colours after.
#include "carunpack.h"
#include "carwork.h"
#include "roam_host_vita.h"
#include "unpackhuff.h"
#include "../ug2/native/merged_read.h"

#include <lib/file.h>
#include <lib/guest.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/time.h>
#include <winapi/d3d9_native.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <memory>
#include <string>
#include <vector>

namespace bridge = win32::d3d9::bridge;

namespace roam { namespace unpack
{

bool g_carRead;

namespace
{

// The read queue (0x57E800): reads under way, the first one's fields, a merged read's.
const uint32_t UnderWay = 0x008650f4, First = 0x00865550, Polls = 0x00865110, Waiting = 0x00865220;
const uint32_t PollFiles = 0x006f56bd, PollReads = 0x0057c920;
const uint32_t MergedEnd = 0x0057d8c0, SolidEnd = 0x0048cf90;
const uint32_t MaxBlocks = 16, MaxPacked = 512 * 1024, MaxSize = 4 * 1024 * 1024;
// A callback held for the read service's next call; with the sync flag, a wait (0x57E3B0) or a note (0x57D5B0) before
// each end when set.
const uint32_t ReadQueueHeld = 0x00864f58, ReadQueueSync = 0x007fb534, ReadQueueWait = 0x008650d0, ReadQueueNote = 0x008650d4;
const uint32_t MaxPending = 4;      // 8-bit textures at once, 1.8 MB each at most
const uint32_t MaxCopies = 64;
const uint64_t MemTop = 0x100000000ull;
const uint32_t HuffSlack = 64;      // bytes past a HUFF block's stated stream copied: its reads run ahead

struct Block
{
    std::unique_ptr<uint8_t[]> packed, bytes;
    uint32_t magic, packedSize, size, compare;      // size: bytes written (COMP: room until made); compare: bytes read
    bool ok, used;
};

// A merged read's copy of one of its reads, into that read's own buffer.
struct Copy
{
    uint32_t index, to, from, bytes;
    bool used;
};

// Writes guest memory: buffers of reads under way, untouched until their end, which waits for it (docs section 21).
struct Ahead : work::Job
{
    Ahead() : Job(&run, ROAM_WORK_UNPACK) {}
    std::vector<Block> blocks;
    std::vector<Copy> copies;
    uint32_t read = 0, merged = 0, node = 0;

    static void run(work::Job* job)
    {
        Ahead& a = *static_cast<Ahead*>(job);
        for (const Copy& c : a.copies)
        {
            memcpy(win32::g_guestBase + c.to, win32::g_guestBase + c.from, c.bytes);
            work::testDelay();
        }
        for (Block& b : a.blocks)
        {
            if (b.magic == Jdlz)
            {
                b.ok = jdlz(b.packed.get(), b.packedSize, b.bytes.get(), b.size);
                b.compare = b.packedSize;
            }
            else if (b.magic == Huff)
                b.ok = huff(b.packed.get(), b.packedSize, b.bytes.get(), b.size, b.compare);
            else
                b.ok = comp(b.packed.get(), b.packedSize, b.bytes.get(), b.size, b.size, b.compare);
            work::testDelay();
        }
    }
};

struct Colours : work::Job
{
    Colours() : Job(&run, ROAM_WORK_COLOURS) {}
    std::unique_ptr<uint8_t[]> indices;
    uint32_t palette[256];
    std::vector<uint32_t> counts;                   // a level's pixels
    std::vector<uint32_t*> to;
    std::vector<bridge::Held*> levels;              // theirs; checked: the game's own are in the texture
    std::unique_ptr<uint32_t[]> own;
    uint32_t texture = 0;

    static void run(work::Job* job)
    {
        Colours& c = *static_cast<Colours*>(job);
        const uint8_t* from = c.indices.get();
        for (size_t l = 0; l < c.to.size(); from += c.counts[l++])
            expand(from, c.palette, c.to[l], c.counts[l]);
    }
};

Ahead* s_ahead;                     // posted; freed when the thread is done with it
bool s_taking;                      // its blocks are for this call
bool s_car;                         // this call is for a car's load
int s_depth;                        // timed parts under way
const Block* s_checked;
bool s_vinyls;                      // the read being ended is of a VINYLS.BIN
std::vector<Colours*> s_colours;    // in the order made
RoamUnpackStats s_stats;
void finishFill();

bool aheadOn()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_unpack_thread", true);
    return s_on;
}

bool copiesOn()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_copy_thread", true);
    return s_on;
}

bool othersOn()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_unpack_huff", true);
    return s_on;
}

bool coloursOn()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_vinyl_thread", true);
    return s_on;
}

// The game makes it as well.
void checkLevels(const Colours& c)
{
    for (size_t l = 0; l < c.to.size(); ++l)
    {
        bridge::Held* theirs = bridge::holdPixels(c.texture, false, c.counts[l] * 4, uint32_t(l));
        if (!theirs)
            continue;
        const bool same = !memcmp(bridge::heldPixels(theirs), c.to[l], c.counts[l] * 4);
        (same ? pf::logInfo : pf::logError)("[roam] unpack check: %u colours %s", c.counts[l], same ? "are the game's" : "differ from the game's");
        bridge::releaseHeld(theirs, false);
    }
}

uint32_t call(win32::WinApplication* app, x86::CPU& cpu, uint32_t fn, uint32_t ecx, std::initializer_list<uint32_t> args)
{
    const x86::CPU save = cpu;
    cpu.esp = (cpu.esp - 1024u) & ~15u;
    cpu.esp -= 4 * uint32_t(args.size());
    uint32_t at = cpu.esp;
    for (uint32_t a : args)
    {
        rc::st32(at, a);
        at += 4;
    }
    cpu.ecx = ecx;
    native::callGuest(app, cpu, fn);
    const uint32_t r = cpu.eax;
    cpu = save;
    return r;
}

bool carFile(uint32_t read)
{
    const char* name = reinterpret_cast<const char*>(win32::g_guestBase + read + 0xc);
    return !strncasecmp(name, "CARS\\", 5);
}

bool vinylFile(uint32_t read)
{
    const char* name = reinterpret_cast<const char*>(win32::g_guestBase + read + 0xc);
    const char* const at = strstr(name, "VINYLS");
    return carFile(read) && at && at[-1] == '\\';
}

// The first read under way; 0 none.
uint32_t firstRead()
{
    const uint32_t read = rc::ld32(First);
    return x86::sreg32(rc::ld32(UnderWay)) > 0 && read != First ? read : 0;
}

// A car file's read: geometry, textures, vinyls, other (carload.h CL_RD_*).
int kindOf(uint32_t read)
{
    const char* name = reinterpret_cast<const char*>(win32::g_guestBase + read + 0xc);
    const char* const slash = strrchr(name, '\\');
    const char* const file = slash ? slash + 1 : name;
    return !strncasecmp(file, "GEOMETRY", 8) ? 0 : !strncasecmp(file, "TEXTURES", 8) ? 1 : !strncasecmp(file, "VINYLS", 6) ? 2 : 3;
}

uint32_t nameHash(const char* name)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < 64 && name[i]; ++i)
        h = (h ^ uint8_t(name[i])) * 16777619u;
    return h;
}

// The file device's reads of car files, from its thread: a ring the game thread drains.
struct DeviceRead
{
    std::atomic<uint32_t> seq{0};
    RoamDeviceRead read;
};
const uint32_t RingSize = 64;
DeviceRead s_ring[RingSize];
std::atomic<uint32_t> s_ringHead{0};
uint32_t s_ringTail;

void deviceRead(const std::string& path, uint32_t bytes, uint64_t t0, uint64_t t1)
{
    const size_t slash = path.find_last_of('/');
    const char* file = path.c_str() + (slash == std::string::npos ? 0 : slash + 1);
    const uint32_t at = s_ringHead.fetch_add(1, std::memory_order_relaxed);
    DeviceRead& d = s_ring[at % RingSize];
    d.read.kind = !strncasecmp(file, "GEOMETRY", 8) ? 0 : !strncasecmp(file, "TEXTURES", 8) ? 1 : !strncasecmp(file, "VINYLS", 6) ? 2 : 3;
    d.read.bytes = bytes;
    d.read.t0 = int64_t(t0);
    d.read.t1 = int64_t(t1);
    d.seq.store(at + 1, std::memory_order_release);
}

int deviceReads(RoamDeviceRead* out, int max)
{
    int n = 0;
    const uint32_t head = s_ringHead.load(std::memory_order_acquire);
    if (head - s_ringTail > RingSize)
        s_ringTail = head - RingSize;
    for (; s_ringTail != head && n < max; ++s_ringTail)
    {
        const DeviceRead& d = s_ring[s_ringTail % RingSize];
        if (d.seq.load(std::memory_order_acquire) != s_ringTail + 1)
            break;
        out[n++] = d.read;
    }
    return n;
}

int s_endedKind = -1;               // the last call's car read: its kind, its bytes; -1 none
uint32_t s_endedBytes;

void add(Ahead& a, uint32_t at, uint32_t bytes, uint32_t& packedSum, uint32_t& sizeSum)
{
    Block b = {};
    const uint8_t* const p = win32::g_guestBase + at;
    if (a.blocks.size() == MaxBlocks || bytes < 16)
        return;
    b.magic = word(p);
    if (b.magic == Jdlz)
    {
        if (!jdlzSizes(p, bytes, b.packedSize, b.size))
            return;
    }
    else if (othersOn() && ((b.magic == Huff && p[4] == 1) || b.magic == Comp))
    {
        b.size = word(p + 8);
        b.packedSize = b.magic == Comp ? word(p + 12) : uint32_t(std::min<uint64_t>(bytes, uint64_t(word(p + 12)) + 16 + HuffSlack));
        if (!b.size || b.packedSize < 16 || b.packedSize > bytes)
            return;
    }
    else
        return;
    if (packedSum + b.packedSize > MaxPacked || b.size > MaxSize - sizeSum)
    {
        ++s_stats.large;
        return;
    }
    b.packed.reset(new (std::nothrow) uint8_t[b.packedSize]);
    b.bytes.reset(new (std::nothrow) uint8_t[b.size]);
    if (!b.packed || !b.bytes)
        return;
    memcpy(b.packed.get(), win32::g_guestBase + at, b.packedSize);
    packedSum += b.packedSize;
    sizeSum += b.size;
    a.blocks.push_back(std::move(b));
}

bool earlyMerged(uint32_t merged, uint32_t index);

// Its blocks, as its end (0x57C3F0, 0x48CF90) will meet them; none of reads ended early (endPart).
void gather(Ahead& a, uint32_t read)
{
    uint32_t packedSum = 0, sizeSum = 0;
    const bool unpacks = aheadOn();
    if (unpacks && rc::ld32(read + 0x5c) == SolidEnd)
        add(a, rc::ld32(read + 8), rc::ld32(read + 0x4c), packedSum, sizeSum);
    if (rc::ld32(read + 0x5c) != MergedEnd)
        return;
    const uint32_t merged = rc::ld32(read + 0x60), buffer = rc::ld32(merged), base = rc::ld32(merged + 4);
    const uint32_t end = rc::ld32(merged + 8), count = rc::ld32(merged + 0x10);
    for (uint32_t i = 0; i < count && i < MaxBlocks; ++i)
    {
        if (earlyMerged(merged, i))
            continue;
        const uint32_t one = rc::ld32(merged + 0x14 + 4 * i), from = rc::ld32(one + 0x48), bytes = rc::ld32(one + 0x4c);
        if (unpacks && rc::ld32(one + 0x5c) == SolidEnd && from >= base && bytes <= end - from)
            add(a, buffer + from - base, bytes, packedSum, sizeSum);
    }
    if (!copiesOn() || end < base || x86::sreg32(count) <= 0 || count > MaxCopies)
        return;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (earlyMerged(merged, i))
            continue;
        const uint32_t one = rc::ld32(merged + 0x14 + 4 * i), from = rc::ld32(one + 0x48), bytes = rc::ld32(one + 0x4c);
        const uint32_t to = rc::ld32(one + 8), at = buffer + from - base;
        if (from >= base && bytes && bytes <= end - from && to >= 0x10000 && uint64_t(to) + bytes <= MemTop
            && !::native::overlaps(to, bytes, buffer, end - base))
            a.copies.push_back({i, to, at, bytes, false});
    }
    a.merged = merged;
}

// Its read has gone: another may have its record.
void follow()
{
    if (s_ahead && s_ahead->read != firstRead())
        s_ahead->read = 0;
}

RoamJob s_last;                     // the last unpack's, for the timeline

void drop()
{
    if (s_ahead && work::ended(s_ahead))
    {
        work::state(s_ahead, &s_last);
        s_last.read = s_ahead->node;
    }
    delete s_ahead;
    s_ahead = nullptr;
}

}

bool checking()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_unpack_check", false);
    return s_on;
}

namespace
{

// The first read's work posted; true posted.
bool post(win32::WinApplication* app, x86::CPU& cpu)
{
    if (rc::ld32(Polls))
    {
        call(app, cpu, PollFiles, 0, {});
        call(app, cpu, PollReads, 0, {});
    }
    const uint32_t read = firstRead();
    if (!read || rc::ld32(read + 0x70) != 2 || rc::ld32(read + 0x74) || rc::ld32(read + 0x50) != rc::ld32(read + 0x4c) || !carFile(read))
        return false;
    std::unique_ptr<Ahead> a(new Ahead());
    gather(*a, read);
    if (a->blocks.empty() && a->copies.empty())
        return false;
    a->read = a->node = read;
    s_ahead = a.release();
    work::post(s_ahead);
    ++s_stats.reads;
    return true;
}

}

// The longest wait for a read's blocks (free_roam_unpack_wait_ms).
uint64_t waitUs()
{
    const int ms = NFSU_DEV_INT("free_roam_unpack_wait_ms", 5000);
    return uint64_t(ms < 0 ? 0 : ms) * 1000u;
}

bool busy()
{
    follow();
    return s_ahead && s_ahead->read && !s_ahead->copies.empty() && !work::ended(s_ahead)
        && pf::ticksUs() - s_ahead->posted <= waitUs();
}

bool ahead(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!aheadOn() && !copiesOn())
        return false;
    follow();
    if (s_ahead)
    {
        if (!work::ended(s_ahead))
        {
            if (!s_ahead->read || pf::ticksUs() - s_ahead->posted > waitUs())
                return false;
            ++s_stats.holds;
            return true;
        }
        if (s_ahead->read)
            return false;
        drop();
    }
    if (!post(app, cpu))
        return false;
    ++s_stats.holds;
    return true;
}

void prepare(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!aheadOn() && !copiesOn())
        return;
    follow();
    if (s_ahead)
    {
        if (!work::ended(s_ahead) || s_ahead->read)
            return;
        drop();
    }
    if (post(app, cpu))
        ++s_stats.early;
}

static uint64_t s_began;

namespace
{

bool copyCheck()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_copy_check", false);
    return s_on;
}

// Its copies are made before anyone reads or frees what they write.
void settle()
{
    if (!s_ahead || s_ahead->copies.empty() || work::ended(s_ahead))
        return;
    ++s_stats.copyWaits;
    s_stats.copyWaitUs += work::wait(s_ahead);
}

void enterMerged(uint32_t)
{
    settle();
}

bool copiedMerged(uint32_t merged, uint32_t index, uint32_t to, uint32_t from, uint32_t bytes)
{
    if (!s_ahead || s_ahead->merged != merged || !work::ended(s_ahead))
        return false;
    for (Copy& c : s_ahead->copies)
    {
        if (c.index != index || c.used || c.to != to || c.from != from || c.bytes != bytes)
            continue;
        c.used = true;
        if (copyCheck())
        {
            const bool same = !memcmp(win32::g_guestBase + to, win32::g_guestBase + from, bytes);
            (same ? pf::logInfo : pf::logError)("[roam] copy check: %u bytes %s", bytes, same ? "are the game's" : "differ from the game's");
            return false;
        }
        ++s_stats.copiedAhead;
        s_stats.aheadBytes += bytes;
        return true;
    }
    return false;
}

uint64_t beginCopy()
{
    return partBegin();
}

void endCopy(uint64_t token, uint32_t bytes)
{
    partEnd(token, PartCopy, bytes);
}

void endBuffer(uint64_t token, uint32_t bytes)
{
    partEnd(token, PartBuffer, bytes);
}

bool earlyMerged(uint32_t merged, uint32_t index);
void overMerged(uint32_t merged);

[[maybe_unused]] const bool s_hooked = [] {
    ug2::native::merged::g_hooks = {&enterMerged, &copiedMerged, &beginCopy, &endCopy, &earlyMerged, &overMerged};
#ifdef DEV_TOOLS
    win32::File::s_carClock = &pf::ticksUs;
    win32::File::s_carRead = &deviceRead;
#endif
#ifdef DEV_SETTINGS
    bridge::g_bufferBegin = &beginCopy;
    bridge::g_bufferEnd = &endBuffer;
#endif
    return true;
}();

}

namespace
{

// A merged car read whose first reads ended early (endPart).
uint32_t s_earlyMerged, s_earlyCount, s_earlyBytes, s_earlyLast[4];   // ...its count, last read's record, buffer, bytes

uint32_t lastRead(uint32_t merged)
{
    const uint32_t count = rc::ld32(merged + 0x10);
    return count && count <= 4096 ? rc::ld32(merged + 0x14 + 4 * (count - 1)) : 0;
}

bool sameMerged(uint32_t merged)
{
    const uint32_t last = lastRead(merged);
    return merged == s_earlyMerged && last && rc::ld32(merged + 0x10) == s_earlyLast[0] && last == s_earlyLast[1]
        && rc::ld32(last + 8) == s_earlyLast[2] && rc::ld32(last + 0x4c) == s_earlyLast[3];
}

bool earlyMerged(uint32_t merged, uint32_t index)
{
    return index < s_earlyCount && sameMerged(merged);
}

void overMerged(uint32_t merged)
{
    if (merged == s_earlyMerged)
        s_earlyMerged = s_earlyCount = s_earlyBytes = 0;
}

uint32_t bytesLeft(uint32_t read)
{
    const uint32_t bytes = rc::ld32(read + 0x4c);
    return rc::ld32(read + 0x5c) == MergedEnd && s_earlyCount && sameMerged(rc::ld32(read + 0x60)) && s_earlyBytes < bytes
        ? bytes - s_earlyBytes : bytes;
}

}

void begin(bool car)
{
    s_began = pf::ticksUs();
    s_car = car;
    s_depth = 0;
    const uint32_t read = firstRead();
    g_carRead = read && carFile(read);
    s_vinyls = g_carRead && vinylFile(read);
    s_endedKind = g_carRead && rc::ld32(read + 0x70) == 2 ? kindOf(read) : -1;
    s_endedBytes = s_endedKind >= 0 ? bytesLeft(read) : 0;
    follow();
    if (s_ahead && s_ahead->read && !s_ahead->copies.empty())
        settle();
    s_taking = s_ahead && s_ahead->read && work::ended(s_ahead);
    if (!s_ahead || s_taking || !s_ahead->read)
        return;
    ++s_stats.late;
    s_ahead->read = 0;
}

uint64_t partBegin()
{
    if (!g_carRead)
        return 0;
    if (s_depth++)
        return 1;
    const uint64_t now = pf::ticksUs();
    return now < 2 ? 2 : now;
}

void partEnd(uint64_t token, Part part, uint32_t bytes)
{
    if (!token || !g_carRead)
        return;
    --s_depth;
    if (token == 1 || part == PartNone)
        return;
    const uint32_t us = uint32_t(pf::ticksUs() - token);
    switch (part)
    {
    case PartCopy: ++s_stats.copies; s_stats.copyBytes += bytes; s_stats.copyUs += us; break;
    case PartAlloc: ++s_stats.allocs; s_stats.allocBytes += bytes; s_stats.allocUs += us; break;
    case PartFree: ++s_stats.frees; s_stats.freeUs += us; break;
    case PartBuffer: ++s_stats.buffers; s_stats.bufferBytes += bytes; s_stats.bufferUs += us; break;
    case PartOpen: ++s_stats.opens; s_stats.openUs += us; break;
    default: break;
    }
}

void end()
{
    end(false);
}

void end(bool keep)
{
    if (s_taking && !keep)
    {
        s_stats.us += s_ahead->us();
        s_stats.queued += s_ahead->queued();
        if (s_ahead->us() > s_stats.max)
            s_stats.max = s_ahead->us();
        drop();
    }
    if (g_carRead)
    {
        ++s_stats.ends;
        s_stats.endsUs += uint32_t(pf::ticksUs() - s_began);
    }
    else if (s_car)
    {
        ++s_stats.starts;
        s_stats.startUs += uint32_t(pf::ticksUs() - s_began);
    }
    finishFill();
    g_carRead = s_vinyls = s_taking = s_car = false;
    s_depth = 0;
}

uint32_t parts(uint32_t* bytes, int* kind)
{
    const uint32_t read = firstRead();
    if (!read || rc::ld32(read + 0x70) != 2 || rc::ld32(read + 0x74) || rc::ld32(read + 0x50) != rc::ld32(read + 0x4c)
        || rc::ld32(read + 0x5c) != MergedEnd || !carFile(read) || rc::ld32(ReadQueueHeld)
        || (rc::ld8(ReadQueueSync) && (rc::ld32(ReadQueueWait) || rc::ld32(ReadQueueNote))))
        return 0;
    if (!ug2::native::merged::native())
        return 0;
    const uint32_t merged = rc::ld32(read + 0x60), count = rc::ld32(merged + 0x10);
    const uint32_t done = sameMerged(merged) ? s_earlyCount : 0;
    if (x86::sreg32(count) <= 1 || count > 4096 || done >= count)
        return 0;
    *bytes = rc::ld32(rc::ld32(merged + 0x14 + 4 * done) + 0x4c);
    *kind = kindOf(read);
    return count - done;
}

bool endPart(win32::WinApplication* app, x86::CPU& cpu)
{
    uint32_t bytes;
    int kind;
    const uint32_t count = parts(&bytes, &kind);
    if (count <= 1)
        return false;
    follow();
    const uint32_t read = firstRead(), merged = rc::ld32(read + 0x60);
    if (s_ahead && (s_ahead->read || s_ahead->merged == merged) && !work::ended(s_ahead))
        return false;
    if (!sameMerged(merged))
    {
        const uint32_t last = lastRead(merged);
        s_earlyMerged = merged;
        s_earlyCount = s_earlyBytes = 0;
        s_earlyLast[0] = rc::ld32(merged + 0x10);
        s_earlyLast[1] = last;
        s_earlyLast[2] = rc::ld32(last + 8);
        s_earlyLast[3] = rc::ld32(last + 0x4c);
    }
    begin(true);
    s_endedKind = -1;
    // As 0x57E800 before the read's callback: off the reads under way.
    const uint32_t next = rc::ld32(read), prev = rc::ld32(read + 4);
    rc::st32(prev, next);
    rc::st32(next + 4, prev);
    rc::st32(UnderWay, rc::ld32(UnderWay) - 1);
    const bool ok = ug2::native::merged::endOne(app, cpu, merged, s_earlyCount);
    const uint32_t first = rc::ld32(First);
    rc::st32(read, first);
    rc::st32(read + 4, First);
    rc::st32(first + 4, read);
    rc::st32(First, read);
    rc::st32(UnderWay, rc::ld32(UnderWay) + 1);
    end(true);
    if (!ok)
        return false;
    ++s_earlyCount;
    s_earlyBytes += bytes;
    ++s_stats.earlyParts;
    return true;
}

namespace
{

// 0x48CF90's allocation for a block taken: the pool's 0xAA fill (0x43FC80, [pool+0x38]) off under its lock; the rest
// filled here, the block's part by the take (docs section 27).
const uint32_t PoolHooks = 0x0082802c, Pools = 0x00828154, PoolsMade = 0x00828510;
const uint32_t HeapChecks = 0x008284fc, PoolLock = 0x006f55dd, PoolUnlock = 0x006f55e8;
const uint8_t Poison = 0x5c;            // check: what a fill left out could have held

struct Fill
{
    uint32_t pool, from, size;          // the source block, the bytes it unpacks to
    uint8_t was;                        // [pool+0x38]
    bool armed, pending, checked;       // pending: [to, to + size) not filled yet
    uint32_t to, start, length;         // the allocation's fill: [start, start + length)
    std::vector<uint8_t> theirs, ours;  // check: the game's fill, then the take's result
};
Fill s_fill;
bool s_recheck;                         // the game unpacks this block as well
Section* s_section;                     // the innermost 0x48CF90 under way

bool fillSkipOn()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_fill_skip", true);
    return s_on;
}

bool fillCheck()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_fill_check", false);
    return s_on;
}

void fillAa(uint32_t from, uint64_t to)
{
    if (to > from)
        memset(win32::g_guestBase + from, 0xaa, size_t(to - from));
}

void finishFill()
{
    if (!s_fill.pending)
        return;
    s_fill.pending = false;
    fillAa(s_fill.to, uint64_t(s_fill.to) + s_fill.size);
}

// Equal: compared 64 bytes at a time.
bool same(const uint8_t* a, const uint8_t* b, uint32_t n)
{
    uint32_t i = 0;
#ifdef __ARM_NEON
    for (; n - i >= 64; i += 64)
    {
        const uint8x16_t d0 = veorq_u8(vld1q_u8(a + i), vld1q_u8(b + i)), d1 = veorq_u8(vld1q_u8(a + i + 16), vld1q_u8(b + i + 16));
        const uint8x16_t d2 = veorq_u8(vld1q_u8(a + i + 32), vld1q_u8(b + i + 32)), d3 = veorq_u8(vld1q_u8(a + i + 48), vld1q_u8(b + i + 48));
        const uint32x4_t d = vreinterpretq_u32_u8(vorrq_u8(vorrq_u8(d0, d1), vorrq_u8(d2, d3)));
        const uint32x2_t r = vorr_u32(vget_low_u32(d), vget_high_u32(d));
        if (vget_lane_u32(r, 0) | vget_lane_u32(r, 1))
            return false;
    }
#endif
    return !memcmp(a + i, b + i, n - i);
}

// The block made ahead that the game would make here.
Block* match(uint32_t block, uint32_t to, bool& counted)
{
    const uint8_t* const at = win32::g_guestBase + block;
    const uint32_t magic = word(at);
    counted = magic == Jdlz || magic == Huff || magic == Comp;
    if (!counted || !s_taking || (magic == Huff && rc::ld32(HuffShift)))
        return nullptr;
    for (Block& b : s_ahead->blocks)
    {
        if (!b.ok || b.used || b.magic != magic || uint64_t(block) + b.compare > MemTop || !same(at, b.packed.get(), b.compare))
            continue;
        if (uint64_t(to) + b.size > MemTop || ::native::overlaps(to, b.size, block, b.compare))
            return nullptr;
        return &b;
    }
    return nullptr;
}

}

Section::Section(const x86::CPU& cpu)
    : record(rc::ld32(cpu.esp + 4)), pack(rc::ld32(rc::ld32(cpu.esp + 12) + 0xc)), allocs(0), outer(s_section)
{
    s_section = this;
}

Section::~Section()
{
    s_section = outer;
}

// 0x48CF90's allocation at 0x48D077: registers and size checked (docs 27).
bool allocating(win32::WinApplication* app, x86::CPU& cpu)
{
    finishFill();
    Section* const s = s_section;
    if (!s || s->allocs++ || !s_taking || checking() || !fillSkipOn())
        return false;
    const uint32_t size = rc::ld32(cpu.esp + 4), flags = rc::ld32(cpu.esp + 8), align = rc::ld32(cpu.edi);
    if (cpu.esi != s->record || cpu.edi != s->pack || cpu.ebx != size || size != rc::ld32(s->record + 0xc) + align || cpu.ebp != ((rc::ld32(s->record + 0x14) + align - 1) & ~(align - 1))
        || (flags & ~7u) != 0x2000)
        return false;
    const uint32_t kind = flags & 7, from = cpu.ebp, pool = rc::ld32(Pools + 4 * kind);
    if (rc::ld32(PoolHooks + 4 * kind) || !rc::ld32(PoolsMade) || rc::ld32(HeapChecks) || from < 0x10000 || from > MemTop - 16
        || pool < 0x10000 || !rc::ld8(pool + 0x38))
        return false;
    const Block* found = nullptr;
    for (const Block& b : s_ahead->blocks)
        if (!found && b.ok && !b.used && !memcmp(win32::g_guestBase + from, b.packed.get(), 16))
            found = &b;
    if (!found)
        return false;
    s_fill.pool = pool;
    s_fill.from = from;
    s_fill.size = found->size;
    s_fill.was = rc::ld8(pool + 0x38);
    s_fill.armed = true;
    s_fill.checked = fillCheck();
    call(app, cpu, PoolLock, pool + 0x3c, {});
    if (!s_fill.checked)
        rc::st8(pool + 0x38, 0);
    return true;
}

void allocated(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!s_fill.armed)
        return;
    s_fill.armed = false;
    const uint32_t p = cpu.eax;
    rc::st8(s_fill.pool + 0x38, s_fill.was);
    call(app, cpu, PoolUnlock, s_fill.pool + 0x3c, {});
    if (!p)
        return;
    const uint32_t record = p - 0x14, start = record - rc::ld16(record + 0xa), length = rc::ld32(record + 0xc);
    const uint32_t align = rc::ld32(cpu.edi), to = ((align - 1) + p) & ~(align - 1);
    const uint64_t end = uint64_t(start) + length, head = uint64_t(record) + 0x14;
    const bool covered = start >= 0x10000 && start <= record && end <= MemTop && to >= head && uint64_t(to) + s_fill.size <= end;
    uint8_t* const g = win32::g_guestBase;
    if (s_fill.checked)
    {
        if (!covered)
            return;
        s_fill.theirs.assign(g + start, g + end);
        bool aa = true;
        for (uint64_t a = start; a < end; ++a)
            aa &= (a >= record && a < head) || g[a] == 0xaa;
        if (!aa)
            pf::logError("[roam] fill check: the game's fill of %u bytes is not where it was worked out", length);
        memset(g + start, Poison, record - start);
        memset(g + head, Poison, size_t(end - head));
    }
    if (!covered)
    {
        fillAa(start, record);
        fillAa(uint32_t(head), end);
        return;
    }
    fillAa(start, record);
    fillAa(uint32_t(head), to);
    fillAa(to + s_fill.size, end);
    s_fill.to = to;
    s_fill.start = start;
    s_fill.length = length;
    s_fill.pending = true;
    ++s_stats.fillSkips;
    s_stats.fillSkipBytes += s_fill.size;
    if (!s_fill.checked)
        return;
    bool same = true;
    for (uint64_t a = start; a < end; ++a)
        same &= (a >= to && a < uint64_t(to) + s_fill.size) || g[a] == s_fill.theirs[size_t(a - start)];
    (same ? pf::logInfo : pf::logError)("[roam] fill check: %u bytes filled around %u left out %s", length - s_fill.size, s_fill.size,
                                        same ? "are the game's" : "differ from the game's");
}

bool take(uint32_t block, uint32_t to, uint32_t& size)
{
    const bool mine = s_fill.pending && block == s_fill.from && to == s_fill.to;
    if (!mine)
        finishFill();
    s_recheck = false;
    bool counted = false;
    Block* const b = block && to ? match(block, to, counted) : nullptr;
    if (!b)
    {
        s_stats.misses += counted;
        finishFill();
        return false;
    }
    b->used = true;
    size = b->size;
    ++s_stats.hits;
    s_stats.hitBytes += b->size;
    s_checked = b;
    if (checking())
    {
        finishFill();
        s_recheck = true;
        return true;
    }
    memcpy(win32::g_guestBase + to, b->bytes.get(), b->size);
    if (!mine)
        return true;
    if (b->size < s_fill.size)
        fillAa(to + b->size, uint64_t(to) + s_fill.size);
    s_fill.pending = false;
    if (s_fill.checked)
    {
        uint8_t* const at = win32::g_guestBase + s_fill.start;
        s_fill.ours.assign(at, at + s_fill.length);
        memcpy(at, s_fill.theirs.data(), s_fill.length);
        s_recheck = true;
    }
    return true;
}

bool recheck()
{
    return s_recheck;
}

void check(uint32_t to, uint32_t result)
{
    s_recheck = false;
    if (!s_fill.ours.empty())
    {
        const bool same = result == s_checked->size && !memcmp(win32::g_guestBase + s_fill.start, s_fill.ours.data(), s_fill.length);
        (same ? pf::logInfo : pf::logError)("[roam] fill check: %u bytes with the fill left out %s", s_fill.length,
                                            same ? "are the game's" : "differ from the game's");
        s_fill.ours.clear();
        s_fill.theirs.clear();
    }
    const bool same = result == s_checked->size && !memcmp(win32::g_guestBase + to, s_checked->bytes.get(), s_checked->size);
    (same ? pf::logInfo : pf::logError)("[roam] unpack check: %u bytes (%c%c%c%c) %s", s_checked->size, s_checked->magic & 0xff,
                                        s_checked->magic >> 8 & 0xff, s_checked->magic >> 16 & 0xff, s_checked->magic >> 24,
                                        same ? "are the game's" : "differ from the game's");
}

// The record's list and the texture object, as the game makes them.
static uint32_t create(win32::WinApplication* app, x86::CPU& cpu, uint32_t info, int w, int h, int levels)
{
    const uint32_t record = rc::ld32(info), device = rc::ld32(0x870974);
    rc::st8(info + 0x4a, 0x20);
    call(app, cpu, rc::ld32(rc::ld32(device) + 0x5c), 0,
         { device, uint32_t(w), uint32_t(h), uint32_t(levels), 0, 0x15, 1, record + 0x18, 0 });
    if (!rc::ld32(record + 0x18))
        return 0;
    const uint32_t tail = rc::ld32(0x872b50);
    rc::st32(0x864f50, rc::ld32(0x864f50) + 1);
    rc::st32(tail, record);
    rc::st32(0x872b50, record);
    rc::st32(record + 4, tail);
    rc::st32(record, 0x872b4c);
    return rc::ld32(record + 0x18);
}

bool texture(win32::WinApplication* app, x86::CPU& cpu, void (*guest)(win32::WinApplication*, x86::CPU&))
{
    const uint32_t info = cpu.ecx, record = rc::ld32(info), from = rc::ld32(info + 0x70), palette = rc::ld32(info + 0x74);
    if (!s_vinyls || !coloursOn() || rc::ld32(record + 0x14) != 0x29)
        return false;
    const int w = x86::sreg16(rc::ld16(info + 0x44)), h = x86::sreg16(rc::ld16(info + 0x46));
    const int levels = int8_t(rc::ld8(info + 0x4e));
    const uint32_t size = rc::ld32(info + 0x40), skip = rc::ld32(0x870794);
    if (s_colours.size() >= MaxPending || rc::ld32(record + 0x18) || !from || !palette || rc::ld8(0x87079c) || skip ||
        w <= 0 || h <= 0 || w > 1024 || h > 1024 || levels < 1 || levels > 11 || size != uint32_t(w * h))
    {
        ++s_stats.notColoured;
        return false;
    }
    std::unique_ptr<Colours> c(new Colours());
    uint32_t total = 0;
    for (int l = 0; l < levels; ++l)
    {
        const uint32_t n = uint32_t(w >> l) * uint32_t(h >> l);
        if (!n || n * 4 != (size * 4) >> (2 * l))
            return false;
        c->counts.push_back(n);
        total += n;
    }
    c->indices.reset(new (std::nothrow) uint8_t[total]);
    if (!c->indices)
        return false;

    memcpy(c->indices.get(), win32::g_guestBase + from, total);
    memcpy(c->palette, win32::g_guestBase + palette, sizeof(c->palette));
    if (checking())
    {
        guest(app, cpu);
        c->own.reset(new uint32_t[total]);
        uint32_t* to = c->own.get();
        for (uint32_t n : c->counts)
        {
            c->to.push_back(to);
            to += n;
        }
        c->texture = rc::ld32(record + 0x18);
    }
    else
    {
        cpu.esp += 4;
        c->texture = create(app, cpu, info, w, h, levels);
        for (int l = 0; l < levels && c->texture; ++l)
        {
            bridge::Held* h1 = bridge::holdPixels(c->texture, true, c->counts[l] * 4, uint32_t(l));
            if (!h1)
                break;
            c->levels.push_back(h1);
            c->to.push_back(static_cast<uint32_t*>(bridge::heldPixels(h1)));
        }
    }
    if (!c->texture)
        return true;
    work::post(c.get());
    s_colours.push_back(c.release());
    return true;
}

void timed(uint32_t magic, uint32_t size, uint64_t us, bool taken)
{
    if (taken)
    {
        s_stats.hitUs += uint32_t(us);
        return;
    }
    const bool j = magic == Jdlz;
    (j ? s_stats.jdlzUs : s_stats.otherUs) += uint32_t(us);
    (j ? s_stats.jdlzBytes : s_stats.otherBytes) += size;
    ++(j ? s_stats.jdlz : s_stats.other);
}

void timedTexture(bool indexed, uint64_t us)
{
    (indexed ? s_stats.indexedUs : s_stats.textureUs) += uint32_t(us);
    ++(indexed ? s_stats.indexed : s_stats.textures);
}

bool pending() { return !s_colours.empty(); }

void publish(bool wait)
{
    for (int n = 0; !s_colours.empty() && (wait || (n < 2 && work::ended(s_colours.front()))); ++n)
    {
        Colours* c = s_colours.front();
        if (const uint32_t us = wait ? work::wait(c) : 0)
        {
            ++s_stats.waits;
            s_stats.waitUs += us;
        }
        s_colours.erase(s_colours.begin());
        const uint64_t start = pf::ticksUs();
        if (checking())
            checkLevels(*c);
        for (bridge::Held* h : c->levels)
            bridge::releaseHeld(h, true);
        s_stats.publishUs += uint32_t(pf::ticksUs() - start);
        ++s_stats.coloured;
        s_stats.colourUs += c->us();
        s_stats.colourQueued += c->queued();
        delete c;
    }
    follow();
    // A paint inside the read's end (0x633C10) gets here: the blocks it takes stay until end().
    if (s_ahead && !s_taking && !s_ahead->read && work::ended(s_ahead))
        drop();
}

}}

extern "C"
{

void roam_vita_unpack_publish(int wait)
{
    roam::unpack::publish(wait != 0);
}

int roam_vita_unpacking(void)
{
    return roam::unpack::pending();
}

uint32_t roam_vita_read_next(int* kind)
{
    const uint32_t read = roam::unpack::firstRead();
    if (!read || rc::ld32(read + 0x70) != 2 || !roam::unpack::carFile(read))
        return 0;
    *kind = roam::unpack::kindOf(read);
    return roam::unpack::bytesLeft(read);
}

uint32_t roam_vita_read_parts(uint32_t* bytes, int* kind)
{
    return roam::unpack::parts(bytes, kind);
}

int roam_vita_read_ended(uint32_t* bytes)
{
    const int kind = roam::unpack::s_endedKind;
    *bytes = roam::unpack::s_endedBytes;
    roam::unpack::s_endedKind = -1;
    return kind;
}

void roam_vita_unpack_stats(RoamUnpackStats* out)
{
    *out = roam::unpack::s_stats;
}

void roam_vita_unpack_job(RoamJob* now, RoamJob* last)
{
    using namespace roam::unpack;
    roam::work::state(s_ahead, now);
    if (s_ahead)
        now->read = s_ahead->node;
    *last = s_last;
}

void roam_vita_colours_job(RoamJob* first)
{
    using namespace roam::unpack;
    roam::work::state(s_colours.empty() ? nullptr : s_colours.front(), first);
}

int roam_vita_read_list(RoamReadNode* out, int max)
{
    using namespace roam::unpack;
    int n = 0;
    for (const uint32_t head : { First, Waiting })
    {
        uint32_t read = rc::ld32(head);
        for (int i = 0; read && read != head && i < 32 && n < max; ++i, read = rc::ld32(read))
        {
            const char* name = reinterpret_cast<const char*>(win32::g_guestBase + read + 0xc);
            RoamReadNode& r = out[n++];
            r.node = read;
            r.size = rc::ld32(read + 0x4c);
            r.name = roam::unpack::nameHash(name);
            r.car = carFile(read);
            r.kind = int8_t(kindOf(read));
            r.state = int8_t(rc::ld32(read + 0x70));
            r.waiting = head == Waiting;
        }
    }
    return n;
}

int roam_vita_device_reads(RoamDeviceRead* out, int max)
{
    return roam::unpack::deviceReads(out, max);
}

}
