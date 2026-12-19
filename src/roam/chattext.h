#ifndef ROAM_CHATTEXT_H_
#define ROAM_CHATTEXT_H_

// Chat and lobby text as both sides clean it, by the keyboard's rules (platform/imetext.h).

#include <platform/imetext.h>

#include <string>

namespace roam { namespace chattext
{

// Kept characters of UTF-8 text within the limits.
inline std::string clean(const std::string& text, uint32_t characters, uint32_t bytes)
{
    std::string out;
    const char* p = text.c_str();
    const char* const end = p + text.size();
    for (uint32_t n = 0; p < end && n < characters;)
    {
        const char* const from = p;
        const uint32_t code = pf::ime::nextUtf8(&p);
        if (!code)
            break;
        if (code == 0xfffd || !pf::ime::textCharacter(code))
            continue;
        if (out.size() + size_t(p - from) > bytes)
            break;
        out.append(from, size_t(p - from));
        ++n;
    }
    return out;
}

// clean without blanks around it and with single blanks inside.
inline std::string cleanName(const std::string& text, uint32_t characters, uint32_t bytes)
{
    std::string out;
    bool blank = false;
    for (char c : clean(text, 4 * characters, 4 * bytes))
    {
        if (c == ' ')
        {
            blank = !out.empty();
            continue;
        }
        if (blank)
            out += ' ';
        blank = false;
        out += c;
    }
    return clean(out, characters, bytes);
}

inline int characters(const std::string& text)
{
    int n = 0;
    for (const char* p = text.c_str(); pf::ime::nextUtf8(&p);)
        ++n;
    return n;
}

}}

#endif
