#ifndef ROAM_PAINTJOB_H_
#define ROAM_PAINTJOB_H_

// The game's arguments of a paint's loops as their native buffers: the guest's own pixels.

#include "paintpixels.h"
#include <lib/guest.h>
#include <recomp.h>

namespace roam { namespace paint
{

const uint32_t Marked = 0x008a1d18, MarkCounts = 0x008a1d1c, MarkPlaces = 0x008a05e8;
const int MaxPixels = 1024 * 1024;

inline const uint32_t* pixelsAt(uint32_t bits)
{
    return reinterpret_cast<const uint32_t*>(win32::g_guestBase + bits);
}

inline bool plain(uint32_t info)
{
    return info && rc::ld8(info + 0x4a) == 0x20;
}

inline uint32_t pixelCount(uint32_t info, uint32_t& width, uint32_t& height)
{
    const int w = x86::sreg16(rc::ld16(info + 0x44)), h = x86::sreg16(rc::ld16(info + 0x46));
    width = w > 0 && h > 0 && w <= MaxPixels && h <= MaxPixels / w ? uint32_t(w) : 0;
    height = width ? uint32_t(h) : 0;
    return width * height;
}

// A layer's textures and their locked bits: 0 the source, 1 the mask.
struct LayerPixels
{
    uint32_t info[2], bits[2];
};

// 0x611F10's argument; false: the game's loop does it (other formats, no marks yet, more of them than usual).
inline bool readSkin(uint32_t job, Skin& s, LayerPixels (&from)[MaxLayers])
{
    const uint32_t info = rc::ld32(job), count = rc::ld32(job + 0x1c4);
    const uint32_t pixels = plain(info) ? pixelCount(info, s.width, s.height) : 0;
    s.base = rc::ld32(job + 4);
    s.layers = s.marks = 0;
    if (!pixels || x86::sreg32(count) < 0 || count > MaxLayers || !rc::ld32(Marked))
        return false;
    for (uint32_t k = 0; k < 7; ++k)
    {
        const x86::sreg32 n = x86::sreg32(rc::ld32(MarkCounts + 4 * k));
        for (x86::sreg32 j = 0; j < n; ++j)
        {
            const uint32_t at = rc::ld32(MarkPlaces + 0x40 * k + 4 * uint32_t(j));
            if (s.marks == MaxMarks || at >= pixels)
                return false;
            s.markAt[s.marks] = at;
            s.markColour[s.marks++] = swapped(rc::ld32(job + 8 + 4 * k));
        }
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t at = job + 0x24 + 0x34 * i;
        if (!rc::ld32(at))
            continue;
        Layer& l = s.layer[s.layers];
        LayerPixels& p = from[s.layers++];
        l.tint = rc::ld32(at + 0x20) != 0;
        for (uint32_t c = 0; c < 3; ++c)
            l.colours[c] = rc::ld32(at + 0x24 + 4 * c);
        for (uint32_t q = 0; q < 2; ++q)
        {
            p.info[q] = rc::ld32(at + 4 + 4 * q);
            p.bits[q] = rc::ld32(at + 0xc + 8 * q);
        }
        l.source = pixelsAt(p.bits[0]);
        l.mask = pixelsAt(p.bits[1]);
    }
    return true;
}

}}

#endif
