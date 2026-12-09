#ifndef ROAM_PAINTPIXELS_H_
#define ROAM_PAINTPIXELS_H_

// The pixel loops of a ride's paint (0x611F10: skin, 0x612EE0: rims) over rows of plain buffers, bit exact with the
// translated ones; no game data.

#include <cstdint>
#include <cstring>
#include <fpu.h>

namespace roam { namespace paint
{

const uint32_t Inverse255 = 0x3b808081;
enum { MaxLayers = 8, MaxMarks = 512 };

struct Layer
{
    const uint32_t* source;
    const uint32_t* mask;       // its second byte is the layer's alpha
    uint32_t        tint;       // the source's bytes weigh the colours
    uint32_t        colours[3]; // as the game's struct has them
};

struct Skin
{
    uint32_t*       target;
    uint32_t        width, height;
    uint32_t        base;       // as the game's struct has it
    uint32_t        layers;
    Layer           layer[MaxLayers];
    uint32_t        marks;
    uint32_t        markAt[MaxMarks], markColour[MaxMarks];
};

struct Rim
{
    uint32_t*       target;
    const uint32_t* source;
    const uint32_t* mask;
    uint32_t        width, height;
    uint32_t        colour;     // as the game passes it
};

// What a skin's layers need, made before their rows.
struct SkinTables
{
    uint32_t rgb[MaxLayers][3][256];    // a weighted colour's bytes, 10 bits each
    uint8_t  alpha[MaxLayers][3][256];
};

struct RimTables
{
    uint8_t  product[3][256];           // a byte of the source by the colour's
    float    weight[256], rest[256];
};

// 0x5BE040: the first and third bytes change places.
inline uint32_t swapped(uint32_t c)
{
    return (c & 0xff00ff00u) | (c >> 16 & 0xffu) | (c & 0xffu) << 16;
}

inline uint32_t truncated(x86::Float value)
{
    return uint32_t(x86::truncInteger64(double(value)));
}

inline x86::Float inverse255()
{
    float f;
    memcpy(&f, &Inverse255, 4);
    return x86::Float(f);
}

// A byte's weight, as the game stores it; used above 1/255 only.
inline float weightOf(uint32_t byte)
{
    x86::Float w = x86::Float(x86::sreg32(byte));
    w *= inverse255();
    return float(w);
}

inline bool used(float weight)
{
    return double(x86::Float(weight)) > double(inverse255());
}

inline uint32_t scaled(uint32_t byte, float weight)
{
    x86::Float v = x86::Float(x86::sreg32(byte));
    v *= x86::Float(weight);
    return truncated(v);
}

inline void prepare(const Skin& s, SkinTables& t)
{
    for (uint32_t l = 0; l < s.layers; ++l)
    {
        for (uint32_t i = 0; s.layer[l].tint && i < 3; ++i)
        {
            const uint32_t c = swapped(s.layer[l].colours[i]);
            for (uint32_t v = 0; v < 256; ++v)
            {
                const float w = weightOf(v);
                const bool on = used(w);
                t.rgb[l][i][v] = on ? scaled(c >> 16 & 0xff, w) << 20 | scaled(c >> 8 & 0xff, w) << 10 | scaled(c & 0xff, w) : 0;
                t.alpha[l][i][v] = on ? uint8_t(scaled(c >> 24, w)) : 0;
            }
        }
    }
}

inline void prepare(const Rim& r, RimTables& t)
{
    const uint32_t c = swapped(r.colour);
    for (uint32_t i = 0; i < 3; ++i)
    {
        x86::Float by = x86::Float(x86::sreg32(c >> 8 * i & 0xff));
        by *= inverse255();
        for (uint32_t v = 0; v < 256; ++v)
        {
            x86::Float p = by;
            p *= x86::Float(x86::sreg32(v));
            t.product[i][v] = uint8_t(truncated(p));
        }
    }
    for (uint32_t v = 0; v < 256; ++v)
    {
        t.weight[v] = weightOf(v);
        x86::Float rest = x86::Float(1.0f);
        rest -= x86::Float(t.weight[v]);
        t.rest[v] = float(rest);
    }
}

inline uint32_t capped(uint32_t v) { return v > 255 ? 255 : v; }

inline uint32_t tinted(const SkinTables& t, uint32_t l, uint32_t c)
{
    const uint32_t r = c >> 16 & 0xff, g = c >> 8 & 0xff, b = c & 0xff;
    const uint32_t sum = t.rgb[l][0][r] + t.rgb[l][1][g] + t.rgb[l][2][b];
    uint32_t a = t.alpha[l][0][r];
    if (t.alpha[l][1][g] > a)
        a = t.alpha[l][1][g];
    if (t.alpha[l][2][b] > a)
        a = t.alpha[l][2][b];
    return a << 24 | capped(sum >> 20) << 16 | capped(sum >> 10 & 0x3ff) << 8 | capped(sum & 0x3ff);
}

// Rows from..to of a skin but its marks, which any later row may cover.
inline void rows(const Skin& s, const SkinTables& t, uint32_t from, uint32_t to)
{
    const uint32_t first = from * s.width, end = to * s.width, base = swapped(s.base);
    for (uint32_t i = first; i < end; ++i)
        s.target[i] = base;
    for (uint32_t l = 0; l < s.layers; ++l)
    {
        const Layer& layer = s.layer[l];
        for (uint32_t i = first; i < end; ++i)
        {
            const uint32_t k = layer.mask[i] >> 8 & 0xff;
            if (k == 0)
                continue;
            const uint32_t c = layer.tint ? tinted(t, l, layer.source[i]) : layer.source[i];
            if (k > 0x7f)
            {
                s.target[i] = c;
                continue;
            }
            const uint32_t d = s.target[i], n = 128 - k;
            s.target[i] = (((c & 0xff00ffu) * k >> 7 & 0xff00ffu) + ((d & 0xff00ffu) * n >> 7 & 0xff00ffu)) |
                          (((c >> 8 & 0xff00ffu) * k >> 7 & 0xff00ffu) + ((d >> 8 & 0xff00ffu) * n >> 7 & 0xff00ffu)) << 8;
        }
    }
}

// After all of its rows.
inline void marks(const Skin& s)
{
    for (uint32_t i = 0; i < s.marks; ++i)
        s.target[s.markAt[i]] = s.markColour[i];
}

inline void rows(const Rim& r, const RimTables& t, uint32_t from, uint32_t to)
{
    for (uint32_t i = from * r.width, end = to * r.width; i < end; ++i)
    {
        const uint32_t k = r.mask[i] & 0xff, c = r.source[i];
        if (k == 0)
        {
            r.target[i] = c;
            continue;
        }
        const bool a = used(t.weight[k]), b = used(t.rest[k]);
        uint32_t out = c & 0xff000000u;
        for (uint32_t ch = 0; ch < 24; ch += 8)
        {
            const uint32_t v = c >> ch & 0xff;
            out |= capped((b ? scaled(v, t.rest[k]) : 0) + (a ? scaled(t.product[ch >> 3][v], t.weight[k]) : 0)) << ch;
        }
        r.target[i] = out;
    }
}

}}

#endif
