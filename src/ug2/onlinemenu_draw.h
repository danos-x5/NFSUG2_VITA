// Online menu: glyph atlas, text measuring and the list of quads it draws as one batch. Host tested.
#ifndef UG2_ONLINEMENU_DRAW_H_
#define UG2_ONLINEMENU_DRAW_H_

#ifdef DEV_SETTINGS

#include <platform/overlay.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ug2 { namespace onlinemenu {

struct Area
{
    float x0, y0, x1, y1;       // display pixels
    bool contains(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// The small boxes: SHOW_CASE_BACKING of HUD_SingleRace.fng (docs/online-menu-plan.md). The open pages, over the speedometer.
const uint32_t Backing = 0x6d000000u, PageFill = 0xd9000000u;
const uint32_t TextColor = 0xffc0c0c0u, AccentColor = 0xffcaf48au, DimColor = 0xff909090u,
               WarnColor = 0xfff0b060u, RowColor = 0x50000000u, PageRow = 0x10ffffffu, RuleColor = 0x50c0c0c0u,
               YesColor = 0xff2fb84au, NoColor = 0xffe5403au;
// Chat by scope: this lobby, global, event.
const uint32_t LobbyChat = 0xff6cb4ffu, GlobalChat = 0xffff6a60u, EventChat = 0xffffa53du, TextShadow = 0xe0000000u;
// The bank balance background's corner: 8.75 texels of SHOW_CASE_BACKING, at 1.105 by 1.133 px each.
const int CornerPixels = 10;

// A drawn character, 8-bit coverage.
struct GlyphBitmap
{
    uint32_t code;
    bool     ok;                // false: the font lacks it
    int      width, height;
    int      left, top;         // from the pen; top above the baseline
    int      advance64;
    std::vector<uint8_t> alpha; // width a row
};

// Draws characters, at once or on a thread of its own.
class GlyphSource
{
public:
    virtual ~GlyphSource() {}
    virtual bool ready() = 0;           // ascent and lineHeight are known
    virtual int  ascent() = 0;
    virtual int  lineHeight() = 0;
    virtual void request(uint32_t code) = 0;
    // Adds what is drawn since the last call.
    virtual void collect(std::vector<GlyphBitmap>* out) = 0;
};

// The bundled Noto Sans subset: ASCII, accents dropped.
GlyphSource& bundledFont();
bool bundledGlyph(uint32_t code, GlyphBitmap* out);
int  bundledAscent();
int  bundledLineHeight();
// The ASCII letter of an accented Latin one, 0 for none.
uint32_t plainLetter(uint32_t code);

// The batch's texture as BC2: white, 4-bit alpha, cells on shelves.
class Atlas
{
public:
    static const int Size = 512;
    Atlas();
    // False when it is full.
    bool add(int width, int height, const uint8_t* alpha, int pitch, int* x, int* y);
    void clear();
    const std::vector<uint8_t>& blocks() const { return m_blocks; }
    uint32_t alphaAt(int x, int y) const;       // 0..255
    uint32_t version() const { return m_version; }

private:
    struct Shelf
    {
        int y, height, used;
    };
    std::vector<uint8_t> m_blocks;
    std::vector<Shelf>   m_shelves;
    int      m_bottom = 0;
    uint32_t m_version = 0;
};

enum class Icon : uint8_t { Online, Circuit, Sprint, StreetX, Drag, Drift, Url, White, Slant, Tick, Cross, Dot, Star, Gauge, Count };
// The gauge's arc, degrees anticlockwise from the right: its centre and radius in the icon's 40 units.
const float GaugeFrom = 10, GaugeTo = 170, GaugeX = 20, GaugeY = 28, GaugeR = 16;
const int IconPixels = 40;

// Coverage of an icon of our own, IconPixels square.
std::vector<uint8_t> drawIcon(Icon icon);
// The rounded box's top left corner, CornerPixels square.
std::vector<uint8_t> drawCorner();

struct IconBitmap
{
    int width = 0, height = 0;
    std::vector<uint8_t> alpha;
};

// Characters and icons in the atlas; measures text.
class Glyphs
{
public:
    explicit Glyphs(GlyphSource& source);
    struct Cell
    {
        enum State : uint8_t { Waiting, Missing, Ready } state;
        int x, y, width, height, left, top, advance64;
    };
    bool ready() { return m_source.ready(); }
    float ascent(float scale) { return float(m_source.ascent()) * scale; }
    float lineHeight(float scale) { return float(m_source.lineHeight()) * scale; }
    // Takes what the source drew; true when text changed.
    bool update();
    const Cell& cell(uint32_t code);
    const Cell& icon(Icon icon) { return m_icons[int(icon)]; }
    const Cell& corner() { return m_corner; }
    // In the drawn one's place from now on.
    void setIcon(Icon icon, const IconBitmap& bitmap);
    void warm(const char* utf8);

    float width(const std::string& utf8, float scale);
    // Lines of at most width pixels, broken at spaces.
    std::vector<std::string> wrap(const std::string& utf8, float width, float scale);
    // The text, or its start and "..." within width.
    std::string fit(const std::string& utf8, float width, float scale);

    const Atlas& atlas() const { return m_atlas; }
    // Counts the atlases begun after a full one.
    uint32_t generation() const { return m_generation; }

private:
    const Cell& shown(uint32_t code);
    void addIcon(int icon);
    void addIcons();
    void restart();

    GlyphSource& m_source;
    Atlas        m_atlas;
    Cell         m_icons[int(Icon::Count)], m_corner;
    IconBitmap   m_given[int(Icon::Count)];
    std::unordered_map<uint32_t, Cell> m_cells;
    std::vector<GlyphBitmap> m_drawn;
    static const uint32_t RestartUpdates = 300;
    bool         m_full = false;
    uint32_t     m_updates = RestartUpdates, m_restarted = 0;
    uint32_t     m_generation = 0;
};

// What one picture of the menu is made of.
class DrawList
{
public:
    explicit DrawList(Glyphs& glyphs) : m_glyphs(glyphs) {}
    void fill(const Area& area, uint32_t color);
    // A bar whose right end slants, as the bank balance's.
    void bar(const Area& area, uint32_t color);
    // A box with the bank balance background's corners.
    void rounded(const Area& area, uint32_t color);
    // Within the area, as wide for its height as it was drawn.
    void icon(Icon icon, const Area& area, uint32_t color);
    // Returns where the pen ends; top is the line's top.
    float text(const std::string& utf8, float x, float top, float scale, uint32_t color);
    // With a dark edge, for text on the bare scene.
    float edged(const std::string& utf8, float x, float top, float scale, uint32_t color);
    Glyphs& glyphs() { return m_glyphs; }
    const std::vector<pf::render::OverlayQuad>& quads() const { return m_quads; }
#ifdef DEV_TOOLS
    struct Label
    {
        std::string text;
        Area area;
    };
    const std::vector<Label>& labels() const { return m_labels; }     // remote console
    static bool keepLabels;             // the remote console is on
    void clear() { m_quads.clear(); m_labels.clear(); }
#else
    void clear() { m_quads.clear(); }
#endif

private:
    void add(const Glyphs::Cell& cell, float x0, float y0, float x1, float y1, uint32_t color);
    float put(const std::string& utf8, float x, float top, float scale, uint32_t color, float shift);
    Glyphs& m_glyphs;
    std::vector<pf::render::OverlayQuad> m_quads;
#ifdef DEV_TOOLS
    std::vector<Label> m_labels;
    void label(const std::string& utf8, float x, float top, float scale, float end);
#endif
};

}}

#endif

#endif
