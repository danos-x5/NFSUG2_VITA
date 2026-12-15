// Stage 6 covers; see bvf_covers.h.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_covers.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ug2 { namespace bvf { namespace covers {

namespace
{

uint32_t le32(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

}

uint32_t checksum(const uint8_t* p, size_t n)
{
    static uint32_t table[256];
    static bool made = false;
    if (!made)
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i << 24;
            for (int k = 0; k < 8; ++k)
                c = c & 0x80000000u ? (c << 1) ^ 0x04c11db7u : c << 1;
            table[i] = c;
        }
        made = true;
    }
    if (n < 4)
        return 0;
    uint32_t u = ~(uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]);
    for (size_t i = 4; i < n; ++i)
        u = ((u << 8) | p[i]) ^ table[u >> 24];
    return ~u;
}

bool validPicture(const std::string& data)
{
    if (data.size() != FileSize)
        return false;
    const uint8_t* d = reinterpret_cast<const uint8_t*>(data.data());
    return le32(d) == 0x4d433032 && le32(d + 4) == FileSize && le32(d + 8) == 8 && le32(d + 0xc) == PictureBytes
           && checksum(d + 0x1c, 8) == le32(d + 0x10) && checksum(d + FileHeader, PictureBytes) == le32(d + 0x14)
           && checksum(d, 0x18) == le32(d + 0x18);
}

int kindOf(uint8_t photoType)
{
    return photoType == 1 || photoType == 3 ? 1 : (photoType == 2 || photoType == 4 ? 2 : 0);
}

std::string coverName(const std::vector<Showcase>& showcases, int index)
{
    if (index < 0 || index >= static_cast<int>(showcases.size()) || !showcases[index].kind)
        return std::string();
    int n = 0;
    for (int i = 0; i <= index; ++i)
        n += showcases[i].kind == showcases[index].kind;
    return (showcases[index].kind == 1 ? "Magazine " : "DVD ") + std::to_string(n);
}

std::vector<int> archiveNumbers(const std::vector<std::string>& names)
{
    std::vector<int> out;
    for (const std::string& name : names)
    {
        if (name.size() <= 6 || name.compare(name.size() - 6, 6, ".cover") != 0)
            continue;
        const long n = strtol(name.c_str(), nullptr, 10);
        if (n > 0)
            out.push_back(static_cast<int>(n));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string State::text(const std::function<std::string(uint32_t)>& carName) const
{
    char line[160];
    std::string out = "; Bayview Forever covers for \"" + profile + "\". Edit only while the game is closed.\n";
    snprintf(line, sizeof(line), "seq %d\n", seq);
    out += line;
    for (const Wins& w : wins)
    {
        snprintf(line, sizeof(line), "wins %08X %d ; %s\n", w.model, w.wins, carName ? carName(w.model).c_str() : "");
        out += line;
    }
    for (const Cover& c : covers)
    {
        if (c.waitingFor)
        {
            snprintf(line, sizeof(line), "waiting %08X %08X ; for the %s\n", c.key, c.waitingFor,
                     carName ? carName(c.waitingFor).c_str() : "");
            out += line;
        }
        if (c.lastShot)
        {
            snprintf(line, sizeof(line), "shot %08X %d\n", c.key, c.lastShot);
            out += line;
        }
    }
    return out;
}

void State::parse(const std::string& text)
{
    seq = 0;
    wins.clear();
    covers.clear();
    size_t at = 0;
    while (at < text.size())
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        unsigned a = 0, b = 0;
        int n = 0;
        if (sscanf(line.c_str(), "seq %d", &n) == 1)
            seq = n;
        else if (sscanf(line.c_str(), "wins %x %d", &a, &n) == 2)
        {
            if (wins.size() < 64)
                wins.push_back(Wins{ a, n });
        }
        else if (sscanf(line.c_str(), "waiting %x %x", &a, &b) == 2)
        {
            const int i = coverIndex(a, true);
            if (i >= 0)
                covers[i].waitingFor = b;
        }
        else if (sscanf(line.c_str(), "shot %x %d", &a, &n) == 2)
        {
            const int i = coverIndex(a, true);
            if (i >= 0)
                covers[i].lastShot = n;
        }
    }
}

int State::coverIndex(uint32_t key, bool add)
{
    for (size_t i = 0; i < covers.size(); ++i)
        if (covers[i].key == key)
            return static_cast<int>(i);
    if (!add || covers.size() >= 64)
        return -1;
    covers.push_back(Cover{ key, 0, 0 });
    return static_cast<int>(covers.size() - 1);
}

int State::addWin(uint32_t model)
{
    for (Wins& w : wins)
        if (w.model == model)
            return ++w.wins;
    if (wins.size() >= 64)
        return 0;
    wins.push_back(Wins{ model, 1 });
    return 1;
}

uint32_t State::waitingFor(uint32_t key) const
{
    for (const Cover& c : covers)
        if (c.key == key)
            return c.waitingFor;
    return 0;
}

int State::earn(int kind, uint32_t model, const std::vector<Showcase>& showcases, int maxWaiting)
{
    int waiting = 0;
    for (const Cover& c : covers)
        waiting += c.waitingFor == model;
    if (waiting >= maxWaiting)
        return -1;
    int best = -1, bestShot = 0;
    for (size_t i = 0; i < showcases.size(); ++i)
    {
        if (showcases[i].kind != kind || waitingFor(showcases[i].key))
            continue;
        const int k = coverIndex(showcases[i].key, false);
        const int shot = k >= 0 ? covers[k].lastShot : 0;
        if (best < 0 || shot < bestShot)
        {
            best = static_cast<int>(i);
            bestShot = shot;
        }
    }
    if (best < 0)
        return -1;
    const int k = coverIndex(showcases[best].key, true);
    if (k < 0)
        return -1;
    covers[k].waitingFor = model;
    return best;
}

void State::shot(uint32_t key)
{
    const int k = coverIndex(key, false);
    if (k < 0)
        return;
    covers[k].waitingFor = 0;
    covers[k].lastShot = ++seq;
}

}}}
