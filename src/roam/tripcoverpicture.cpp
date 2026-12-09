// The cover's picture: the Revived fork's ug2/tripcover.cpp (MIT), with the spinner's frames drawn once below it.

#include "tripcoverpicture.h"
#include "../ug2/font_atlas.h"
#include "../ug2/onlinemenu_draw.h"

#include <platform/imetext.h>

#include <algorithm>
#include <cmath>

namespace roam { namespace tripcover {

namespace
{

const int W = Width, H = Height;
// The browser's colours (style.css: --text, --muted, --lime, --line; the cover's radial gradient)
const uint32_t Text = 0xffffffffu, Muted = 0xffc4c4c4u, Lime = 0xffc8f088u, Line = 0xff3a3a3au;
const int Inner = 0x20, Outer = 0x0a;
const int Small = 0, Normal = 1, Large = 2;     // atlas::Sizes
const int CardW = 454;                          // 400 of the browser's units at this height (544 / 480 px each)
const int Gap = 9;                              // a block's padding (0.5 em)
const int SpinRows = 19;                        // atlas::Sizes[Normal].pixels

uint32_t backdrop(int x, int y)
{
    const float dx = (x - 0.5f * W) / (0.6f * W), dy = (y - 0.45f * H) / (0.6f * H);
    const float t = std::min(1.0f, std::sqrt(dx * dx + dy * dy));
    const unsigned c = unsigned(Inner + (Outer - Inner) * t + 0.5f);
    return 0xff000000u | c << 16 | c << 8 | c;
}

uint32_t blend(uint32_t d, uint32_t c, unsigned a)
{
    uint32_t out = 0xff000000u;
    for (int sh = 0; sh < 24; sh += 8)
        out |= ((((d >> sh) & 0xff) * (255 - a) + ((c >> sh) & 0xff) * a) / 255) << sh;
    return out;
}

// The bundled font's letters: accents dropped.
std::string ascii(const std::string& utf8)
{
    std::string out;
    const char* p = utf8.c_str();
    while (uint32_t code = pf::ime::nextUtf8(&p))
    {
        if (code > 126)
            code = ug2::onlinemenu::plainLetter(code);
        out += (code >= 32 && code <= 126) || code == '\t' || code == '\n' ? char(code) : '?';
    }
    return out;
}

int textWidth(const std::string& s, int size)
{
    int pen = 0;
    for (unsigned char ch : s)
        if (ch >= 32 && ch <= 126)
            pen += ug2::atlas::Sizes[size].glyphs[ch - 32].advance64;
    return (pen + 32) >> 6;
}

// (cut to width with "...")
std::string fit(const std::string& s, int size, int width)
{
    if (textWidth(s, size) <= width)
        return s;
    std::string t = s;
    while (!t.empty() && textWidth(t + "...", size) > width)
        t.pop_back();
    return t + "...";
}

void text(std::vector<uint32_t>& image, int x, int y, const std::string& s, uint32_t color, int size)
{
    int pen = x << 6;
    const int baseline = y + ug2::atlas::Sizes[size].ascent;
    for (unsigned char ch : s)
    {
        if (ch < 32 || ch > 126)
            continue;
        const ug2::atlas::GlyphData& g = ug2::atlas::Sizes[size].glyphs[ch - 32];
        const uint8_t* alpha = ug2::atlas::Alpha + g.offset;
        const int pitch = (g.width + 1) / 2, gx = ((pen + 32) >> 6) + g.left, gy = baseline - g.top;
        for (int row = 0; row < g.height; ++row)
            for (int col = 0; col < g.width; ++col)
            {
                const int px = gx + col, py = gy + row;
                const unsigned a = ((alpha[row * pitch + (col >> 1)] >> ((col & 1) ? 0 : 4)) & 15) * 17;
                if (a && px >= 0 && py >= 0 && px < W && py < H)
                    image[size_t(py) * W + px] = blend(image[size_t(py) * W + px], color, a);
            }
        pen += g.advance64;
    }
}

int lineHeight(int size) { return ug2::atlas::Sizes[size].pixels * 7 / 5; }

struct Row { char look; std::string left, right; };

// The spinner (style.css .lobby-spin), turned frame/SpinFrames.
void spin(Picture& p, int frame)
{
    const int d = p.spinSize;
    const float turn = float(frame) / float(SpinFrames);
    const float r = 0.5f * d;
    for (int y = 0; y < d; ++y)
        for (int x = 0; x < d; ++x)
        {
            const float dx = x + 0.5f - r, dy = y + 0.5f - r, dist = std::sqrt(dx * dx + dy * dy);
            const uint32_t bg = p.pixels[size_t(p.spinY + y) * W + p.spinX + x];
            const float edge = std::min(r - dist, dist - (r - 2.0f));
            uint32_t out = bg;
            if (edge > -1.0f)
            {
                const unsigned cover = unsigned(255.0f * std::min(1.0f, edge + 1.0f));
                float a = std::atan2(dx, -dy) / 6.2831853f - turn;
                a -= std::floor(a);
                out = a < 0.25f ? blend(bg, Lime, cover) : blend(bg, Text, cover * 51 / 255);
            }
            p.pixels[size_t(H + y) * W + frame * d + x] = out;
        }
}

}

void compose(const std::string& utf8, Picture* out)
{
    Picture& p = *out;
    const std::string lines = ascii(utf8);
    p.spinSize = ug2::atlas::Sizes[Normal].pixels;
    p.rows = H + SpinRows;
    p.pixels.resize(size_t(W) * p.rows);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            p.pixels[size_t(y) * W + x] = backdrop(x, y);
    std::vector<Row> rows;
    size_t at = 0;
    while (at < lines.size())
    {
        size_t end = lines.find('\n', at);
        if (end == std::string::npos)
            end = lines.size();
        if (end > at)
        {
            const std::string l = lines.substr(at + 1, end - at - 1);
            const size_t tab = l.find('\t');
            rows.push_back(Row{ lines[at], tab == std::string::npos ? l : l.substr(0, tab),
                                tab == std::string::npos ? std::string() : l.substr(tab + 1) });
        }
        at = end + 1;
    }
    auto sizeOf = [](char look) { return look == '#' ? Large : look == '~' ? Small : Normal; };
    int height = 0;
    for (const Row& r : rows)
        height += r.look == '-' ? 2 * Gap + 1 : lineHeight(sizeOf(r.look));
    const int x0 = (W - CardW) / 2;
    int y = std::max(16, (H - height) / 2);
    bool spinner = false;
    for (const Row& r : rows)
    {
        if (r.look == '-')
        {
            if (y + Gap < H)
                for (int x = x0; x < x0 + CardW; ++x)
                    p.pixels[size_t(y + Gap) * W + x] = Line;
            y += 2 * Gap + 1;
            continue;
        }
        const int size = sizeOf(r.look), lh = lineHeight(size);
        const int top = y + (lh - ug2::atlas::Sizes[size].pixels) / 2 - 2;
        const uint32_t color = r.look == '#' || r.look == '!' ? Lime : r.look == '~' || r.look == '>' ? Muted : Text;
        int x = x0;
        if (r.look == '>' && p.spinSize <= SpinRows && y + lh <= H)
        {
            spinner = true;
            p.spinX = x0;
            p.spinY = y + (lh - p.spinSize) / 2;
            x += p.spinSize + 11;
        }
        const int rightW = r.right.empty() ? 0 : textWidth(r.right, size);
        text(p.pixels, x, top, fit(r.left, size, x0 + CardW - x - (rightW ? rightW + 12 : 0)), color, size);
        if (rightW)
            text(p.pixels, x0 + CardW - rightW, top, r.right, r.look == '*' ? Text : Muted, size);
        y += lh;
    }
    if (!spinner)
    {
        p.spinX = p.spinY = p.spinSize = 0;
        return;
    }
    for (int frame = 0; frame < SpinFrames; ++frame)
        spin(p, frame);
}

}}
