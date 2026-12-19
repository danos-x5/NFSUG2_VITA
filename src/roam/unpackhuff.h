#ifndef ROAM_UNPACKHUFF_H_
#define ROAM_UNPACKHUFF_H_

// HUFF (0x5744C0 -> 0x573840) and COMP (0x574530) as the game's x86 runs them. False where the game's would read memory
// these lack or write outside the output.

#include "unpackbytes.h"

namespace roam { namespace unpack
{

const uint32_t HuffShift = 0x008650f8;     // read by the HUFF decoder; huff() is its run with 0 there

namespace huffx
{

// 0x573840's stack frame (esp after its pushes): its arrays; its locals below Low are variables, no array reaches them.
struct Frame
{
    static const uint32_t Low = 0x58, Size = 0x418;
    uint8_t bytes[Size];
    uint8_t set[Size];                      // written by this call: anything else is an earlier call's

    bool put32(uint32_t at, uint32_t v)
    {
        if (at < Low || at > Size - 4)
            return false;
        memcpy(bytes + at, &v, 4);
        memset(set + at, 1, 4);
        return true;
    }
    bool get32(uint32_t at, uint32_t& v) const
    {
        if (at < Low || at > Size - 4 || !(set[at] & set[at + 1] & set[at + 2] & set[at + 3]))
            return false;
        memcpy(&v, bytes + at, 4);
        return true;
    }
    bool get8(uint32_t at, uint8_t& v) const
    {
        if (at < Low || at >= Size || !set[at])
            return false;
        v = bytes[at];
        return true;
    }
    bool fill(uint32_t at, uint8_t v, uint32_t n)
    {
        if (at < Low || at > Size || n > Size - at)
            return false;
        memset(bytes + at, v, n);
        memset(set + at, 1, n);
        return true;
    }
};

// Its bit reader (esi window, edx last 32 bits, ebp bits past 16). Bytes past avail read as 0, marked in esiU/edxU: no
// outcome may depend on them.
struct Bits
{
    static const uint32_t Past = 4;
    const uint8_t* in;
    uint32_t avail, at, esi, edx;
    int32_t ebp;
    uint32_t esiU, edxU;

    bool read16()
    {
        if (at > avail + Past - 2)
            return false;
        const uint32_t hi = at < avail ? in[at] : 0, lo = at + 1 < avail ? in[at + 1] : 0;
        edx = edx << 16 | hi << 8 | lo;
        edxU = edxU << 16 | (at < avail ? 0 : 0xff00u) | (at + 1 < avail ? 0 : 0xffu);
        at += 2;
        return true;
    }
    bool load()
    {
        if (!read16())
            return false;
        const uint32_t s = (0u - uint32_t(ebp)) & 31;
        esi = edx << s;
        esiU = edxU << s;
        ebp += 16;
        return true;
    }
    bool fill() { return ebp >= 0 || load(); }
    void shl(uint32_t n)
    {
        esi <<= n;
        esiU <<= n;
    }
    // esi >> s, none of its bits past avail.
    bool top(uint32_t s, uint32_t& v) const
    {
        v = esi >> s;
        return !(esiU >> s);
    }
    bool get(uint32_t n, uint32_t& v)
    {
        if (!top(32 - n, v))
            return false;
        shl(n);
        ebp -= int32_t(n);
        return fill();
    }
    // The game's variable-length number (three identical copies).
    bool num(uint32_t& v)
    {
        uint32_t b, n = 2;
        if (esiU >> 31)
            return false;
        if (int32_t(esi) < 0)
        {
            if (!top(29, b))
                return false;
            shl(3);
            ebp -= 3;
            v = b - 4;
            return fill();
        }
        if (esi & 0xffff0000u)
        {
            do
            {
                shl(1);
                ++n;
                if (esiU >> 31)
                    return false;
            } while (int32_t(esi) >= 0);
            ebp += int32_t(1 - n);
            shl(1);
            if (!fill())
                return false;
        }
        else
        {
            if (esiU & 0xffff0000u)
                return false;
            do
            {
                if (esiU >> 31)
                    return false;
                b = esi >> 31;
                ++n;
                shl(1);
                --ebp;
                if (!fill())
                    return false;
            } while (!b);
        }
        if (int32_t(n) > 16)
        {
            if (!top((0x30 - n) & 31, b))
                return false;
            shl((n - 16) & 31);
            ebp += int32_t(16 - n);
            uint32_t c;
            if (!fill() || !top(16, c))
                return false;
            shl(16);
            ebp -= 16;
            if (!fill())
                return false;
            b = b << 16 | c;
        }
        else
        {
            if (!top((32 - n) & 31, b))
                return false;
            shl(n & 31);
            ebp -= int32_t(n);
            if (!fill())
                return false;
        }
        v = b + (1u << (n & 31)) - 4;
        return true;
    }
};

// A long code's length: first limit from 9 above top16.
inline bool longLength(const Frame& f, uint32_t top16, uint32_t& l)
{
    uint32_t v;
    l = 8;
    do
    {
        if (!f.get32(0x9c + 4 * l, v))
            return false;
        ++l;
    } while (top16 >= v);
    return true;
}

}

// HUFF: avail bytes into size; used: the bytes it read.
inline bool huff(const uint8_t* block, uint32_t avail, uint8_t* out, uint32_t size, uint32_t& used)
{
    if (avail < 0x10 || word(block) != Huff || block[4] != 1 || word(block + 8) != size)
        return false;
    huffx::Frame f;
    memset(f.set, 0, sizeof f.set);
    huffx::Bits b = { block, avail, 0x10, 0, 0, -16, 0, 0 };
    uint32_t type, hi, lo, escape, skip;
    if (!b.load() || !b.get(16, type))
        return false;
    if (type & 0x8000)
    {
        if ((type & 0x100) && (!b.get(16, skip) || !b.get(16, skip)))
            return false;
        if (!b.get(16, hi))
            return false;
    }
    else
    {
        if ((type & 0x100) && (!b.get(8, skip) || !b.get(16, skip)))
            return false;
        if (!b.get(8, hi))
            return false;
    }
    type &= ~0x100u;
    if (!b.get(16, lo) || !b.get(8, escape) || (hi << 16 | lo) != size)
        return false;

    uint32_t code = 0, total = 0, i = 1, n;
    for (;;)
    {
        code <<= 1;
        if (!f.put32(0x1d8 + 4 * i, code - total) || !b.num(n) || !f.put32(0x58 + 4 * i, n))
            return false;
        code += n;
        total += n;
        const uint32_t limit = n ? (code << ((16 - i) & 31)) & 0xffff : 0;
        if (!f.put32(0x98 + 4 * i, limit))
            return false;
        ++i;
        if (n && !limit)
            break;
    }
    const uint32_t longest = i - 1;
    if (!f.put32(0x94 + 4 * i, 0xffffffffu))
        return false;

    f.fill(0xd8, 0, 256);
    uint8_t last = 0xff;
    for (uint32_t j = 0; int32_t(j) < int32_t(total); ++j)
    {
        if (j >= 256 || !b.num(n))
            return false;
        uint64_t k = uint32_t(n + 1) ? uint32_t(n + 1) : 0x100000000ull;
        k = (k - 1) % (256 - j) + 1;
        do
        {
            ++last;
            if (!f.bytes[0xd8 + last])
                --k;
        } while (k);
        f.bytes[0xd8 + last] = 1;
        f.fill(0x318 + j, last, 1);
    }

    f.fill(0x218, 0x40, 256);
    uint32_t syms = 0x318, lens = 0x218, codes = 0xd8, escapeLength = 0;
    for (uint32_t length = 1, shift = 7; int32_t(longest) >= int32_t(length) && int32_t(shift) > -1; ++length, --shift)
    {
        const uint32_t width = 1u << shift;
        uint32_t count;
        if (!f.get32(0x58 + 4 * length, count))
            return false;
        for (; count; --count)
        {
            uint8_t s, v = uint8_t(length);
            if (!f.get8(syms++, s))
                return false;
            if (s == uint8_t(escape))
            {
                escapeLength = length;
                v = 0x60;
            }
            if (!f.fill(lens, v, width) || !f.fill(codes, s, width))
                return false;
            lens += width;
            codes += width;
        }
    }

    const uint8_t* const lengthOf = f.bytes + 0x218;
    const uint8_t* const symbolOf = f.bytes + 0xd8;
    uint32_t pos = 0;
    for (;;)
    {
        const uint32_t top = b.esi >> 24, cl = lengthOf[top], unknown = b.esiU >> 24;
        for (uint32_t x = unknown; x; x = (x - 1) & unknown)
            if (lengthOf[top | x] != cl || symbolOf[top | x] != symbolOf[top])
                return false;
        b.ebp -= int32_t(cl);
        if (b.ebp >= 0)
        {
            if (pos == size)
                return false;
            out[pos++] = symbolOf[top];
            b.shl(cl & 31);
            continue;
        }
        b.ebp += 16;
        if (b.ebp >= 0)
        {
            if (pos == size || !b.read16())
                return false;
            out[pos++] = symbolOf[top];
            const uint32_t s = (16u - uint32_t(b.ebp)) & 31;
            b.esi = b.edx << s;
            b.esiU = b.edxU << s;
            continue;
        }
        b.ebp += int32_t(cl) - 16;
        uint32_t l, l1, v, index;
        if (cl == 0x60)
            l = escapeLength;
        else if (!huffx::longLength(f, b.esi >> 16, l) || ((b.esiU >> 16) && (!huffx::longLength(f, (b.esi | b.esiU) >> 16, l1) || l1 != l)))
            return false;
        if (!b.top((32 - l) & 31, index))
            return false;
        b.shl(l & 31);
        uint8_t s;
        if (!f.get32(0x1d8 + 4 * l, v) || !f.get8(0x318 + (index - v), s))
            return false;
        b.ebp -= int32_t(l);
        if (!b.fill())
            return false;
        if (s != uint8_t(escape))
        {
            if (pos == size)
                return false;
            out[pos++] = s;
            continue;
        }
        if (!b.num(v))
            return false;
        if (v)
        {
            if (!pos || v > size - pos)
                return false;
            memset(out + pos, out[pos - 1], v);
            pos += v;
            continue;
        }
        uint32_t end;
        if (!b.top(31, end))
            return false;
        b.shl(1);
        --b.ebp;
        if (!b.fill())
            return false;
        if (end)
            break;
        if (!b.get(8, v) || pos == size)
            return false;
        out[pos++] = uint8_t(v);
    }
    if (pos != size)
        return false;
    if (type == 0x32fb || type == 0xb2fb)
    {
        uint8_t c = 0;
        for (uint32_t k = 0; k < size; ++k)
            out[k] = c = uint8_t(c + out[k]);
    }
    else if (type == 0x34fb || type == 0xb4fb)
    {
        uint32_t c = 0, d = 0;
        for (uint32_t k = 0; k < size; ++k)
        {
            c += out[k];
            d += c;
            out[k] = uint8_t(d);
        }
    }
    used = b.at < avail ? b.at : avail;
    return true;
}

// COMP, packed form only: size written (its result), used read.
inline bool comp(const uint8_t* block, uint32_t avail, uint8_t* out, uint32_t room, uint32_t& size, uint32_t& used)
{
    if (avail < 16 || word(block) != Comp || (block[6] | block[7] << 8) == 1)
        return false;
    const uint32_t packed = word(block + 12);
    if (packed < 16 || packed > avail)
        return false;
    uint32_t at = 16, pos = 0, flags = 1;
    while (at != packed)
    {
        if (flags == 1)
        {
            if (packed - at < 2)
                return false;
            flags = block[at] | block[at + 1] << 8 | 0x10000u;
            at += 2;
        }
        for (uint32_t n = packed - at < 32 ? 1 : 16; n; --n, flags >>= 1)
        {
            if (flags & 1)
            {
                if (packed - at < 2)
                    return false;
                const uint32_t length = 3 + (block[at] & 0xfu), distance = (block[at] & 0xf0u) << 4 | block[at + 1];
                at += 2;
                if (!distance || distance > pos || length > room - pos)
                    return false;
                for (uint32_t k = 0; k < length; ++k)
                    out[pos + k] = out[pos - distance + k];
                pos += length;
            }
            else
            {
                if (at == packed || pos == room)
                    return false;
                out[pos++] = block[at++];
            }
        }
    }
    size = pos;
    used = packed;
    return true;
}

}}

#endif
