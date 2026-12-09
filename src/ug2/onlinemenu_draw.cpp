// Online menu: glyph atlas, text measuring and the quads of a picture.

#include "onlinemenu_draw.h"

#ifdef DEV_SETTINGS

#include "font_atlas.h"
#include <platform/imetext.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ug2 { namespace onlinemenu {

// ---- Bundled font ----

namespace
{

const atlas::SizeData& bundled()
{
    return atlas::Sizes[1];
}

class Bundled : public GlyphSource
{
public:
    bool ready() override { return true; }
    int ascent() override { return bundledAscent(); }
    int lineHeight() override { return bundledLineHeight(); }
    void request(uint32_t code) override { m_wanted.push_back(code); }
    void collect(std::vector<GlyphBitmap>* out) override
    {
        for (uint32_t code : m_wanted)
        {
            GlyphBitmap g = {};
            bundledGlyph(code, &g);
            out->push_back(std::move(g));
        }
        m_wanted.clear();
    }

private:
    std::vector<uint32_t> m_wanted;
};

}

uint32_t plainLetter(uint32_t code)
{
    static const char Latin1[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    static const char ExtendedA[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNn"
                                    "OoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    if (code >= 0xc0 && code < 0x100)
        return uint8_t(Latin1[code - 0xc0]);
    if (code >= 0x100 && code < 0x180)
        return uint8_t(ExtendedA[code - 0x100]);
    return code == 0x2018 || code == 0x2019 ? '\'' : code == 0x201c || code == 0x201d || code == 0x201e ? '"'
         : code == 0x2013 || code == 0x2014 ? '-' : code == 0xa0 ? ' ' : code == 0xbf ? '?' : code == 0xa1 ? '!' : 0;
}

int bundledAscent()
{
    return bundled().ascent;
}

int bundledLineHeight()
{
    return bundled().ascent + bundled().descent + 2;
}

bool bundledGlyph(uint32_t code, GlyphBitmap* out)
{
    *out = GlyphBitmap();
    out->code = code;
    if (code > 126)
        code = plainLetter(code);
    if (code < 32 || code > 126)
        return false;
    const atlas::GlyphData& g = bundled().glyphs[code - 32];
    out->ok = true;
    out->width = g.width;
    out->height = g.height;
    out->left = g.left;
    out->top = g.top;
    out->advance64 = g.advance64;
    out->alpha.resize(size_t(g.width) * g.height);
    const uint8_t* src = atlas::Alpha + g.offset;
    const int pitch = (g.width + 1) / 2;
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
            out->alpha[size_t(y) * g.width + x] = uint8_t(((src[y * pitch + (x >> 1)] >> ((x & 1) ? 0 : 4)) & 15) * 17);
    return true;
}

GlyphSource& bundledFont()
{
    static Bundled s_font;
    return s_font;
}

// ---- Atlas ----

Atlas::Atlas() : m_blocks(Size * Size)
{
    clear();
}

void Atlas::clear()
{
    for (size_t b = 0; b < m_blocks.size(); b += 16)
    {
        memset(&m_blocks[b], 0, 8);
        memset(&m_blocks[b + 8], 0xff, 4);
        memset(&m_blocks[b + 12], 0, 4);
    }
    m_shelves.clear();
    m_bottom = 0;
    ++m_version;
}

bool Atlas::add(int width, int height, const uint8_t* alpha, int pitch, int* x, int* y)
{
    const int w = width + 2, h = height + 2;
    if (w > Size || h > Size)
        return false;
    Shelf* shelf = nullptr;
    for (Shelf& s : m_shelves)
        if (s.height >= h && s.height <= h + 6 && s.used + w <= Size && (!shelf || s.height < shelf->height))
            shelf = &s;
    if (!shelf)
    {
        const int tall = (h + 3) & ~3;
        if (m_bottom + tall > Size)
            return false;
        m_shelves.push_back({ m_bottom, tall, 0 });
        m_bottom += tall;
        shelf = &m_shelves.back();
    }
    *x = shelf->used + 1;
    *y = shelf->y + 1;
    shelf->used += w;
    for (int row = 0; row < height; ++row)
        for (int col = 0; col < width; ++col)
        {
            const int px = *x + col, py = *y + row;
            uint8_t& b = m_blocks[size_t((py >> 2) * (Size / 4) + (px >> 2)) * 16 + (py & 3) * 2 + ((px & 3) >> 1)];
            const uint8_t a = uint8_t((alpha[row * pitch + col] * 15 + 127) / 255);
            b = px & 1 ? uint8_t((b & 0x0f) | a << 4) : uint8_t((b & 0xf0) | a);
        }
    ++m_version;
    return true;
}

uint32_t Atlas::alphaAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= Size || y >= Size)
        return 0;
    const uint8_t b = m_blocks[size_t((y >> 2) * (Size / 4) + (x >> 2)) * 16 + (y & 3) * 2 + ((x & 3) >> 1)];
    return (x & 1 ? b >> 4 : b & 15) * 17u;
}

// ---- Icons ----

namespace
{

struct Point
{
    float x, y;
};

// Distance to a line segment.
float segment(Point p, Point a, Point b)
{
    const float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
    float t = l > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}

float ring(Point p, Point c, float rx, float ry)
{
    const float d = std::hypot((p.x - c.x) / rx, (p.y - c.y) / ry);
    return std::fabs(d - 1.0f) * std::min(rx, ry);
}

bool box(Point p, float x0, float y0, float x1, float y1)
{
    return p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1;
}

// Whether an icon covers a point of its 40 by 40 units.
bool covers(Icon icon, Point p)
{
    switch (icon)
    {
    case Icon::Online:
        return std::hypot(p.x - 20, p.y - 20) < 16.2f
            && (ring(p, { 20, 20 }, 15, 15) < 1.2f || ring(p, { 20, 20 }, 6.5f, 15) < 1.0f
                || std::fabs(p.x - 20) < 1.0f || std::fabs(p.y - 20) < 1.0f
                || ring(p, { 20, 2 }, 17, 9) < 0.9f || ring(p, { 20, 38 }, 17, 9) < 0.9f);
    case Icon::Circuit:
        return (ring(p, { 20, 20 }, 15, 10) < 2.4f && (p.y < 20 || std::fabs(p.x - 20) > 3.6f))
            || (std::fabs(p.x - 20) < 1.4f && std::fabs(p.y - 30) < 5);
    case Icon::Sprint:
        return (p.x > 8 && std::hypot(p.x - 8, p.y - 31) < 4) || std::hypot(p.x - 8, p.y - 31) < 4
            || segment(p, { 8, 31 }, { 17, 22 }) < 1.6f || segment(p, { 17, 22 }, { 22, 27 }) < 1.6f
            || segment(p, { 22, 27 }, { 29, 19 }) < 1.6f || segment(p, { 29, 4 }, { 29, 20 }) < 1.3f
            || (box(p, 17, 4, 29, 13) && (int((p.x - 17) / 4) + int((p.y - 4) / 3)) % 2 == 0);
    case Icon::StreetX:
        return segment(p, { 9, 8 }, { 31, 32 }) < 2.6f
            || (segment(p, { 31, 8 }, { 9, 32 }) < 2.6f && segment(p, { 9, 8 }, { 31, 32 }) > 4.2f);
    case Icon::Drag:
    {
        for (int i = 0; i < 3; ++i)
            if (std::hypot(p.x - 12, p.y - (10 + 10 * i)) < 3.6f || std::hypot(p.x - 28, p.y - (10 + 10 * i)) < 3.6f)
                return true;
        return box(p, 19, 4, 21, 36);
    }
    case Icon::Drift:
    {
        const float far = std::hypot(p.x - 36, p.y - 34), turn = std::atan2(34 - p.y, 36 - p.x);
        const bool mark = std::fabs(far - 18) < 1.7f || std::fabs(far - 28) < 1.7f;
        return (mark && turn > -0.1f && turn < 1.45f && std::fmod(turn + 0.2f, 0.36f) < 0.24f)
            || segment(p, { 27, 8 }, { 35, 5 }) < 1.5f || segment(p, { 27, 18 }, { 35, 15 }) < 1.5f;
    }
    case Icon::Url:
        return (p.y >= 6 && p.y < 21 && std::fabs(p.x - 20) < 9 - (p.y > 14 ? (p.y - 14) * 0.9f : 0))
            || (ring(p, { 11, 11 }, 4.5f, 4.5f) < 1.2f && p.x < 12) || (ring(p, { 29, 11 }, 4.5f, 4.5f) < 1.2f && p.x > 28)
            || box(p, 18.4f, 20, 21.6f, 30) || box(p, 13, 30, 27, 34);
    case Icon::White:
        return true;
    case Icon::Slant:
        return p.x + p.y < 40;
    case Icon::Tick:
        return segment(p, { 6, 21 }, { 16, 31 }) < 3 || segment(p, { 16, 31 }, { 34, 9 }) < 3;
    case Icon::Cross:
        return segment(p, { 8, 8 }, { 32, 32 }) < 3 || segment(p, { 32, 8 }, { 8, 32 }) < 3;
    case Icon::Dot:
        return std::hypot(p.x - 20, p.y - 20) < 16;
    case Icon::Star:
    {
        bool in = false;
        for (int i = 0, j = 9; i < 10; j = i++)
        {
            const float a = 3.14159265f * (0.2f * float(i) - 0.5f), b = 3.14159265f * (0.2f * float(j) - 0.5f);
            const float ra = i % 2 ? 7.5f : 18.0f, rb = j % 2 ? 7.5f : 18.0f;
            const Point u = { 20 + ra * std::cos(a), 21 + ra * std::sin(a) }, v = { 20 + rb * std::cos(b), 21 + rb * std::sin(b) };
            if ((u.y > p.y) != (v.y > p.y) && p.x < (v.x - u.x) * (p.y - u.y) / (v.y - u.y) + u.x)
                in = !in;
        }
        return in;
    }
    case Icon::Gauge:
    {
        const float t = std::atan2(GaugeY - p.y, p.x - GaugeX) * 57.29578f;
        return std::fabs(std::hypot(p.x - GaugeX, p.y - GaugeY) - GaugeR) < 1.8f && t >= GaugeFrom && t <= GaugeTo;
    }
    default:
        return false;
    }
}

}

std::vector<uint8_t> drawIcon(Icon icon)
{
    std::vector<uint8_t> out(IconPixels * IconPixels);
    const int Samples = 4;
    for (int y = 0; y < IconPixels; ++y)
        for (int x = 0; x < IconPixels; ++x)
        {
            int in = 0;
            for (int s = 0; s < Samples * Samples; ++s)
                in += covers(icon, { (x + (s % Samples + 0.5f) / Samples) * 40 / IconPixels,
                                     (y + (s / Samples + 0.5f) / Samples) * 40 / IconPixels });
            out[size_t(y) * IconPixels + x] = uint8_t(in * 255 / (Samples * Samples));
        }
    return out;
}

std::vector<uint8_t> drawCorner()
{
    std::vector<uint8_t> out(CornerPixels * CornerPixels);
    const int Samples = 8;
    for (size_t p = 0; p < out.size(); ++p)
    {
        int in = 0;
        for (int s = 0; s < Samples * Samples; ++s)
            in += std::hypot(CornerPixels - (int(p) % CornerPixels + (s % Samples + 0.5f) / Samples),
                             CornerPixels - (int(p) / CornerPixels + (s / Samples + 0.5f) / Samples)) < CornerPixels;
        out[p] = uint8_t(in * 255 / (Samples * Samples));
    }
    return out;
}

// ---- Glyphs ----

Glyphs::Glyphs(GlyphSource& source) : m_source(source)
{
    addIcons();
}

void Glyphs::addIcon(int icon)
{
    const IconBitmap& given = m_given[icon];
    const bool own = given.alpha.empty();
    Cell c = { Cell::Ready, 0, 0, own ? IconPixels : given.width, own ? IconPixels : given.height, 0, 0, 0 };
    if (m_atlas.add(c.width, c.height, own ? drawIcon(Icon(icon)).data() : given.alpha.data(), c.width, &c.x, &c.y))
        m_icons[icon] = c;
}

void Glyphs::addIcons()
{
    for (int i = 0; i < int(Icon::Count); ++i)
        addIcon(i);
    m_corner = { Cell::Ready, 0, 0, CornerPixels, CornerPixels, 0, 0, 0 };
    m_atlas.add(CornerPixels, CornerPixels, drawCorner().data(), CornerPixels, &m_corner.x, &m_corner.y);
}

void Glyphs::setIcon(Icon icon, const IconBitmap& bitmap)
{
    m_given[int(icon)] = bitmap;
    addIcon(int(icon));
}

// Begins the atlas again: every character is asked for as it is next used.
void Glyphs::restart()
{
    m_atlas.clear();
    m_cells.clear();
    m_full = false;
    ++m_generation;
    addIcons();
}

const Glyphs::Cell& Glyphs::cell(uint32_t code)
{
    auto found = m_cells.find(code);
    if (found == m_cells.end())
    {
        found = m_cells.emplace(code, Cell{ Cell::Waiting, 0, 0, 0, 0, 0, 0, m_source.lineHeight() * 28 }).first;
        m_source.request(code);
    }
    return found->second;
}

// The character's cell, or the question mark's when the font lacks it.
const Glyphs::Cell& Glyphs::shown(uint32_t code)
{
    const Cell& c = cell(code);
    return c.state == Cell::Missing && code != '?' ? cell('?') : c;
}

bool Glyphs::update()
{
    ++m_updates;
    if (m_full && m_updates - m_restarted >= RestartUpdates)
    {
        m_restarted = m_updates;
        restart();
        return true;
    }
    m_drawn.clear();
    m_source.collect(&m_drawn);
    for (const GlyphBitmap& g : m_drawn)
    {
        Cell& c = m_cells[g.code];
        c = { g.ok ? Cell::Ready : Cell::Missing, 0, 0, g.width, g.height, g.left, g.top, g.advance64 };
        if (g.ok && g.width && g.height && !m_atlas.add(g.width, g.height, g.alpha.data(), g.width, &c.x, &c.y))
        {
            c.width = c.height = 0;
            m_full = true;
        }
    }
    return !m_drawn.empty();
}

void Glyphs::warm(const char* utf8)
{
    while (const uint32_t code = pf::ime::nextUtf8(&utf8))
        cell(code);
}

float Glyphs::width(const std::string& utf8, float scale)
{
    int pen = 0;
    const char* p = utf8.c_str();
    while (const uint32_t code = pf::ime::nextUtf8(&p))
        pen += shown(code).advance64;
    return float(pen) * scale / 64.0f;
}

std::vector<std::string> Glyphs::wrap(const std::string& utf8, float width, float scale)
{
    std::vector<std::string> lines;
    const int room = int(width * 64.0f / scale);
    const char* start = utf8.c_str();
    const char* space = nullptr;
    const char* p = start;
    int pen = 0;
    while (*p)
    {
        const char* at = p;
        const uint32_t code = pf::ime::nextUtf8(&p);
        const int w = shown(code).advance64;
        if (pen + w > room && at > start)
        {
            const char* cut = space ? space : at;
            lines.emplace_back(start, cut);
            start = p = space ? space + 1 : at;
            space = nullptr;
            pen = 0;
            continue;
        }
        if (code == ' ')
            space = at;
        pen += w;
    }
    if (*start)
        lines.emplace_back(start);
    return lines;
}

std::string Glyphs::fit(const std::string& utf8, float room, float scale)
{
    if (width(utf8, scale) <= room)
        return utf8;
    const float dots = width("...", scale);
    const char* p = utf8.c_str();
    const char* end = p;
    float pen = 0;
    while (const uint32_t code = pf::ime::nextUtf8(&p))
    {
        pen += float(shown(code).advance64) * scale / 64.0f;
        if (pen + dots > room)
            break;
        end = p;
    }
    return std::string(utf8.c_str(), end) + "...";
}

// ---- Draw list ----

void DrawList::add(const Glyphs::Cell& c, float x0, float y0, float x1, float y1, uint32_t color)
{
    const float s = 1.0f / Atlas::Size;
    m_quads.push_back({ x0, y0, x1, y1, c.x * s, c.y * s, (c.x + c.width) * s, (c.y + c.height) * s, color });
}

void DrawList::fill(const Area& a, uint32_t color)
{
    Glyphs::Cell c = m_glyphs.icon(Icon::White);
    c.x += c.width / 2 - 1;
    c.y += c.height / 2 - 1;
    c.width = c.height = 2;
    add(c, a.x0, a.y0, a.x1, a.y1, color);
}

void DrawList::bar(const Area& a, uint32_t color)
{
    const float slant = std::min((a.y1 - a.y0) / 2, 14.0f);
    const float x = std::floor(a.x1 - slant + 0.5f);
    fill({ a.x0, a.y0, x, a.y1 }, color);
    Glyphs::Cell c = m_glyphs.icon(Icon::Slant);
    ++c.x;
    ++c.y;
    c.width -= 2;
    c.height -= 2;
    add(c, x, a.y0, a.x1, a.y1, color);
}

void DrawList::rounded(const Area& a, uint32_t color)
{
    const float r = CornerPixels;
    const Glyphs::Cell c = m_glyphs.corner();
    const auto corner = [&](float x, float y, bool right, bool low) {
        add(c, x, y, x + r, y + r, color);
        pf::render::OverlayQuad& q = m_quads.back();
        if (right)
            std::swap(q.u0, q.u1);
        if (low)
            std::swap(q.v0, q.v1);
    };
    fill({ a.x0 + r, a.y0, a.x1 - r, a.y1 }, color);
    fill({ a.x0, a.y0 + r, a.x0 + r, a.y1 - r }, color);
    fill({ a.x1 - r, a.y0 + r, a.x1, a.y1 - r }, color);
    corner(a.x0, a.y0, false, false);
    corner(a.x1 - r, a.y0, true, false);
    corner(a.x0, a.y1 - r, false, true);
    corner(a.x1 - r, a.y1 - r, true, true);
}

void DrawList::icon(Icon icon, const Area& a, uint32_t color)
{
    const Glyphs::Cell& c = m_glyphs.icon(icon);
    const float scale = std::min((a.x1 - a.x0) / float(c.width), (a.y1 - a.y0) / float(c.height));
    const float w = c.width * scale, h = c.height * scale;
    const float x = (a.x0 + a.x1 - w) / 2, y = (a.y0 + a.y1 - h) / 2;
    add(c, x, y, x + w, y + h, color);
}

#ifdef DEV_TOOLS
bool DrawList::keepLabels = false;

void DrawList::label(const std::string& utf8, float x, float top, float scale, float end)
{
    if (keepLabels && !utf8.empty())
        m_labels.push_back({ utf8, { x, top, end, top + m_glyphs.lineHeight(scale) } });
}
#endif

float DrawList::text(const std::string& utf8, float x, float top, float scale, uint32_t color)
{
    const float end = put(utf8, x, top, scale, color, 0);
#ifdef DEV_TOOLS
    label(utf8, x, top, scale, end);
#endif
    return end;
}

float DrawList::edged(const std::string& utf8, float x, float top, float scale, uint32_t color)
{
    put(utf8, x, top, scale, TextShadow, 1);
    const float end = put(utf8, x, top, scale, color, 0);
#ifdef DEV_TOOLS
    label(utf8, x, top, scale, end);
#endif
    return end;
}

float DrawList::put(const std::string& utf8, float x, float top, float scale, uint32_t color, float shift)
{
    const float baseline = std::floor(top + m_glyphs.ascent(scale) + 0.5f) + shift;
    float pen = std::floor(x + 0.5f) + shift;
    const char* p = utf8.c_str();
    while (const uint32_t code = pf::ime::nextUtf8(&p))
    {
        const Glyphs::Cell* c = &m_glyphs.cell(code);
        if (c->state == Glyphs::Cell::Missing && code != '?')
            c = &m_glyphs.cell('?');
        if (c->state == Glyphs::Cell::Ready && c->width && c->x)
        {
            const float left = scale == 1.0f ? std::floor(pen + c->left + 0.5f) : pen + c->left * scale;
            const float up = scale == 1.0f ? baseline - c->top : baseline - c->top * scale;
            add(*c, left, up, left + c->width * scale, up + c->height * scale, color);
        }
        pen += float(c->advance64) * scale / 64.0f;
    }
    return pen;
}

}}

#endif
