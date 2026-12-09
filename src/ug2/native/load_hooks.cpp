// Wrappers of the decompression dispatcher 0x574670, texture creation 0x5ce170, the allocator (timed) and the unloads
// that must not overtake a draw flush.

#include "../../roam/carunpack.h"
#include "../../roam/cartex.h"
#include "../../roam/game.h"
#include "../../dev/cartime.h"
#include <hitch.h>
#include <native/common.h>
#include <native/flush_context.h>
#include <native/pack_index.h>
#include <textures.h>

#include <platform/config.h>
#include <platform/switches.h>
#include <platform/gxm.h>
#include <platform/perf.h>
#include <platform/texmem.h>
#include <platform/time.h>
#include <recomp.h>

#ifdef DEV_SETTINGS
extern "C" int roam_game_loading_slot(void);
#endif
#if defined(DEV_TOOLS) && defined(DEV_SETTINGS)
extern "C" int roam_purge_counting;
extern "C" uint32_t roam_purge_parts[4];
#define PURGE_PART(i) do { if (roam_purge_counting) [[unlikely]] ++roam_purge_parts[i]; } while (0)
#else
#define PURGE_PART(i) do { } while (0)
#endif

namespace ug2 {

void sub_574670_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5ce170_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_440820_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_440540_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_48cf90_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_494140_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_494c10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_57e730_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_577b10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_493f20_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_494dd0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_494b10_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4933f0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_48d630_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_493560_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_48d910_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_493ea0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_48de90_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

// Queued car texture levels are written before any unload.
void unloading(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    if (roam::cartex::g_pending) [[unlikely]]
        roam::cartex::flush(app, cpu, roam::cartex::WhyUnload);
#else
    RC_USE(app);
    RC_USE(cpu);
#endif
}

#ifdef DEV_SETTINGS
[[maybe_unused]] const bool s_cartex = [] {
    roam::cartex::g_env.batch = [](bool begin) {
        static const bool batch = NFSU_DEV_BOOL("texture_batch", true);
        if (batch && begin)
            pf::gxm::Device::get().beginUploads();
        else if (batch)
            pf::gxm::Device::get().endUploads();
    };
    return true;
}();
#endif

}

// Decompression dispatcher (cdecl; source, destination): COMP, HUFF, RAWW, JDLZ.
void sub_574670(win32::WinApplication* app, x86::CPU& cpu)
{
#ifdef DEV_SETTINGS
    if (roam::unpack::g_carRead) [[unlikely]]
    {
        const x86::reg32 block = argument(cpu, 0), to = argument(cpu, 1);
        const x86::reg32 magic = block ? rc::ld32(block) : 0, bytes = block ? rc::ld32(block + 8) : 0;
        const dev::CarTime t(0x574670);
        const uint64_t start = pf::ticksUs(), part = roam::unpack::partBegin();
        x86::reg32 size = 0;
        const bool taken = roam::unpack::take(block, to, size);
        if (taken && !roam::unpack::recheck())
        {
            cpu.eax = size;
            cpu.esp += 4;
        }
        else
        {
            sub_574670_guest(app, cpu);
            if (taken)
                roam::unpack::check(to, cpu.eax);
        }
        roam::unpack::partEnd(part, roam::unpack::PartNone, 0);
        roam::unpack::timed(magic, bytes, pf::ticksUs() - start, taken);
        return;
    }
#endif
    hitch::timed<pf::perf::EventJdlz>([&] { sub_574670_guest(app, cpu); });
}

// Texture creation of a texture record (thiscall).
void sub_5ce170(win32::WinApplication* app, x86::CPU& cpu)
{
    static const bool batch = NFSU_DEV_BOOL("texture_batch", true);
#ifdef DEV_SETTINGS
    if (roam::cartex::g_pending) [[unlikely]]
        roam::cartex::creating(app, cpu, cpu.ecx);
    const uint64_t start = roam::unpack::g_carRead ? pf::ticksUs() : 0, part = roam::unpack::partBegin();
    const bool indexed = start && rc::ld32(rc::ld32(cpu.ecx) + 0x14) == 0x29;
#endif
    const dev::CarTime t(0x5ce170);
#ifdef DEV_SETTINGS
    const int slot = roam::unpack::g_carRead || roam_car_step >= 0 ? roam_game_loading_slot() : -1;
    const pf::texmem::Scope owner(slot >= 0 ? pf::texmem::Tag{ pf::texmem::OwnerCar, int8_t(slot) }
                                            : pf::texmem::current());
#endif
    textures::creating();
    if (batch)
        pf::gxm::Device::get().beginUploads();
#ifdef DEV_SETTINGS
    if (indexed && roam::unpack::texture(app, cpu, &sub_5ce170_guest))
        ;
    else if (start && !indexed && roam::cartex::create(app, cpu))
        ;
    else
#endif
    hitch::timed<pf::perf::EventTextureCreates>([&] { sub_5ce170_guest(app, cpu); });
    if (batch)
        pf::gxm::Device::get().endUploads();
#ifdef DEV_SETTINGS
    roam::unpack::partEnd(part, roam::unpack::PartNone, 0);
    if (start)
        roam::unpack::timedTexture(indexed, pf::ticksUs() - start);
#endif
}

// The allocator's alloc and free, timed in a car read's end.
void sub_440820(win32::WinApplication* app, x86::CPU& cpu)
{
    PURGE_PART(1);
#ifdef DEV_SETTINGS
    if (roam::unpack::g_carRead) [[unlikely]]
    {
        const dev::CarTime t(0x440820);
        const x86::reg32 size = argument(cpu, 0);
        const uint64_t part = roam::unpack::partBegin();
        const bool unfilled = roam::unpack::allocating(app, cpu);
        sub_440820_guest(app, cpu);
        if (unfilled)
            roam::unpack::allocated(app, cpu);
        roam::unpack::partEnd(part, roam::unpack::PartAlloc, size);
        return;
    }
#endif
    sub_440820_guest(app, cpu);
}

void sub_440540(win32::WinApplication* app, x86::CPU& cpu)
{
    PURGE_PART(0);
#ifdef DEV_SETTINGS
    if (roam::cartex::g_pending) [[unlikely]]
        roam::cartex::freeing(app, cpu, argument(cpu, 0));
    if (roam::unpack::g_carRead) [[unlikely]]
    {
        const dev::CarTime t(0x440540);
        const uint64_t part = roam::unpack::partBegin();
        sub_440540_guest(app, cpu);
        roam::unpack::partEnd(part, roam::unpack::PartFree, 0);
        return;
    }
#endif
    const x86::reg32 block = argument(cpu, 0);
    sub_440540_guest(app, cpu);
    if (roam::game::extraHeld(block)) [[unlikely]]
        roam::game::extraFreed(app, cpu);
}

// Parts of a car read's end, timed by free_roam_car_timing.
void sub_48cf90(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x48cf90);
#ifdef DEV_SETTINGS
    const roam::unpack::Section section(cpu);
#endif
    sub_48cf90_guest(app, cpu);
}

void sub_494140(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x494140);
    sub_494140_guest(app, cpu);
}

void sub_494c10(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x494c10);
#ifdef DEV_SETTINGS
    const roam::cartex::Section section(cpu, roam::unpack::g_carRead);
    sub_494c10_guest(app, cpu);
    if (roam::cartex::g_pending)
        roam::cartex::sectionEnd(app, cpu, section);
#else
    sub_494c10_guest(app, cpu);
#endif
}

void sub_57e730(win32::WinApplication* app, x86::CPU& cpu)
{
    const dev::CarTime t(0x57e730);
    sub_57e730_guest(app, cpu);
}

// Chunk unload (cdecl; chunks, size).
void sub_577b10(win32::WinApplication* app, x86::CPU& cpu)
{
    unloading(app, cpu);
    const x86::reg32 from = argument(cpu, 0), size = argument(cpu, 1);
    flush::unloadNotice("chunks", from, size, 8);
    sub_577b10_guest(app, cpu);
    flush::unloadPoison(8, from, size);
}

// Solid unload (cdecl; chunk, pack): clears each solid's mesh.
void sub_493f20(win32::WinApplication* app, x86::CPU& cpu)
{
    unloading(app, cpu);
    const x86::reg32 chunk = argument(cpu, 0), size = rc::ld32(chunk + 4);
    PURGE_PART(3);
    flush::unloadNotice("solid", chunk, size + 8, 1);
    sub_493f20_guest(app, cpu);
    flush::unloadPoison(1, chunk + 8, size);
}

// Texture pack unload (cdecl; chunk).
void sub_494dd0(win32::WinApplication* app, x86::CPU& cpu)
{
    unloading(app, cpu);
    const x86::reg32 chunk = argument(cpu, 0), size = rc::ld32(chunk + 4);
    flush::unloadNotice("texture pack", chunk, size + 8, 2);
    sub_494dd0_guest(app, cpu);
    flush::unloadPoison(2, chunk + 8, size);
}

// Streamed texture unload (thiscall; pack offset, size): the pack's texture records with image or palette there.
void sub_494b10(win32::WinApplication* app, x86::CPU& cpu)
{
    unloading(app, cpu);
    const x86::reg32 pack = cpu.ecx, from = argument(cpu, 0), size = argument(cpu, 1);
    const x86::reg32 count = rc::ld32(pack + 0x74), owner = rc::ld32(pack + 0x70);
    const x86::reg32 table = owner >= 0x10000 ? rc::ld32(owner + 0x74) : 0;
    PURGE_PART(2);
    for (x86::reg32 i = 0; table >= 0x10000 && x86::sreg32(i) < x86::sreg32(count); ++i)
    {
        const x86::reg32 record = rc::ld32(table + 8 * i + 4);
        if (record == 0)
            continue;
        const bool image = rc::ld32(record + 0x38) != 0 && rc::ld32(record + 0x30) - from < size;
        const bool palette = rc::ld32(record + 0x3c) != 0 && rc::ld32(record + 0x34) - from < size;
        if (image || palette)
            flush::unloadNotice("streamed texture", record, 0x7c, 4, false);
    }
    flush::unloadSettle();
    sub_494b10_guest(app, cpu);
}


// Pack list changes, for the kept pack indexes (pack_index.h).

// Streaming pack load (thiscall; name, ...).
void sub_4933f0(win32::WinApplication* app, x86::CPU& cpu)
{
    packs::changed();
    sub_4933f0_guest(app, cpu);
    packs::changed();
}

// Streaming pack header read (cdecl; reader, 0, pack): its table.
void sub_48d630(win32::WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 pack = argument(cpu, 2);
    packs::loading(pack);
    sub_48d630_guest(app, cpu);
    packs::reloaded(pack);
}

// Streaming pack unload (thiscall; name, ...).
void sub_493560(win32::WinApplication* app, x86::CPU& cpu)
{
    packs::changed();
    sub_493560_guest(app, cpu);
    packs::changed();
}

// Solid pack load (cdecl; chunk): the pack added, or 0.
void sub_48d910(win32::WinApplication* app, x86::CPU& cpu)
{
    packs::changed();
    sub_48d910_guest(app, cpu);
    if (cpu.eax)
        packs::reloaded(cpu.eax);
    packs::changed();
#ifdef DEV_SETTINGS
    if (cpu.eax && roam::unpack::g_carRead)
        roam::cartex::solidMade(cpu.eax);
#endif
}

// Solid pack unload (cdecl; chunk).
void sub_493ea0(win32::WinApplication* app, x86::CPU& cpu)
{
    packs::changed();
#ifdef DEV_SETTINGS
    const x86::reg32 chunk = argument(cpu, 0);
    roam::cartex::solidsGone(chunk, rc::ld32(chunk + 4) + 8);
#endif
    sub_493ea0_guest(app, cpu);
    packs::changed();
}

// The lists' static packs (packs::Streaming.live, packs::Solid.live).
void sub_48de90(win32::WinApplication* app, x86::CPU& cpu)
{
    packs::changed();
    sub_48de90_guest(app, cpu);
    packs::changed();
}

}

}
