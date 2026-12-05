#ifndef WINAPI_D3D9_UNKNOWN_BITS_H_
#define WINAPI_D3D9_UNKNOWN_BITS_H_

// Bit sets of effect value floats (a bit per float, 64 to a word), changed a word at a time.

#include <cstdint>

namespace win32 { namespace d3d9 { namespace unknownbits {

// Bits lo to lo + n - 1 of a word.
inline uint64_t mask(uint32_t lo, uint32_t n)
{
    return (n == 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1) << lo;
}

// Sets floats' bits; returns how many were clear.
inline uint32_t set(uint64_t* words, uint32_t offset, uint32_t n)
{
    uint32_t added = 0;
    for (uint32_t i = offset, end = offset + n; i < end;)
    {
        const uint32_t lo = i & 63, span = end - i < 64 - lo ? end - i : 64 - lo;
        const uint64_t m = mask(lo, span);
        uint64_t& w = words[i >> 6];
        added += uint32_t(__builtin_popcountll(m & ~w));
        w |= m;
        i += span;
    }
    return added;
}

// Clears floats' bits; returns how many were set.
inline uint32_t take(uint64_t* words, uint32_t offset, uint32_t n)
{
    uint32_t taken = 0;
    for (uint32_t i = offset, end = offset + n; i < end;)
    {
        const uint32_t lo = i & 63, span = end - i < 64 - lo ? end - i : 64 - lo;
        const uint64_t m = mask(lo, span);
        uint64_t& w = words[i >> 6];
        if (const uint64_t hit = w & m)
        {
            w &= ~m;
            taken += uint32_t(__builtin_popcountll(hit));
        }
        i += span;
    }
    return taken;
}

}}}

#endif /* !WINAPI_D3D9_UNKNOWN_BITS_H_ */
