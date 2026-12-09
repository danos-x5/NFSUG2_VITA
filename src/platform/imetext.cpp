// Text of the on-screen keyboard: UTF-16 to clean UTF-8 within limits.

#include <platform/imetext.h>

#ifdef DEV_SETTINGS

namespace pf { namespace ime {

bool textCharacter(uint32_t code)
{
    if (code < 0x20 || (code >= 0x7f && code <= 0x9f) || code > 0x10ffff)
        return false;
    if (code >= 0xd800 && code <= 0xdfff)
        return false;
    if (code == 0x200e || code == 0x200f || (code >= 0x2028 && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069))
        return false;
    if (code == 0xfeff || (code >= 0xfdd0 && code <= 0xfdef) || (code & 0xfffe) == 0xfffe)
        return false;
    return true;
}

size_t utf8FromUtf16(const char16_t* text, size_t length, const TextLimits& limits, char* out, size_t size)
{
    if (!size)
        return 0;
    const size_t room = size - 1 < limits.bytes ? size - 1 : limits.bytes;
    size_t used = 0;
    uint32_t characters = 0;
    for (size_t i = 0; i < length && text[i] && characters < limits.characters; ++i)
    {
        uint32_t code = text[i];
        if (code >= 0xd800 && code <= 0xdbff && i + 1 < length && text[i + 1] >= 0xdc00 && text[i + 1] <= 0xdfff)
            code = 0x10000 + ((code - 0xd800) << 10) + (text[++i] - 0xdc00);
        if (!textCharacter(code))
            continue;
        const size_t bytes = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
        if (used + bytes > room)
            break;
        static const uint8_t Lead[5] = { 0, 0, 0xc0, 0xe0, 0xf0 };
        for (size_t k = bytes; k-- > 0; code >>= 6)
            out[used + k] = char(k ? 0x80 | (code & 0x3f) : bytes == 1 ? code : Lead[bytes] | code);
        used += bytes;
        ++characters;
    }
    out[used] = 0;
    return used;
}

uint32_t nextUtf8(const char** text)
{
    const uint8_t* p = reinterpret_cast<const uint8_t*>(*text);
    if (!*p)
        return 0;
    const int extra = *p < 0x80 ? 0 : *p >= 0xc2 && *p < 0xe0 ? 1 : *p >= 0xe0 && *p < 0xf0 ? 2 : *p >= 0xf0 && *p < 0xf5 ? 3 : -1;
    if (extra < 0)
    {
        ++*text;
        return 0xfffd;
    }
    uint32_t code = extra ? *p & (0x3f >> extra) : *p;
    for (int i = 1; i <= extra; ++i)
    {
        if ((p[i] & 0xc0) != 0x80)
        {
            *text += i;
            return 0xfffd;
        }
        code = code << 6 | (p[i] & 0x3f);
    }
    *text += extra + 1;
    static const uint32_t Least[4] = { 0, 0x80, 0x800, 0x10000 };
    return code < Least[extra] || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ? 0xfffd : code;
}

}}

#endif
