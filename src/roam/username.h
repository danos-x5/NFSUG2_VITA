#ifndef ROAM_USERNAME_H_
#define ROAM_USERNAME_H_

// Online names: their rules, the automatic name (the Vita user's) and the one made when it is taken. Shared by the game,
// the launcher and the server; no platform calls.

#include "names.h"
#include "relay.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace roam { namespace username
{

const size_t MinChars = 3;
const size_t MaxChars = 16;             // the wire's fields hold relay::NameMax
const size_t ClaimedMaxChars = 24;      // a name claimed at nfsu2.xyz, as its hub's HELLO holds
const size_t SuffixChars = 6;           // fewer after a long name
const size_t SuffixMin = 4;
const char   Fallback[] = "Player";
const char   SuffixLetters[] = "abcdefghijklmnopqrstuvwxyz0123456789";
static_assert(MaxChars <= size_t(relay::NameMax), "a name fits the wire");
static_assert(ClaimedMaxChars <= size_t(relay::NameMax), "a claimed name fits the wire");

typedef void (*Random)(void* out, size_t bytes);

enum class Rule { Ok, Short, Long, Character, Blocked };

inline bool character(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

// A name's rule; claimed: one a passphrase claimed, up to 24.
inline Rule check(const std::string& name, bool claimed = false)
{
    for (char c : name)
        if (!character(c))
            return Rule::Character;
    if (name.size() < MinChars)
        return Rule::Short;
    if (name.size() > (claimed ? ClaimedMaxChars : MaxChars))
        return Rule::Long;
    return name_blocked(name.c_str()) ? Rule::Blocked : Rule::Ok;
}

// What names are compared by.
inline std::string folded(const std::string& name)
{
    std::string out = name;
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return out;
}

// The Vita's user name as an online name, else Player.
inline std::string base(const std::string& vitaName)
{
    std::string out;
    for (char c : vitaName)
        if (character(c) && out.size() < MaxChars)
            out += c;
    return check(out) == Rule::Ok ? out : std::string(Fallback);
}

// Unbiased characters.
inline std::string suffix(Random random, size_t chars)
{
    const unsigned letters = sizeof(SuffixLetters) - 1, limit = 256 - 256 % letters;
    std::string out;
    while (out.size() < chars)
    {
        uint8_t bytes[16];
        random(bytes, sizeof(bytes));
        for (uint8_t b : bytes)
            if (b < limit && out.size() < chars)
                out += SuffixLetters[b % letters];
    }
    return out;
}

// The name for a taken one: cut, then random characters.
inline std::string another(const std::string& name, Random random)
{
    for (int i = 0;; ++i)
    {
        std::string first = i < 64 && !name.empty() ? name : std::string(Fallback);
        first.resize(std::min(first.size(), MaxChars - 1 - SuffixMin));
        const std::string whole = first + "_" + suffix(random, std::min(SuffixChars, MaxChars - 1 - first.size()));
        if (check(whole) == Rule::Ok)
            return whole;
    }
}

// The first automatic name; Player alone is anyone's.
inline std::string automatic(const std::string& vitaName, Random random)
{
    const std::string name = base(vitaName);
    return folded(name) == folded(Fallback) ? another(name, random) : name;
}

}}

#endif
