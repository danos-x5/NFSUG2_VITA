// Online menu: the game's event icons from its loaded textures.

#include "onlinemenu_icons.h"

#ifdef DEV_SETTINGS

#include <algorithm>

namespace ug2 { namespace onlinemenu {

const char* const EventTextures[EventIcons] = { "MODE_ICON_CIRCUIT", "MODE_ICON_SPRINT", "MODE_ICON_STREET_CROSS",
                                                "MODE_ICON_DRAG", "MODE_ICON_DRIFT", "MODE_ICON_U_RACING_LEAGUE" };
const uint32_t EventColors[EventIcons] = { 0xffbf75efu, 0xff10ad10u, 0xff82bee6u, 0xff589bd5u, 0xffcaf48au, 0xffbeb42du };

uint32_t textureHash(const char* name)
{
    uint32_t hash = 0xffffffffu;
    for (; *name; ++name)
        hash = hash * 33 + uint8_t(*name);
    return hash;
}

namespace
{

const int Faint = 40;       // alpha below it is empty when cropping

uint8_t alphaOf(const GameTexture& t, int x, int y)
{
    if (t.format == FormatArgb)
        return t.pixels[(y * t.width + x) * 4 + 3];
    const uint8_t* block = t.pixels + ((y >> 2) * (t.width / 4) + (x >> 2)) * 16;
    const int i = (y & 3) * 4 + (x & 3);
    if (t.format == FormatDxt3)
        return uint8_t((block[i / 2] >> (i & 1 ? 4 : 0) & 15) * 17);
    uint64_t bits = 0;
    for (int k = 0; k < 6; ++k)
        bits |= uint64_t(block[2 + k]) << (8 * k);
    const int a0 = block[0], a1 = block[1], c = int(bits >> (3 * i) & 7);
    if (c < 2)
        return uint8_t(c ? a1 : a0);
    if (a0 > a1)
        return uint8_t(((8 - c) * a0 + (c - 1) * a1) / 7);
    return c >= 6 ? uint8_t(c == 6 ? 0 : 255) : uint8_t(((6 - c) * a0 + (c - 1) * a1) / 5);
}

}

bool iconFromTexture(const GameTexture& t, IconBitmap* out)
{
    const bool block = t.format == FormatDxt3 || t.format == FormatDxt5;
    if (!t.pixels || (!block && t.format != FormatArgb) || t.width < 16 || t.height < 16 || t.width > 256 || t.height > 256
        || (t.width & 3) || (t.height & 3) || t.bytes < uint32_t(t.width * t.height * (block ? 1 : 4)))
        return false;
    int x0 = t.width, y0 = t.height, x1 = 0, y1 = 0, strongest = 0;
    for (int y = 1; y < t.height - 1; ++y)
        for (int x = 1; x < t.width - 1; ++x)
        {
            const int a = alphaOf(t, x, y);
            if (a < Faint)
                continue;
            strongest = std::max(strongest, a);
            x0 = std::min(x0, x);
            y0 = std::min(y0, y);
            x1 = std::max(x1, x + 1);
            y1 = std::max(y1, y + 1);
        }
    x0 &= ~1;
    y0 &= ~1;
    x1 = (x1 + 1) & ~1;
    y1 = (y1 + 1) & ~1;
    if (x1 - x0 < 8 || y1 - y0 < 8)
        return false;
    out->width = (x1 - x0) / 2;
    out->height = (y1 - y0) / 2;
    out->alpha.resize(size_t(out->width) * size_t(out->height));
    for (int y = 0; y < out->height; ++y)
        for (int x = 0; x < out->width; ++x)
        {
            const int sx = x0 + 2 * x, sy = y0 + 2 * y;
            const int sum = alphaOf(t, sx, sy) + alphaOf(t, sx + 1, sy) + alphaOf(t, sx, sy + 1) + alphaOf(t, sx + 1, sy + 1);
            out->alpha[size_t(y) * size_t(out->width) + size_t(x)] = uint8_t(std::min(255, sum * 255 / (4 * strongest)));
        }
    return true;
}

bool EventIconLoader::step(int64_t nowUs, Find find, Glyphs& glyphs, uint32_t* missing)
{
    const uint32_t all = (1u << EventIcons) - 1;
    *missing = 0;
    if (m_found == all || m_tries >= Tries || nowUs < m_next)
        return false;
    m_next = nowUs + EveryUs;
    bool changed = false;
    for (int i = 0; i < EventIcons; ++i)
    {
        GameTexture t;
        IconBitmap icon;
        if (m_found >> i & 1 || !find(textureHash(EventTextures[i]), &t) || !iconFromTexture(t, &icon))
            continue;
        m_found |= 1u << i;
        glyphs.setIcon(Icon(int(Icon::Circuit) + i), icon);
        changed = true;
    }
    if (++m_tries == Tries)
        *missing = all & ~m_found;
    return changed;
}

}}

#endif
