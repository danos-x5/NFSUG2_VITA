// Online free roam: a car read's texture made where 0x5CE170 makes it, its levels' copies and unlocks done later in
// the lane, before anything uses them (docs section 29).
#include "cartex.h"
#include "roam_host_vita.h"

#include <lib/guest.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/sync.h>
#include <recomp.h>

#include <cstring>
#include <strings.h>
#include <deque>
#include <vector>

namespace roam { namespace cartex
{

namespace
{

const uint32_t Device = 0x00870974, NoTextures = 0x0087079c, SkipLevels = 0x00870794;
const uint32_t Made = 0x00864f50, Tail = 0x00872b50, Head = 0x00872b4c;
const uint32_t Paletted = 0x29;
const size_t MaxQueued = 64;
// What 0x494C10's end resolves: solid packs' textures (0x4939B0), and texture references (0x5C0DC0, 0x51BF70).
const uint32_t Solids = 0x00830d1c, References = 0x00830d08, FrontEnd = 0x00863768;
const uint32_t MaxWalk = 100000;

uint32_t guestCall(win32::WinApplication* app, x86::CPU& cpu, uint32_t fn, std::initializer_list<uint32_t> args)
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
    native::callGuest(app, cpu, fn);
    const uint32_t r = cpu.eax;
    cpu = save;
    return r;
}

struct Entry
{
    uint32_t info, record, texture, image, size, at, total, serial;
    int levels, next;
    uint32_t bits, done;                                // the level locked at, and its bytes copied
    bool locked;
    std::vector<uint8_t> theirs;                        // check: the bytes when made
};

std::deque<Entry> s_queue;
bool s_lane;                                            // in a read service call for free roam's car loads
uint32_t s_serial;
Stats s_stats;
Section* s_section;
int s_thread = -1;                                      // the game thread, which queues and writes
uint32_t s_load;                                        // car loads begun
struct Solid { uint32_t pack, load; };
std::vector<Solid> s_solids;                            // made by car reads

bool on()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_texture_split", true);
    return s_on;
}

bool checking()
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_texture_check", false);
    return s_on;
}

uint32_t levelBytes(uint32_t size, int level)
{
    return uint32_t(x86::sreg32(size) >> (2 * level));
}

bool powerOfTwo(int v)
{
    return v > 0 && !(v & (v - 1));
}

int chain(int w, int h)
{
    int n = 1;
    for (int m = w > h ? w : h; m > 1; m >>= 1)
        ++n;
    return n;
}

// One of the pack's texture records, as 0x494A50 walks them.
bool inPack(uint32_t pack, uint32_t info)
{
    const uint32_t owner = rc::ld32(pack + 0x70), count = rc::ld32(pack + 0x74);
    const uint32_t table = owner >= 0x10000 ? rc::ld32(owner + 0x74) : 0;
    for (uint32_t i = 0; table >= 0x10000 && i < count && i < 65536; ++i)
        if (rc::ld32(table + 8 * i + 4) == info)
            return true;
    return false;
}

// Made by this load's reads: drawn only with its car.
bool thisLoad(uint32_t pack)
{
    for (const Solid& s : s_solids)
        if (s.pack == pack)
            return s.load == s_load;
    return false;
}

// A queued texture made in this section.
bool queuedSince(uint32_t info, uint32_t serial)
{
    for (const Entry& e : s_queue)
        if (e.serial > serial && e.info == info)
            return true;
    return false;
}

// List entries' textures (at +at): one queued since serial.
bool referred(uint32_t list, uint32_t at, uint32_t serial)
{
    uint32_t n = 0;
    for (uint32_t e = rc::ld32(list); e != list && e >= 0x10000 && n < MaxWalk; e = rc::ld32(e), ++n)
        if (queuedSince(rc::ld32(e + at), serial))
            return true;
    return false;
}

// A CARS\{type}\... file of a type only our loads want.
bool ourType(uint32_t owner)
{
    char name[72];
    size_t n = 0;
    for (; owner >= 0x10000 && n + 1 < sizeof name && rc::ld8(owner + 8 + uint32_t(n)); ++n)
        name[n] = char(rc::ld8(owner + 8 + uint32_t(n)));
    name[n] = 0;
    if (strncasecmp(name, "CARS\\", 5))
        return false;
    char* const end = strchr(name + 5, '\\');
    if (!end || end == name + 5)
        return false;
    *end = 0;
    return roam_game_section_ours(name + 5) != 0;
}

// 0x5CE170's rep movsd and rep movsb.
void copy(uint32_t to, uint32_t from, uint32_t bytes)
{
    const uint32_t words = bytes >> 2, rest = bytes & 3;
    if (!rc::repMove(false, to, from, words, 4))
        for (uint32_t n = 0; n < words; ++n)
            rc::st32(to + 4 * n, rc::ld32(from + 4 * n));
    to += 4 * words;
    from += 4 * words;
    if (!rc::repMove(false, to, from, rest, 1))
        for (uint32_t n = 0; n < rest; ++n)
            rc::st8(to + n, rc::ld8(from + n));
}

}

Env g_env = { &guestCall, nullptr };
bool g_pending;
bool g_atOnce;

Read::Read(bool lane)
    : outer(s_lane)
{
    s_lane = lane;
}

Read::~Read()
{
    s_lane = outer;
}

bool create(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!on() || g_atOnce || !s_lane)
        return false;
    const Section* const s = s_section;
    const uint32_t info = cpu.ecx;
    if (!s || !s->own || cpu.edi != s->pack || cpu.ebx != s->data || info < 0x10000 || !inPack(s->pack, info))
        return false;
    const uint32_t record = rc::ld32(info), image = rc::ld32(info + 0x70), size = rc::ld32(info + 0x40);
    if (image != rc::ld32(info + 0x30) - cpu.esi + cpu.ebx)
        return false;
    if (record < 0x10000 || rc::ld32(record + 0x14) == Paletted || rc::ld32(record + 0x18) || !image || rc::ld8(NoTextures)
        || rc::ld32(SkipLevels))
        return false;
    const int w = x86::sreg16(rc::ld16(info + 0x44)), h = x86::sreg16(rc::ld16(info + 0x46));
    const int levels = int8_t(rc::ld8(info + 0x4e));
    if (!powerOfTwo(w) || !powerOfTwo(h) || levels < 1 || levels > chain(w, h) || x86::sreg32(size) <= 0)
        return false;
    if (s_queue.size() >= MaxQueued)
    {
        ++s_stats.refused;
        return false;
    }
    uint64_t total = 0;
    for (int l = 0; l < levels; ++l)
        total += levelBytes(size, l);
    if (image + total > 0x100000000ull)
        return false;

    cpu.esp += 4;
    const uint32_t device = rc::ld32(Device);
    g_env.call(app, cpu, rc::ld32(rc::ld32(device) + 0x5c),
               { device, uint32_t(w), uint32_t(h), uint32_t(levels), 0, rc::ld32(record + 0x14), 1, record + 0x18, 0 });
    const uint32_t texture = rc::ld32(record + 0x18);
    if (!texture)
        return true;
    const uint32_t tail = rc::ld32(Tail);
    rc::st32(Made, rc::ld32(Made) + 1);
    rc::st32(tail, record);
    rc::st32(Tail, record);
    rc::st32(record + 4, tail);
    rc::st32(record, Head);

    Entry e{ info, record, texture, image, size, image, uint32_t(total), ++s_serial, levels, 0, 0, 0, false, {} };
    if (checking())
        e.theirs.assign(win32::g_guestBase + image, win32::g_guestBase + image + total);
    s_queue.push_back(std::move(e));
    s_thread = pf::Thread::currentId();
    g_pending = true;
    ++s_stats.textures;
    return true;
}

Section::Section(const x86::CPU& cpu, bool car)
    : data(rc::ld32(cpu.esp + 4)), pack(0), serial(s_serial), own(false), outer(s_section)
{
    const uint32_t owner = rc::ld32(cpu.esp + 12), at = owner >= 0x10000 ? rc::ld32(owner + 0xbc) : 0;
    pack = at >= 0x10000 ? rc::ld32(at + 0x70) : 0;
    s_section = this;
    if (!car || !on())
        return;
    if (s_lane && !g_atOnce)
    {
        own = ourType(owner);
        s_stats.others += !own;
    }
    uint32_t n = 0;
    for (uint32_t p = rc::ld32(Solids); p != Solids && p >= 0x10000 && n < MaxWalk; p = rc::ld32(p), ++n)
    {
        solids.push_back(p);
        solids.push_back(rc::ld16(p + 0x7c));
    }
}

Section::~Section()
{
    s_section = outer;
}

void sectionEnd(win32::WinApplication* app, x86::CPU& cpu, const Section& section)
{
    if (s_serial == section.serial)
        return;
    bool used = referred(References, 0x14, section.serial) || referred(FrontEnd, 8, section.serial);
    for (size_t i = 0; !used && i < section.solids.size(); i += 2)
        used = rc::ld16(section.solids[i] + 0x7c) != section.solids[i + 1] && !thisLoad(section.solids[i]);
    if (used)
        flush(app, cpu, WhyReferred);
    else
        s_stats.own += s_serial - section.serial;
}

void load()
{
    ++s_load;
}

void solidMade(uint32_t pack)
{
    for (Solid& s : s_solids)
        if (s.pack == pack)
        {
            s.load = s_load;
            return;
        }
    s_solids.push_back({ pack, s_load });
}

void solidsGone(uint32_t from, uint32_t bytes)
{
    for (size_t i = 0; i < s_solids.size();)
        if (native::overlaps(from, bytes, s_solids[i].pack, 4))
        {
            s_solids[i] = s_solids.back();
            s_solids.pop_back();
        }
        else
            ++i;
}

uint32_t next()
{
    if (s_queue.empty())
        return 0;
    const Entry& e = s_queue.front();
    return levelBytes(e.size, e.next) - e.done;
}

uint32_t write(win32::WinApplication* app, x86::CPU& cpu, uint32_t most)
{
    if (s_queue.empty())
        return 0;
    Entry& e = s_queue.front();
    if (rc::ld32(e.record + 0x18) != e.texture || rc::ld32(e.info + 0x70) != e.image)
    {
        pf::logError("[roam] texture split: record 0x%08x lost its texture before %d of its %d levels were written",
                     unsigned(e.record), e.levels - e.next, e.levels);
        ++s_stats.lost;
        s_queue.pop_front();
        g_pending = !s_queue.empty();
        return 0;
    }
    const uint32_t level = uint32_t(e.next), bytes = levelBytes(e.size, e.next);
    if (g_env.batch)
        g_env.batch(true);
    if (!e.locked)
    {
        e.locked = true;
        const uint32_t rect = (cpu.esp - 64) & ~15u;
        rc::st32(rect + 4, 0);
        g_env.call(app, cpu, rc::ld32(rc::ld32(e.texture) + 0x4c), { e.texture, level, rect, 0, 0 });
        e.bits = rc::ld32(rect + 4);
        if (!e.bits)
        {
            pf::logError("[roam] texture split: level %u of record 0x%08x could not be locked", unsigned(level), unsigned(e.record));
            ++s_stats.lost;
        }
    }
    const uint32_t n = bytes - e.done < most || !e.bits ? bytes - e.done : most;
    if (checking() && n)
    {
        const bool same = !memcmp(win32::g_guestBase + e.at, e.theirs.data() + (e.at - e.image), n);
        ++(same ? s_stats.checked : s_stats.differ);
        if (!same)
            pf::logError("[roam] texture check: level %u of record 0x%08x: %u bytes differ from when it was made",
                         unsigned(level), unsigned(e.record), unsigned(n));
    }
    if (e.bits)
        copy(e.bits + e.done, e.at, n);
    e.at += n;
    e.done += n;
    s_stats.levelBytes += n;
    if (e.done == bytes)
    {
        g_env.call(app, cpu, rc::ld32(rc::ld32(e.texture) + 0x50), { e.texture, level });
        e.bits = e.done = 0;
        e.locked = false;
        ++s_stats.levels;
        if (++e.next == e.levels)
            s_queue.pop_front();
    }
    if (g_env.batch)
        g_env.batch(false);
    g_pending = !s_queue.empty();
    return n;
}

void flush(win32::WinApplication* app, x86::CPU& cpu, Why why)
{
    if (s_queue.empty() || pf::Thread::currentId() != s_thread)
        return;
    ++s_stats.flushed[why];
    while (!s_queue.empty())
    {
        const uint32_t level = s_stats.levels;
        write(app, cpu, 0xffffffffu);
        s_stats.flushedLevels += s_stats.levels - level;
    }
}

void creating(win32::WinApplication* app, x86::CPU& cpu, uint32_t info)
{
    const uint32_t record = info >= 0x10000 ? rc::ld32(info) : 0;
    for (const Entry& e : s_queue)
        if (e.info == info || e.record == record)
        {
            flush(app, cpu, WhyAgain);
            return;
        }
}

void freeing(win32::WinApplication* app, x86::CPU& cpu, uint32_t p)
{
    if (!p || pf::Thread::currentId() != s_thread)
        return;
    const uint32_t head = p - 0x14;
    const uint32_t start = p >= 0x10014 ? head - rc::ld16(head + 0xa) : 0, length = p >= 0x10014 ? rc::ld32(head + 0xc) : 0;
    const bool known = p >= 0x10014 && start >= 0x10000 && start <= head && uint64_t(start) + length >= p;
    for (const Entry& e : s_queue)
        if (!known || native::overlaps(start, length, e.image, e.total))
        {
            flush(app, cpu, WhyFree);
            return;
        }
}

const Stats& stats()
{
    return s_stats;
}

}}

extern "C"
{

void roam_vita_levels_load(void)
{
    roam::cartex::load();
}

int roam_vita_levels_next(uint32_t* bytes)
{
    *bytes = roam::cartex::next();
    return roam::cartex::g_pending;
}

void roam_vita_levels_log(void)
{
    using namespace roam::cartex;
    static Stats last;
    const Stats& s = stats();
    const uint32_t f = s.flushed[WhyUnload] - last.flushed[WhyUnload], fr = s.flushed[WhyFree] - last.flushed[WhyFree];
    const uint32_t fa = s.flushed[WhyAgain] - last.flushed[WhyAgain], fd = s.flushed[WhyReferred] - last.flushed[WhyReferred];
    const uint32_t fw = s.flushed[WhyWorld] - last.flushed[WhyWorld];
    if (s.textures != last.textures || s.levels != last.levels || s.others != last.others)
        pf::logInfo("[roam]   cars: textures' levels written later: %u textures, %u levels (%u KB); all at once: %u levels, "
                    "%u times (unload %u, free %u, made again %u, used elsewhere %u, world %u); %u used by their own car only; "
                    "%u lost, %u not queued; check: %u levels the same, %u differ; %u sections in our reads not ours alone (the game's)",
                    s.textures - last.textures, s.levels - last.levels, (s.levelBytes - last.levelBytes) / 1024u,
                    s.flushedLevels - last.flushedLevels, f + fr + fa + fd + fw, f, fr, fa, fd, fw, s.own - last.own, s.lost - last.lost,
                    s.refused - last.refused, s.checked - last.checked, s.differ - last.differ, s.others - last.others);
    last = s;
}

}
