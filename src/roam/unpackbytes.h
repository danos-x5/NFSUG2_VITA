#ifndef ROAM_UNPACKBYTES_H_
#define ROAM_UNPACKBYTES_H_

// JDLZ (0x573700) and the 8-bit textures' colours (0x5CE170), from buffer to buffer.

#include <cstdint>
#include <cstring>

namespace roam { namespace unpack
{

const uint32_t Jdlz = 0x5a4c444a, Huff = 0x46465548, Comp = 0x504d4f43, JdlzHeader = 16;

inline uint32_t word(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

// Sizes of a JDLZ block; false for another block, or one the game's loop might not end at.
inline bool jdlzSizes(const uint8_t* block, uint32_t available, uint32_t& packed, uint32_t& size)
{
    if (available < 0x13 || word(block) != Jdlz || block[4] != 2)
        return false;
    size = word(block + 8);
    packed = word(block + 12);
    return packed >= 0x13 && packed <= available && size;
}

// False where the game's loop would leave either buffer, not end, or fill less than size.
inline bool jdlz(const uint8_t* block, uint32_t packed, uint8_t* out, uint32_t size)
{
    const uint8_t* in = block + 18;
    uint8_t* to = out;
    uint8_t* const end = out + size;
    uint32_t flags = block[16] | 0x100, kinds = block[17] | 0x100;
    int32_t left = int32_t(packed) - 18;        // never more than is left of the block
    while (left > 0)
    {
        if (flags & 1)
        {
            if (left < 2)
                return false;
            uint32_t length, distance;
            if (kinds & 1)
            {
                length = ((in[0] & 0xf0u) << 4 | in[1]) + 3;
                distance = (in[0] & 0xfu) + 1;
            }
            else
            {
                distance = ((in[0] & 0xe0u) << 3 | in[1]) + 0x11;
                length = (in[0] & 0x1fu) + 3;
            }
            kinds >>= 1;
            in += 2;
            left -= 2;
            if (distance > uint32_t(to - out) || length > uint32_t(end - to))
                return false;
            const uint8_t* from = to - distance;
            if (distance >= length)
                memcpy(to, from, length);
            else
                for (uint32_t i = 0; i < length; ++i)
                    to[i] = from[i];
            to += length;
        }
        else
        {
            if (to != end)      // a full buffer's literals are counted, not read
                *to++ = *in++;
            --left;
        }
        flags >>= 1;
        if (flags == 1)
        {
            if (left-- <= 0)
                return false;
            flags = *in++ | 0x100;
        }
        if (kinds == 1)
        {
            if (left-- <= 0)
                return false;
            kinds = *in++ | 0x100;
        }
    }
    return to == end;
}

// Indices as their palette's colours.
inline void expand(const uint8_t* from, const uint32_t* palette, uint32_t* to, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        to[i] = palette[from[i]];
}

}}

#endif
