// Drawing of Settings and the start-up screen, styled like VitaShell's settings: dark background, centred headings,
// labels left of centre, values right of it, a green selection bar.

#include "cfgui.h"
#include "../roam/username.h"
#include "../roam/xyzphrase.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ug2 { namespace cfgui {

#ifdef DEV_TOOLS
void (*g_textSink)(int x, int y, int width, int height, const std::string& text) = nullptr;
#endif

using pf::Setting;
using pf::SettingType;

namespace
{

uint32_t rgb(uint32_t r, uint32_t g, uint32_t b)
{
    return 0xff000000u | (b << 16) | (g << 8) | r;
}

const uint32_t Background = rgb(0x14, 0x15, 0x17);
const uint32_t Panel      = rgb(0x26, 0x28, 0x2b);
const uint32_t Rule       = rgb(0x3a, 0x3d, 0x42);
const uint32_t White      = rgb(0xff, 0xff, 0xff);
const uint32_t Label      = rgb(0xc8, 0xcb, 0xd0);
const uint32_t Grey       = rgb(0x8c, 0x91, 0x99);
const uint32_t DarkGrey   = rgb(0x5a, 0x5e, 0x66);
const uint32_t Green      = rgb(0x8b, 0xe3, 0x8b);
const uint32_t Bar        = rgb(0x2f, 0x6e, 0x3e);
const uint32_t OnBar      = rgb(0xd8, 0xf0, 0xdc);
const uint32_t Missing    = rgb(0xe0, 0xa0, 0x90);
const uint32_t Orange     = rgb(0xff, 0xa5, 0x3a);
const uint32_t CrossBlue  = rgb(0x8f, 0xb0, 0xff);
const uint32_t CircleRed  = rgb(0xff, 0x78, 0x78);
const uint32_t SquarePink = rgb(0xf0, 0x9c, 0xd8);
const uint32_t TriGreen   = rgb(0x6c, 0xd8, 0xb0);

const int HeaderHeight = 64;
const int ListTop = 76;
const int RowHeight = 26;
const int VisibleRows = 11;
const int DescriptionTop = 374;
const int ConfigDescriptionLines = 2;
const int HintsTop = 446;
const int PanelLineHeight = 21;
const int PathTop = HintsTop - 25;     // the file line, right-justified below the description
const int ButtonsTop = 484;
const int ButtonHeight = 38;
const int Centre = Width / 2;
const int PopupWidth = 620;
const int PopupHeight = 190;
const int PopupText = PopupWidth - 48;

enum class Face { Cross, Circle, Square, Triangle };

float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

}

// Anti-aliased drawing into a canvas: shapes by signed distance, text from a Font.
struct Configurator::Painter
{
    Canvas& c;
    const Font& font;

    void blend(int x, int y, uint32_t color, float a)
    {
        if (x < 0 || y < 0 || x >= c.width || y >= c.height || a <= 0.0f)
            return;
        uint32_t& d = c.pixels[size_t(y) * c.stride + x];
        if (a >= 1.0f)
        {
            d = color | 0xff000000u;
            return;
        }
        const uint32_t ia = uint32_t(a * 256.0f);
        uint32_t out = 0xff000000u;
        for (int s = 0; s < 24; s += 8)
        {
            const uint32_t dc = (d >> s) & 0xff, sc = (color >> s) & 0xff;
            out |= ((dc * (256 - ia) + sc * ia) >> 8) << s;
        }
        d = out;
    }

    void rect(int x, int y, int w, int h, uint32_t color)
    {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(c.width, x + w), y1 = std::min(c.height, y + h);
        for (int yy = y0; yy < y1; ++yy)
            std::fill(c.pixels + size_t(yy) * c.stride + x0, c.pixels + size_t(yy) * c.stride + std::max(x0, x1), color);
    }

    // Fills where sd < 0, blending one edge pixel.
    template< class F >
    void shape(float bx0, float by0, float bx1, float by1, uint32_t color, F sd)
    {
        for (int y = int(std::floor(by0)) - 1; y <= int(std::ceil(by1)); ++y)
            for (int x = int(std::floor(bx0)) - 1; x <= int(std::ceil(bx1)); ++x)
                blend(x, y, color, clamp01(0.5f - sd(x + 0.5f, y + 0.5f)));
    }

    void roundRect(float x, float y, float w, float h, float r, uint32_t color)
    {
        const float cx = x + w / 2, cy = y + h / 2, hx = w / 2 - r, hy = h / 2 - r;
        shape(x, y, x + w, y + h, color, [=](float px, float py) {
            const float qx = std::fabs(px - cx) - hx, qy = std::fabs(py - cy) - hy;
            const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
            return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
        });
    }

    void circle(float cx, float cy, float r, uint32_t color)
    {
        shape(cx - r, cy - r, cx + r, cy + r, color, [=](float px, float py) {
            return std::hypot(px - cx, py - cy) - r;
        });
    }

    void ring(float cx, float cy, float r, float width, uint32_t color)
    {
        shape(cx - r, cy - r, cx + r, cy + r, color, [=](float px, float py) {
            return std::fabs(std::hypot(px - cx, py - cy) - (r - width / 2)) - width / 2;
        });
    }

    void segment(float ax, float ay, float bx, float by, float width, uint32_t color)
    {
        const float r = width / 2;
        shape(std::min(ax, bx) - r, std::min(ay, by) - r, std::max(ax, bx) + r, std::max(ay, by) + r, color,
              [=](float px, float py) {
                  const float dx = bx - ax, dy = by - ay;
                  const float t = clamp01(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy));
                  return std::hypot(px - ax - t * dx, py - ay - t * dy) - r;
              });
    }

    void triangle(float ax, float ay, float bx, float by, float qx, float qy, uint32_t color)
    {
        const float xs[3] = { ax, bx, qx }, ys[3] = { ay, by, qy };
        const float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
        shape(std::min({ ax, bx, qx }), std::min({ ay, by, qy }), std::max({ ax, bx, qx }), std::max({ ay, by, qy }),
              color, [&](float px, float py) {
                  float inside = -1e9f;
                  for (int e = 0; e < 3; ++e)
                  {
                      const float ex = xs[(e + 1) % 3] - xs[e], ey = ys[(e + 1) % 3] - ys[e];
                      const float cross = (ex * (py - ys[e]) - ey * (px - xs[e])) / std::hypot(ex, ey);
                      inside = std::max(inside, area > 0 ? -cross : cross);
                  }
                  return inside;
              });
    }

    int textWidth(const std::string& s, FontSize size) const
    {
        int pen = 0;
        Glyph g;
        for (unsigned char ch : s)
            if (font.glyph(size, ch, &g) || font.glyph(size, '?', &g))
                pen += g.advance64;
        return (pen + 32) >> 6;
    }

    // y is the top of the line; returns the width.
    int text(int x, int y, const std::string& s, uint32_t color, FontSize size)
    {
#ifdef DEV_TOOLS
        if (g_textSink && !s.empty())
            g_textSink(x, y, textWidth(s, size), font.ascent(size) * 4 / 3, s);
#endif
        int pen = x << 6;
        const int baseline = y + font.ascent(size);
        Glyph g;
        for (unsigned char ch : s)
        {
            if (!font.glyph(size, ch, &g) && !font.glyph(size, '?', &g))
                continue;
            const int gx = ((pen + 32) >> 6) + g.left, gy = baseline - g.top;
            for (int row = 0; row < g.height; ++row)
            {
                const uint8_t* line = g.alpha + row * g.pitch;
                for (int col = 0; col < g.width; ++col)
                {
                    const int a = g.bits == 8 ? line[col] : ((line[col >> 1] >> ((col & 1) ? 0 : 4)) & 15) * 17;
                    if (a)
                        blend(gx + col, gy + row, color, a / 255.0f);
                }
            }
            pen += g.advance64;
        }
        return ((pen + 32) >> 6) - x;
    }

    void centred(int y, const std::string& s, uint32_t color, FontSize size)
    {
        text((c.width - textWidth(s, size)) / 2, y, s, color, size);
    }

    void face(float cx, float cy, float r, Face kind)
    {
        circle(cx, cy, r, rgb(0x33, 0x36, 0x3b));
        const float s = r * 0.42f, w = std::max(1.6f, r * 0.17f);
        switch (kind)
        {
        case Face::Cross:
            segment(cx - s, cy - s, cx + s, cy + s, w, CrossBlue);
            segment(cx - s, cy + s, cx + s, cy - s, w, CrossBlue);
            break;
        case Face::Circle:
            ring(cx, cy, s * 1.2f, w, CircleRed);
            break;
        case Face::Square:
            segment(cx - s, cy - s, cx + s, cy - s, w, SquarePink);
            segment(cx + s, cy - s, cx + s, cy + s, w, SquarePink);
            segment(cx + s, cy + s, cx - s, cy + s, w, SquarePink);
            segment(cx - s, cy + s, cx - s, cy - s, w, SquarePink);
            break;
        case Face::Triangle:
            segment(cx, cy - s * 1.15f, cx + s * 1.1f, cy + s * 0.75f, w, TriGreen);
            segment(cx + s * 1.1f, cy + s * 0.75f, cx - s * 1.1f, cy + s * 0.75f, w, TriGreen);
            segment(cx - s * 1.1f, cy + s * 0.75f, cx, cy - s * 1.15f, w, TriGreen);
            break;
        }
    }

    // A START, L or R badge; returns its width.
    int badge(int x, int y, const std::string& label, int height)
    {
        const int w = std::max(height + 4, textWidth(label, FontSmall) + 14);
        roundRect(x, y, w, height, height / 2.0f, rgb(0x3a, 0x3d, 0x42));
        text(x + (w - textWidth(label, FontSmall)) / 2, y + (height - 22) / 2, label, White, FontSmall);
        return w;
    }

    void dpad(float cx, float cy, bool vertical)
    {
        const uint32_t lit = White, unlit = DarkGrey;
        const float a = 6.5f, t = 2.6f;
        roundRect(cx - t, cy - a - t + 0.5f, 2 * t, a + t - 1.5f, 1.2f, vertical ? lit : unlit);
        roundRect(cx - t, cy + 1.0f, 2 * t, a + t - 1.5f, 1.2f, vertical ? lit : unlit);
        roundRect(cx - a - t + 0.5f, cy - t, a + t - 1.5f, 2 * t, 1.2f, vertical ? unlit : lit);
        roundRect(cx + 1.0f, cy - t, a + t - 1.5f, 2 * t, 1.2f, vertical ? unlit : lit);
    }

    void fileIcon(float x, float y)
    {
        const uint32_t c = DarkGrey;
        segment(x + 1, y + 2, x + 8, y + 2, 1.4f, c);
        segment(x + 8, y + 2, x + 12, y + 6, 1.4f, c);
        segment(x + 12, y + 6, x + 12, y + 17, 1.4f, c);
        segment(x + 12, y + 17, x + 1, y + 17, 1.4f, c);
        segment(x + 1, y + 17, x + 1, y + 2, 1.4f, c);
        segment(x + 8, y + 2, x + 8, y + 6, 1.2f, c);
        segment(x + 8, y + 6, x + 12, y + 6, 1.2f, c);
    }

    void stickIcon(float cx, float cy)
    {
        ring(cx, cy, 8.5f, 1.6f, DarkGrey);
        circle(cx, cy, 4.5f, White);
    }

    void arrow(float x, float cy, bool right, uint32_t color)
    {
        const float w = 6.0f, h = 10.0f;
        if (right)
            triangle(x, cy - h / 2, x + w, cy, x, cy + h / 2, color);
        else
            triangle(x + w, cy - h / 2, x, cy, x + w, cy + h / 2, color);
    }

    void tick(float cx, float cy, float r, uint32_t color)
    {
        segment(cx - r, cy, cx - r * 0.3f, cy + r * 0.7f, 2.6f, color);
        segment(cx - r * 0.3f, cy + r * 0.7f, cx + r, cy - r * 0.8f, 2.6f, color);
    }

    void cross(float cx, float cy, float r, uint32_t color)
    {
        segment(cx - r * 0.8f, cy - r * 0.8f, cx + r * 0.8f, cy + r * 0.8f, 2.6f, color);
        segment(cx - r * 0.8f, cy + r * 0.8f, cx + r * 0.8f, cy - r * 0.8f, 2.6f, color);
    }

    void darken()
    {
        for (int y = 0; y < c.height; ++y)
        {
            uint32_t* row = c.pixels + size_t(y) * c.stride;
            for (int x = 0; x < c.width; ++x)
                row[x] = 0xff000000u | ((row[x] >> 1) & 0x007f7f7fu);
        }
    }
};

namespace
{

std::string clip(const std::string& text, size_t chars)
{
    return text.size() <= chars ? text : text.substr(0, chars - 3) + "...";
}

// The Online tab names its keys in words.
std::string rowLabel(const Setting& s)
{
    if (!strcmp(s.key, "startup_update_check"))
        return "Run startup update check";
    if (!strcmp(s.key, "online_features"))
        return "Online features";
#ifdef NFSU_XYZ_ACCOUNTS
    if (!strcmp(s.key, "cloud_saves"))
        return "Use Cloud Saves";
#endif
    return s.key;
}

// The description panel's text, longer for some Online rows.
std::string rowHelp(const Setting& s)
{
#ifdef NFSU_XYZ_ACCOUNTS
    if (!strcmp(s.key, "cloud_saves"))
        return CloudSavesHelp;
#endif
    return s.description;
}

int firstVisible(int selection, int count, int visible = VisibleRows)
{
    return std::max(0, std::min(selection - visible / 2, count - visible));
}

std::vector<std::string> wrap(const Configurator::Painter& p, const std::string& text, int width, FontSize size)
{
    std::vector<std::string> lines;
    std::string current;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t end = text.find_first_of(" \n", pos);
        if (end == std::string::npos)
            end = text.size();
        std::string word = text.substr(pos, end - pos);
        while (word.size() > 1 && p.textWidth(word, size) > width)
        {
            size_t fits = word.size() - 1;
            while (fits > 1 && p.textWidth(word.substr(0, fits), size) > width)
                --fits;
            const size_t slash = word.rfind('/', fits - 1);
            fits = slash != std::string::npos ? slash + 1 : fits;
            if (!current.empty())
                lines.push_back(current);
            current.clear();
            lines.push_back(word.substr(0, fits));
            word = word.substr(fits);
        }
        const std::string tried = current.empty() ? word : current + " " + word;
        if (!current.empty() && p.textWidth(tried, size) > width)
        {
            lines.push_back(current);
            current = word;
        }
        else
            current = tried;
        if (end < text.size() && text[end] == '\n')
        {
            lines.push_back(current);
            current.clear();
        }
        pos = end + 1;
    }
    if (!current.empty())
        lines.push_back(current);
    return lines;
}

void description(Configurator::Painter& p, const std::string& text, uint32_t color)
{
    const std::vector<std::string> lines = wrap(p, text, Width - 56, FontSmall);
    for (size_t l = 0; l < std::min<size_t>(2, lines.size()); ++l)
        p.text(28, DescriptionTop + 6 + int(l) * 20, lines[l], color, FontSmall);
}

}

Rect buttonRect(int which)
{
    const int w = 240, between = 20;
    return Rect{ (Width - 2 * w - between) / 2 + which * (w + between), ButtonsTop, w, ButtonHeight };
}

Rect choiceRect(int which)
{
    const int w = 190, h = 44, between = 40;
    return Rect{ (Width - 2 * w - between) / 2 + which * (w + between), (Height - 190) / 2 + 190 - h - 24, w, h };
}

Rect okRect(int)
{
    const Rect r = choiceRect(0);
    return Rect{ (Width - r.w) / 2, r.y, r.w, r.h };
}

void drawMessage(Canvas& canvas, const Font& font, const std::vector<std::string>& lines)
{
    Configurator::Painter p{ canvas, font };
    p.rect(0, 0, canvas.width, canvas.height, Background);
    std::vector<std::pair<std::string, bool>> shown;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const std::vector<std::string> parts = wrap(p, lines[i], Width - 80, FontNormal);
        if (parts.empty())
            shown.push_back({ std::string(), i == 0 });
        for (const std::string& part : parts)
            shown.push_back({ part, i == 0 });
    }
    int y = (Height - int(shown.size()) * 32) / 2;
    for (size_t i = 0; i < shown.size(); ++i, y += 32)
        p.centred(y, shown[i].first, shown[i].second ? White : Grey, FontNormal);
}

void Configurator::draw(Canvas& canvas, const Font& font) const
{
    Painter p{ canvas, font };
    p.rect(0, 0, canvas.width, canvas.height, Background);
    switch (m_screen)
    {
    case Screen::Manager:
        if (m_packUpdate.empty())
            drawManager(p);
        break;
    case Screen::ConfirmCancel:
        drawManager(p);
        drawPopup(p, "Any mod and configuration changes will not be saved");
        break;
    case Screen::ConfirmSave:
        drawManager(p);
        drawPopup(p, "Save these changes and start the game?");
        break;
    case Screen::Closed:
        break;
    case Screen::ConfirmDownload:
    case Screen::DownloadError:
    case Screen::UpdateError:
        drawManager(p);
        drawPopupFrame(p, popupLines(font), m_screen == Screen::ConfirmDownload);
        break;
    case Screen::Updating:
        drawManager(p);
        drawUpdating(p);
        break;
    case Screen::ConfirmActivate:
        drawManager(p);
        drawPopupFrame(p, wrap(p, "Activate online capabilities? This will make the changes listed.", PopupText,
                               FontNormal), true, "Activate");
        break;
    case Screen::Activating:
        drawManager(p);
        drawActivating(p);
        break;
    case Screen::ActivateError:
    {
        drawManager(p);
        std::vector<std::string> lines = wrap(p, m_error, PopupText, FontNormal);
        lines.resize(std::min<size_t>(lines.size(), m_errorDetail.empty() ? 3 : 2));
        drawPopupFrame(p, lines, true, "Try Again");
        if (!m_errorDetail.empty())
            p.centred((Height - PopupHeight) / 2 + 98, clip(m_errorDetail, 80), Missing, FontSmall);
        break;
    }
    case Screen::Keyboard:
        drawKeyboard(p);
        break;
    case Screen::NameChecking:
        drawManager(p);
        p.darken();
        p.roundRect((Width - PopupWidth) / 2, (Height - PopupHeight) / 2, PopupWidth, PopupHeight, 16, Panel);
        p.centred((Height - PopupHeight) / 2 + 60, m_keys, Green, FontNormal);
        p.centred((Height - PopupHeight) / 2 + 100, "Asking " + ServerName + "...", White, FontNormal);
        break;
    case Screen::NameResult:
        drawManager(p);
        drawNameResult(p);
        break;
    case Screen::AccountOffer:
    case Screen::AccountWorking:
    case Screen::AccountResult:
        drawManager(p);
        drawAccount(p);
        break;
    case Screen::Downloading:
        drawManager(p);
        drawProgress(p);
        break;
    case Screen::ConfirmStop:
        drawManager(p);
        drawProgress(p);
        drawPopupFrame(p, popupLines(font), true);
        break;
    }
}

void Configurator::drawManager(Painter& p) const
{
    const char* const names[] = { "Mods", "Config", "Online", "Update" };
    const int gap = 48, mark = 24;
    int widths[TabCount], total = 0;
    for (int t = 0; t < TabCount; ++t)
        total += widths[t] = p.textWidth(names[t], FontNormal);
    total += (TabCount - 1) * gap + mark;
    int x = Centre - total / 2;
    p.badge(x - 46, 19, "L", 24);
    p.badge(x + total + 18, 19, "R", 24);
    for (int t = 0; t < TabCount; ++t)
    {
        const bool active = int(m_tab) == t;
        if (t == int(Tab::Online))
        {
            if (onlineReady())
                p.tick(x + 8, 31, 8, Green);
            else
                p.cross(x + 8, 31, 8, CircleRed);
            x += mark;
        }
        p.text(x, 18, names[t], active ? White : Grey, FontNormal);
        if (active)
            p.roundRect(x - 4, 50, widths[t] + 8, 3, 1.5f, Green);
        x += widths[t] + gap;
    }
    const int changes = changeCount();
    if (changes)
    {
        const std::string note = std::to_string(changes) + (changes == 1 ? " change" : " changes");
        p.text(Width - 24 - p.textWidth(note, FontSmall), 22, note, Green, FontSmall);
    }
    p.rect(0, HeaderHeight, Width, 1, Rule);
    if (m_tab == Tab::Mods)
        drawModRows(p);
    else if (m_tab == Tab::Update)
        drawUpdate(p);
    else
        drawConfigRows(p);
    if (m_tab == Tab::Online)
        drawOnline(p);

    drawHints(p, true);
    const BottomRow row = bottomRow(p.font);
    if (!row.path.empty())
    {
        p.fileIcon(row.pathX, PathTop + 2);
        p.text(row.pathX + 18, PathTop, row.path, DarkGrey, FontSmall);
    }

    for (int b = 0; b < 2; ++b)
    {
        const Rect r = buttonRect(b);
        const int left = r.x, buttonWidth = r.w;
        const bool focused = onButtons() && m_buttonFocus == b;
        p.roundRect(left, ButtonsTop, buttonWidth, ButtonHeight, 10, focused ? Bar : Panel);
        const std::string label = b ? "Save and play" : "Cancel";
        const int iconWidth = b ? p.textWidth("START", FontSmall) + 14 : 22;
        const int contentX = left + (buttonWidth - iconWidth - 10 - p.textWidth(label, FontNormal)) / 2;
        if (b)
            p.badge(contentX, ButtonsTop + 6, "START", 26);
        else
            p.face(contentX + 11, ButtonsTop + ButtonHeight / 2.0f, 11, Face::Circle);
        p.text(contentX + iconWidth + 10, ButtonsTop + 6, label, White, FontNormal);
    }
}

int Configurator::drawHints(Painter& p, bool draw) const
{
    int x = 28;
    const float hy = HintsTop + 11;
    auto label = [&](int at, const char* text) {
        return draw ? p.text(at, HintsTop, text, Grey, FontSmall) : p.textWidth(text, FontSmall);
    };
    if (draw)
    {
        p.dpad(x + 9, hy, true);
        p.stickIcon(x + 31, hy);
    }
    x += label(x + 46, "Navigate") + 70;
    if (m_tab == Tab::Update)
    {
        if (updateState() != UpdateState::Available)
            return x;
        if (draw)
            p.face(x + 9, hy, 9, Face::Cross);
        return x + 24 + label(x + 24, "Download");
    }
    const bool config = m_tab != Tab::Mods;
    if (signInRow(selection()))
    {
        if (draw)
            p.face(x + 9, hy, 9, Face::Cross);
        return x + 24 + label(x + 24, usernameRow(selection()) ? "Change the username" : "Change the passphrase");
    }
    if (draw)
    {
        p.dpad(x + 9, hy, false);
        if (config)
            p.stickIcon(x + 31, hy);
    }
    x += label(x + (config ? 46 : 24), "Change") + (config ? 70 : 48);
    if (config)
    {
        if (draw)
            p.face(x + 9, hy, 9, Face::Square);
        x += label(x + 24, "Default") + 48;
    }
#ifndef DEV_SETTINGS
    if (!config)
#else
    if (m_tab != Tab::Online)
#endif
    {
        if (draw)
            p.face(x + 9, hy, 9, Face::Triangle);
        const bool shown = m_show[int(m_tab)];
        x += label(x + 24, config ? (shown ? "Hide dev settings" : "Show dev settings")
                                  : (shown ? "Hide unsupported" : "Show unsupported")) + 48;
    }
    const int badge = draw ? p.badge(x, HintsTop, "SELECT", 22) : p.textWidth("SELECT", FontSmall) + 14;
    const bool flash = m_nowUs < m_flashUntil;
    const char* text = flash ? "Set to default" : "Change all to default (Hold 3 sec.)";
    const int width = draw ? p.text(x + badge + 6, HintsTop, text, flash ? Green : Grey, FontSmall)
                           : p.textWidth("Change all to default (Hold 3 sec.)", FontSmall);
    return x + badge + 6 + width;
}

Configurator::BottomRow Configurator::bottomRow(const Font& font) const
{
    Canvas none = { nullptr, 0, 0, 0 };
    Painter p{ none, font };
    BottomRow row;
    row.pathY = PathTop;
    row.hintsEnd = drawHints(p, false);
    row.path = fileLine();
    const int room = Width - 56 - 18;
    if (row.path.empty())
    {
        row.pathX = Width - 28;
        return row;
    }
    const size_t slash = row.path.find_last_of('/');
    for (size_t cut = 0; p.textWidth(row.path, FontSmall) > room && slash != std::string::npos && cut < slash; ++cut)
        row.path = "..." + fileLine().substr(cut + 1);
    row.pathX = Width - 28 - p.textWidth(row.path, FontSmall) - 18;
    return row;
}

void Configurator::drawConfigRows(Painter& p) const
{
    const int count = int(rowView().size()), sel = std::min(selection(), rowCount());
    const int top = firstVisible(sel < count ? sel : count - 1, count);
    for (int i = top; i < std::min(count, top + VisibleRows); ++i)
    {
        const Row& row = configRow(i);
        const int y = ListTop + (i - top) * RowHeight, ty = y + 1;
        const float cy = y + RowHeight / 2.0f;
        if (!row.setting)
        {
            p.centred(ty, pf::settingGroupName(row.group), White, FontNormal);
            continue;
        }
        const Setting& s = *row.setting;
        const bool selected = i == sel, changedRow = row.current != row.initial;
        if (selected)
            p.rect(0, y, Width, RowHeight, Bar);
        const std::string label = clip(rowLabel(s), 40);
        const int labelWidth = p.textWidth(label, FontNormal);
        p.text(Centre - 18 - labelWidth, ty, label, selected ? White : Label, FontNormal);
        if (changedRow)
            p.circle(Centre - 30 - labelWidth, cy, 3, selected ? White : Green);
        int x = Centre + 14;
        if (s.type == SettingType::String)
        {
            const std::string shown = row.current.empty() ? "(empty)" : "\"" + clip(row.current, 28) + "\"";
            x += p.text(x, ty, shown, selected ? OnBar : Grey, FontNormal);
        }
        else
        {
            bool canLeft = true, canRight = true;
            int n = 0;
            if (s.type == SettingType::Int && pf::cfgfile::parseInt(row.current.c_str(), &n))
            {
                canLeft = n > s.min || (s.flags & (pf::SettingOff | pf::SettingAuto));
                canRight = n < s.max;
            }
            else if (s.type == SettingType::Int)
                canLeft = false;
            const uint32_t on = selected ? White : Green, off = selected ? rgb(0x5c, 0x8f, 0x68) : DarkGrey;
            p.arrow(x, cy, false, canLeft ? on : off);
            x += 14;
            x += p.text(x, ty, clip(row.current, 24), selected ? White : Green, FontNormal);
            p.arrow(x + 8, cy, true, canRight ? on : off);
            x += 14;
        }
        const std::string note = atDefault(s, row.current) ? "(default)" : "default " + clip(pf::defaultText(s), 24);
        p.text(x + 16, ty + 3, note, selected ? OnBar : DarkGrey, FontSmall);
    }
    if (m_usernames && m_tab == Tab::Online)
    {
        drawUsernameRow(p);
        if (AccountsBuilt)
            drawPassphraseRow(p);
    }
    if (count > VisibleRows)
    {
        const int trackHeight = VisibleRows * RowHeight;
        const int thumb = std::max(16, trackHeight * VisibleRows / count);
        p.roundRect(Width - 8, ListTop + (trackHeight - thumb) * top / (count - VisibleRows), 3, thumb, 1.5f, DarkGrey);
    }
    p.rect(0, DescriptionTop - 4, Width, 1, Rule);
    if (onButtons())
        description(p, m_buttonFocus ? "Save: write the changes to NeedForSpeedUnderground2.cfg and start the game."
                                     : "Cancel: close without saving the changes.", Grey);
    else if (activateRow(sel))
        description(p, "Activate online capabilities: makes the changes listed above. Your unsaved changes are saved "
                       "first; an update restarts the app and the rest goes on after it.", Label);
    else if (usernameRow(sel))
        description(p, !m_name.notice.empty() ? m_name.notice
                       : !AccountsBuilt
                           ? "Your online name, for all your profiles: 3 to 16 letters, digits, - and _. Saved at once. "
                             "Online play needs a name no other player has: Check name asks " + ServerName + "."
                       : m_name.pass == PassState::Ready
                           ? "Your name at nfsu2.xyz, for all your profiles: 3 to 16 letters, digits, - and _, or up to 24 "
                             "for a name your passphrase claimed. Saved at once; Check name asks nfsu2.xyz."
                           : "Your name at nfsu2.xyz, for all your profiles: 3 to 16 letters, digits, - and _. Saved at once. "
                             "Without a passphrase, a name someone claimed plays free roam alone: Check name asks nfsu2.xyz.",
                    m_name.notice.empty() ? Label : Orange);
    else if (passphraseRow(sel))
        description(p, m_name.phrase.empty()
                           ? "The passphrase of your nfsu2.xyz account: nfsu2-xyz and 8 words. It signs you in on the "
                             "PC and in the browser too. Never share it."
                           : m_name.phrase + " - your nfsu2.xyz passphrase, " + phraseFileLine() + ". Never share it.",
                    Label);
    else
    {
        const Setting& s = *configRow(sel).setting;
        std::string text = rowHelp(s);
        if (s.type == SettingType::String)
            text += " Edit it in the cfg file.";
        if (const char* old = pf::oldKeyOf(s.key))
            text += std::string(" Old name: ") + old + ".";
        const std::string warning = fileWarning();
        if (warning.empty())
            description(p, text, Label);
        else
        {
            p.text(28, DescriptionTop + 6, warning, Missing, FontSmall);
            const std::vector<std::string> lines = wrap(p, text, Width - 56, FontSmall);
            p.text(28, DescriptionTop + 26, lines.size() > 1 ? lines[0] + " ..." : lines[0], Label, FontSmall);
        }
    }
}

std::vector<Configurator::PanelLine> Configurator::panelLines(const Painter& p, const Mod* mod, bool buttons) const
{
    std::vector<PanelLine> lines;
    auto add = [&](const std::string& text, uint32_t color, int indent) {
        for (const std::string& line : wrap(p, text, Width - 56 - indent, FontSmall))
            lines.push_back({ line, color, indent });
    };
    if (buttons)
        add(m_buttonFocus ? "Save: write the changes (cfg and mod settings files) and start the game."
                          : "Cancel: close without saving the changes.", Grey, 0);
    if (!mod)
        return lines;
    if (!mod->view.warning.empty())
        add(mod->view.warning, Missing, 0);
    for (const std::string& detail : mod->view.details)
        add(detail, Label, 0);
    if (!mod->view.requirements.empty())
        add("Requirements: " + mod->view.requirements, Orange, 0);
    return lines;
}

std::vector<Configurator::PanelLine> Configurator::modPanel(const Font& font, int mod) const
{
    Canvas none = { nullptr, 0, 0, 0 };
    const Painter p{ none, font };
    return panelLines(p, &m_mods[mod], false);
}

uint32_t Configurator::requirementColor()
{
    return Orange;
}

int Configurator::lineHeight()
{
    return PanelLineHeight;
}

void Configurator::drawModRows(Painter& p) const
{
    const int count = int(m_modRows.size()), sel = selection();
    if (!count)
        p.centred(ListTop + 4, "No mods are available in this build.", Grey, FontNormal);
    auto panel = [&](const Mod* mod, bool buttons) { return panelLines(p, mod, buttons); };
    const int lineHeight = PanelLineHeight;
    int needed = ConfigDescriptionLines;
    for (const Mod& mod : m_mods)
        if (mod.view.supported)
            needed = std::max(needed, int(panel(&mod, false).size()));
    const int panelTop = PathTop - 4 - needed * lineHeight - 6;
    const int modRows = std::max(1, (panelTop - 8 - ListTop) / RowHeight);
    const int top = firstVisible(sel < count ? sel : count - 1, count, modRows);
    for (int i = top; i < std::min(count, top + modRows); ++i)
    {
        const int y = ListTop + (i - top) * RowHeight, ty = y + 1;
        const float cy = y + RowHeight / 2.0f;
        if (heading(i))
        {
            p.centred(ty, m_modRows[i].group, White, FontNormal);
            continue;
        }
        const Mod& mod = m_mods[modAt(i)];
        if (!mod.view.supported)
        {
            const int labelWidth = p.textWidth(mod.view.name, FontSmall);
            p.text(Centre - 18 - labelWidth, ty + 3, mod.view.name, DarkGrey, FontSmall);
            const int w = p.text(Centre + 14, ty + 3, clip(mod.view.value, 20), DarkGrey, FontSmall);
            p.text(Centre + 30 + w, ty + 3, mod.view.unsupportedLabel.empty() ? "(unsupported)" : mod.view.unsupportedLabel,
                   DarkGrey, FontSmall);
            continue;
        }
        const bool selected = i == sel;
        if (selected)
            p.rect(0, y, Width, RowHeight, Bar);
        const int labelWidth = p.textWidth(mod.view.name, FontNormal);
        p.text(Centre - 18 - labelWidth, ty, mod.view.name, selected ? White : Label, FontNormal);
        if (mod.current != mod.initial)
            p.circle(Centre - 30 - labelWidth, cy, 3, selected ? White : Green);
        int x = Centre + 14;
        const ModView& view = mod.view;
        const bool stepped = view.kind == ModKind::Int || view.kind == ModKind::Float;
        const double n = atof(mod.current.c_str());
        const uint32_t on = selected ? White : Green, off = selected ? rgb(0x5c, 0x8f, 0x68) : DarkGrey;
        const bool chosen = !mod.current.empty();
        p.arrow(x, cy, false, !stepped || (chosen && (n > view.min || view.vanillaChoice)) ? on : off);
        x += 14;
        x += p.text(x, ty, clip(shownModValue(view, mod.current), 24), selected ? White : Green, FontNormal);
        p.arrow(x + 8, cy, true, !stepped || !chosen || n < view.max ? on : off);
        x += 14;
        const std::string note = vanillaNote(view, mod.current);
        if (!note.empty())
            p.text(x + 16, ty + 3, clip(note, 32), selected ? OnBar : DarkGrey, FontSmall);
    }
    p.rect(0, panelTop - 4, Width, 1, Rule);
    const std::vector<PanelLine> lines = onButtons() || !count ? panel(nullptr, onButtons()) : panel(&m_mods[modAt(sel)], false);
    for (int l = 0; l < std::min(int(lines.size()), needed); ++l)
    {
        std::string text = lines[l].text;
        if (l == needed - 1 && int(lines.size()) > needed)
        {
            while (!text.empty() && p.textWidth(text + "...", FontSmall) > Width - 56 - lines[l].indent)
                text.pop_back();
            text += "...";
        }
        p.text(28 + lines[l].indent, panelTop + 6 + l * lineHeight, text, lines[l].color, FontSmall);
    }
}

std::vector<std::string> Configurator::popupLines(const Font& font) const
{
    Canvas none = {};
    const Painter p{ none, font };
    return wrap(p, popupText(), PopupText, FontNormal);
}

void Configurator::drawPopupFrame(Painter& p, const std::vector<std::string>& lines, bool choices, const char* ok,
                                  const char* back) const
{
    p.darken();
    const int shown = std::min<int>(MaxPopupLines, int(lines.size())), extra = std::max(0, shown - 3) * 28;
    const int x = (Width - PopupWidth) / 2, y = (Height - PopupHeight) / 2 - extra;
    p.roundRect(x, y, PopupWidth, PopupHeight + extra, 16, Panel);
    for (int l = 0; l < shown; ++l)
        p.centred(y + 24 + l * 28 + std::max(0, 3 - shown) * 14, lines[l], White, FontNormal);
    for (int c = choices ? 0 : 1; c < 2; ++c)
    {
        const Rect r = choices ? choiceRect(c) : okRect(0);
        p.roundRect(r.x, r.y, r.w, r.h, 10, rgb(0x34, 0x37, 0x3d));
        const std::string label = c ? ok : back;
        const int content = 24 + 10 + p.textWidth(label, FontNormal);
        const int left = r.x + (r.w - content) / 2;
        p.face(left + 12, r.y + r.h / 2.0f, 12, c ? Face::Cross : Face::Circle);
        p.text(left + 34, r.y + (r.h - 26) / 2, label, c ? Green : White, FontNormal);
    }
}

void Configurator::drawProgress(Painter& p) const
{
    p.darken();
    const int x = (Width - PopupWidth) / 2, y = (Height - PopupHeight) / 2;
    p.roundRect(x, y, PopupWidth, PopupHeight, 16, Panel);
    const std::string name = m_component ? m_prerequisite.name : m_mods[m_download].view.downloadName;
    p.centred(y + 28, (m_saving ? "Installing " : "Files for ") + name, White, FontNormal);
    const std::string from = m_offer.fromZip ? m_offer.folder
                             : m_component ? m_prerequisite.from : m_mods[m_download].view.downloadFrom;
    if (!m_saving && !from.empty())
        p.centred(y + 52, "Files from " + from, Grey, FontSmall);
    const int barX = x + 40, barY = y + 78, barW = PopupWidth - 80, barH = 16;
    p.roundRect(barX, barY, barW, barH, barH / 2.0f, Rule);
    const float fraction = std::min(1.0f, std::max(0.0f, m_progress.fraction));
    if (fraction > 0.0f)
        p.roundRect(barX, barY, std::max(float(barH), barW * fraction), barH, barH / 2.0f, Green);
    p.centred(y + 104, progressText(), Label, FontSmall);
    if (!progressPrompt())
        return;
    const int width = 24 + 8 + p.textWidth("Cancel", FontSmall), left = (Width - width) / 2;
    p.face(left + 10, y + 155, 10, Face::Circle);
    p.text(left + 28, y + 144, "Cancel", Grey, FontSmall);
}

void Configurator::drawPopup(Painter& p, const char* title) const
{
    p.darken();
    const int w = 620, h = 190, x = (Width - w) / 2, y = (Height - h) / 2;
    p.roundRect(x, y, w, h, 16, Panel);
    p.centred(y + 38, title, White, FontNormal);
    const int changes = changeCount();
    p.centred(y + 72, changes ? std::to_string(changes) + (changes == 1 ? " change" : " changes") : "No changes",
              changes ? Green : Grey, FontSmall);
    for (int c = 0; c < 2; ++c)
    {
        const Rect r = choiceRect(c);
        p.roundRect(r.x, r.y, r.w, r.h, 10, rgb(0x34, 0x37, 0x3d));
        const std::string label = c ? "OK" : "Go Back";
        const int content = 24 + 10 + p.textWidth(label, FontNormal);
        const int left = r.x + (r.w - content) / 2;
        p.face(left + 12, r.y + r.h / 2.0f, 12, c ? Face::Cross : Face::Circle);
        p.text(left + 34, r.y + (r.h - 26) / 2, label, c ? Green : White, FontNormal);
    }
}

namespace
{

const int PlanLineHeight = 20;

// Column and row per line; false: too many, scroll.
bool placePlan(const std::vector<PlanLine>& lines, int rows, std::vector<std::pair<int, int>>* at)
{
    const int count = int(lines.size());
    at->assign(size_t(count), std::make_pair(0, 0));
    for (int i = 0; i < count; ++i)
        (*at)[size_t(i)].second = i;
    if (count <= rows)
        return true;
    int used[2] = { 0, 0 };
    for (int start = 0; start < count;)
    {
        int end = start + 1;
        while (end < count && !lines[size_t(end)].heading)
            ++end;
        const int size = end - start, column = used[0] + size <= rows ? 0 : 1;
        if (used[column] + size > rows)
        {
            for (int i = 0; i < count; ++i)
                (*at)[size_t(i)] = std::make_pair(0, i);
            return false;
        }
        for (int i = start; i < end; ++i)
            (*at)[size_t(i)] = std::make_pair(column, used[column] + i - start);
        used[column] += size;
        start = end;
    }
    return true;
}

}

int Configurator::planTop() const
{
    return ListTop + (m_usernames ? 5 : 3) * RowHeight + 40;
}

int Configurator::planLinesShown() const
{
    return (activateButtonRect().y - 6 - planTop()) / PlanLineHeight;
}

void Configurator::drawUsernameRow(Painter& p) const
{
    const int y = ListTop + int(rowView().size()) * RowHeight;
    const bool selected = usernameRow(selection());
    if (selected)
        p.rect(0, y, Width, RowHeight, Bar);
    const std::string label = "Username";
    p.text(Centre - 18 - p.textWidth(label, FontNormal), y + 1, label, selected ? White : Label, FontNormal);
    const bool wrong = !m_name.problem.empty();
    std::string shown = m_name.name.empty() ? "(none)" : m_name.name;
    const std::string state = nameStateText();
    const int room = Width - 16 - (Centre + 28) - 16 - p.textWidth(state, FontSmall);
    const FontSize size = p.textWidth(shown, FontNormal) > room ? FontSmall : FontNormal;
    for (size_t keep = shown.size(); p.textWidth(shown, size) > room && keep > 1;)
        shown = m_name.name.substr(0, --keep) + "...";
    const int width = p.text(Centre + 28, y + (size == FontSmall ? 4 : 1), shown,
                             selected ? White : wrong ? CircleRed : Green, size);
    p.text(Centre + 28 + width + 16, y + 4, state, selected ? OnBar : wrong ? CircleRed : DarkGrey, FontSmall);
}

void Configurator::drawPassphraseRow(Painter& p) const
{
    const int y = ListTop + (int(rowView().size()) + 1) * RowHeight;
    const bool selected = passphraseRow(selection());
    if (selected)
        p.rect(0, y, Width, RowHeight, Bar);
    const std::string label = "Passphrase";
    p.text(Centre - 18 - p.textWidth(label, FontNormal), y + 1, label, selected ? White : Label, FontNormal);
    const bool wrong = m_name.pass == PassState::Invalid || m_name.pass == PassState::Failed ||
                       m_name.pass == PassState::Unavailable;
    std::string shown = m_name.phrase.empty() ? "(none)" : m_name.phrase;
    const std::string state = passStateText();
    const int room = Width - 16 - (Centre + 28) - 16 - p.textWidth(state, FontSmall);
    for (size_t keep = shown.size(); p.textWidth(shown, FontSmall) > room && keep > 1;)
        shown = m_name.phrase.substr(0, --keep) + "...";
    const int width = p.text(Centre + 28, y + 4, shown, selected ? White : wrong ? CircleRed : Green, FontSmall);
    p.text(Centre + 28 + width + 16, y + 4, state, selected ? OnBar : wrong ? CircleRed : DarkGrey, FontSmall);
}

Rect keyboardButtonRect(int which)
{
    return which ? Rect{ Width / 2 + 10, 184, 250, ButtonHeight } : Rect{ Width / 2 - 10 - 176, 184, 176, ButtonHeight };
}

void Configurator::drawKeyboard(Painter& p) const
{
    p.centred(22, m_forPassphrase ? "Passphrase" : "Username", White, FontLarge);
    p.rect(0, HeaderHeight, Width, 1, Rule);
    const int boxX = 160, boxW = Width - 2 * boxX;
    p.roundRect(boxX, 88, boxW, 48, 10, Panel);
    const std::string shown = keyboardText();
    const std::string count = m_forPassphrase
        ? std::to_string(roam::xyz::phraseWords(m_keys).size()) + " / " + std::to_string(roam::xyz::PhraseWords) + " words"
        : std::to_string(m_keys.size()) + " / " + std::to_string(keyboardMax());
    const int room = boxW - 36 - p.textWidth(count, FontSmall) - 16;
    const FontSize size = p.textWidth(shown, FontNormal) > room ? FontSmall : FontNormal;
    size_t from = 0;
    while (from < shown.size() && p.textWidth(shown.substr(from), size) > room)
        ++from;
    const int textY = size == FontSmall ? 102 : 98;
    p.text(boxX + 18, textY, shown.substr(from), White, size);
    const size_t caret = std::max<size_t>(size_t(m_caret), from);
    p.rect(boxX + 18 + p.textWidth(shown.substr(from, caret - from), size), 98, 2, 28, Green);
    p.text(boxX + boxW - 16 - p.textWidth(count, FontSmall), 101, count, Grey, FontSmall);
    const bool wrong = m_keyTried && !keyboardProblem().empty();
    p.centred(152, keyboardNote(), wrong ? CircleRed : m_dropped ? Orange : Grey, FontSmall);
    for (int b = 0; b < 2; ++b)
    {
        const Rect r = keyboardButtonRect(b);
        p.roundRect(r.x, r.y, r.w, r.h, 10, Panel);
        const std::string label = b ? (m_signIn ? "Sign In" : m_forPassphrase ? "Save" : "Check name") : "Cancel";
        const int iconWidth = b ? p.textWidth("START", FontSmall) + 14 : 22;
        const int at = r.x + (r.w - iconWidth - 10 - p.textWidth(label, FontNormal)) / 2;
        if (b)
            p.badge(at, r.y + 6, "START", 26);
        else
            p.face(at + 11, r.y + r.h / 2.0f, 11, Face::Circle);
        p.text(at + iconWidth + 10, r.y + 6, label, White, FontNormal);
    }
}

void Configurator::drawNameResult(Painter& p) const
{
    std::string text;
    const bool kept = m_name.name == m_name.wanted;
    switch (m_name.answer)
    {
    case NameState::Yours:
        text = m_name.wanted + " is claimed by your passphrase. It is your username now.";
        break;
    case NameState::Free:
        text = kept && !AccountsBuilt ? m_name.wanted + " is free at " + ServerName + ". It is your username now."
               : kept ? m_name.wanted + " is not claimed at nfsu2.xyz. It is your username now; to play online, create "
                        "your account with it at nfsu2.xyz in a browser, then enter its passphrase in Passphrase."
                    : "Over 16 characters, a name must be claimed by your passphrase: " + m_name.wanted +
                          " is not. You keep " + m_name.name + ".";
        break;
    case NameState::Taken:
        if (!m_name.notice.empty())
            text = m_name.notice;
        else if (kept)
            text = "Your username " + m_name.name + " is claimed by another player at " + ServerName + ": free roam would show "
                   "you nobody. " + (AccountsBuilt ? "Change it, or set the passphrase that claimed it." : "Change it.");
        else
            text = m_name.wanted + " is claimed by another player at " + ServerName + ". " +
                   (AccountsBuilt ? "If it is yours, set its passphrase first. " : "Pick another name. ") + "You keep " +
                   m_name.name + ".";
        break;
    case NameState::NotAllowed:
        text = !m_name.notice.empty() ? m_name.notice
               : kept ? "Your username " + m_name.name + " is not allowed at " + ServerName + ". Change it."
                      : m_name.wanted + " is not allowed at " + ServerName + ". You keep " + m_name.name + ".";
        break;
    case NameState::Limited:
        text = ServerName + " asks to wait: try again later. You keep " + m_name.name + ".";
        break;
    default:
        text = kept ? "No answer from " + ServerName + ". Your username is " + m_name.wanted + "; check it later."
                    : "No answer from " + ServerName + ". You keep " + m_name.name + ".";
        break;
    }
    if (!m_name.error.empty())
        text = "The username could not be saved: " + m_name.error;
    const bool again = nameAgain();
    drawPopupFrame(p, wrap(p, text, PopupText, FontNormal), again, again ? "Edit" : "OK");
}

void Configurator::drawAccount(Painter& p) const
{
    const std::vector<std::string> lines = wrap(p, accountText(), PopupText, FontNormal);
    if (m_screen == Screen::AccountWorking)
    {
        p.darken();
        p.roundRect((Width - PopupWidth) / 2, (Height - PopupHeight) / 2, PopupWidth, PopupHeight, 16, Panel);
        p.centred((Height - PopupHeight) / 2 + 60, m_accountName, Green, FontNormal);
        p.centred((Height - PopupHeight) / 2 + 100, lines.empty() ? std::string() : lines[0], White, FontNormal);
        return;
    }
    if (m_screen == Screen::AccountOffer)
    {
        drawPopupFrame(p, lines, true, "Passphrase");
        return;
    }
    if (!accountChoices())
        drawPopupFrame(p, lines, false);
    else
        drawPopupFrame(p, lines, true, "Try Again", "Other Name");
}

int Configurator::planScrollMax() const
{
    const std::vector<PlanLine> lines = planLines();
    std::vector<std::pair<int, int>> at;
    return placePlan(lines, planLinesShown(), &at) ? 0 : int(lines.size()) - planLinesShown();
}

void Configurator::drawOnline(Painter& p) const
{
    const OnlineNet::Status& s = m_netStatus;
    std::string server = s.xyz ? "nfsu2.xyz: " : "Vita server: ";
    if (!m_net)
        server += "no network in this build";
    else if (!s.pings)
        server += "checking...";
    else if (s.reachable)
        server += "ping " + std::to_string(s.pingMs) + " ms";
    else
        server += "not answering";
    const uint32_t serverColor = s.pings && !s.reachable ? CircleRed : Grey;
    const int top = planTop() - 32, PlanTop = planTop();
    if (onlineReady())
    {
        p.centred(top + 24, "Ready for online play", Green, FontNormal);
        p.centred(top + 58, server, serverColor, FontSmall);
        if (s.checks && !s.checkError.empty())
            p.centred(top + 58 + PanelLineHeight, clip("Update check failed: " + s.checkError, 90), DarkGrey, FontSmall);
        return;
    }
    const bool activation = activationNeeded();
    p.text(40, top, activation ? "Online play needs these changes:" : "Online play is not available", CircleRed,
           FontNormal);
    p.text(Width - 28 - p.textWidth(server, FontSmall), top + 4, server, serverColor, FontSmall);
    if (!activation)
    {
        const std::vector<std::string> problems = onlineProblems();
        for (size_t i = 0; i < std::min<size_t>(6, problems.size()); ++i)
            p.text(64, PlanTop + int(i) * PlanLineHeight, problems[i], Orange, FontSmall);
        return;
    }
    const std::vector<PlanLine> lines = planLines();
    const int rows = planLinesShown(), count = int(lines.size());
    std::vector<std::pair<int, int>> at;
    const bool placed = placePlan(lines, rows, &at), two = placed && count > rows;
    const int first = placed ? 0 : std::max(0, std::min(m_onlineScroll, count - rows));
    const int last = placed ? count : std::min(count, first + rows);
    for (int i = first; i < last; ++i)
    {
        const int x = at[size_t(i)].first ? Centre + 20 : 40;
        const int y = PlanTop + (at[size_t(i)].second - first) * PlanLineHeight;
        const size_t chars = two ? 48 : 96;
        if (lines[size_t(i)].heading)
            p.text(x, y, clip(lines[size_t(i)].text, chars), Orange, FontSmall);
        else
            p.text(x + 24, y, clip(lines[size_t(i)].text, chars - 3), Label, FontSmall);
    }
    if (!placed)
    {
        const int track = rows * PlanLineHeight, thumb = std::max(16, track * rows / count);
        p.roundRect(Width - 16, PlanTop + (track - thumb) * first / (count - rows), 3, thumb, 1.5f, DarkGrey);
        const int more = count - last;
        const std::string hint = more ? "Right stick: scroll, " + std::to_string(more) + " more" : "Right stick: scroll";
        p.text(Width - 28 - p.textWidth(hint, FontSmall), PlanTop + track - PlanLineHeight, hint, DarkGrey, FontSmall);
    }
    const Rect button = activateButtonRect();
    const bool focused = activateRow(selection());
    p.roundRect(button.x, button.y, button.w, button.h, 10, focused ? Bar : Panel);
    const char* const text = "Activate online capabilities";
    const int contentX = button.x + (button.w - 22 - 10 - p.textWidth(text, FontNormal)) / 2;
    p.face(contentX + 11, button.y + button.h / 2.0f, 11, Face::Cross);
    p.text(contentX + 32, button.y + 6, text, White, FontNormal);
}

Rect updaterButtonRect()
{
    const int w = 220;
    return Rect{ (Width - w) / 2, DescriptionTop - 4 - 12 - ButtonHeight, w, ButtonHeight };
}

Rect activateButtonRect()
{
    const int w = 400;
    return Rect{ (Width - w) / 2, DescriptionTop - 4 - 6 - ButtonHeight, w, ButtonHeight };
}

void Configurator::drawActivating(Painter& p) const
{
    p.darken();
    const int x = (Width - PopupWidth) / 2, y = (Height - PopupHeight) / 2;
    p.roundRect(x, y, PopupWidth, PopupHeight, 16, Panel);
    p.centred(y + 24, "Activating online capabilities", White, FontNormal);
    std::string step, sizes;
    float fraction = -1.0f;
    bool cancel = false, helper = false;
    switch (m_actStep)
    {
    case ActivateStep::Save:
        step = "Saving your changes";
        break;
    case ActivateStep::Update:
    {
        if (!m_actStarted)
        {
            step = "Checking for the update";
            break;
        }
        static const char* const Stages[] = { "Downloading", "Unpacking", "Installing the updater",
                                              "Installing the updater", "", "" };
        const OnlineNet::Install& i = m_install;
        step = "Updating to version " + m_netStatus.latest + ": " +
               (i.stage == UpdateStage::Download && i.total && i.done >= i.total ? "Checking the download"
                                                                                 : Stages[int(i.stage)]);
        if (i.total)
        {
            fraction = float(std::min(i.done, i.total)) / float(i.total);
            char text[64];
            snprintf(text, sizeof(text), "%.1f of %.1f MB", i.done / 1048576.0, i.total / 1048576.0);
            sizes = text;
        }
        helper = i.stage == UpdateStage::Helper || i.stage == UpdateStage::Ready;
        cancel = !helper;
        break;
    }
    case ActivateStep::Download:
        if (m_actStarted)
        {
            const ModView& view = m_mods[m_download].view;
            step = "Downloading the " + (view.downloadName.empty() ? view.name : view.downloadName) + " files";
            fraction = m_progress.fraction;
            sizes = progressText();
            cancel = true;
        }
        else
            step = "Downloading mod files";
        break;
    case ActivateStep::Install:
        if (m_actStarted)
        {
            step = m_actFetching ? "Downloading mod files" : "Installing the mods";
            fraction = m_progress.fraction;
            sizes = progressText();
            cancel = true;
            break;
        }
        step = "Setting the mod and configuration values";
        break;
    case ActivateStep::Values:
    case ActivateStep::Done:
        step = "Setting the mod and configuration values";
        break;
    }
    p.centred(y + 58, step, Label, FontSmall);
    const int barX = x + 40, barY = y + 86, barW = PopupWidth - 80, barH = 12;
    if (fraction >= 0.0f)
    {
        p.roundRect(barX, barY, barW, barH, barH / 2.0f, Rule);
        const float filled = barW * std::min(1.0f, fraction);
        if (filled >= float(barH))
            p.roundRect(barX, barY, filled, barH, barH / 2.0f, Green);
        p.centred(y + 106, sizes, Grey, FontSmall);
    }
    if (helper)
        p.centred(y + 144, "Do not switch off the Vita. The updater app takes over in a moment.", Grey, FontSmall);
    else if (cancel && (m_cancelUpdate || m_stopping))
        p.centred(y + 144, "Cancelling...", Grey, FontSmall);
    else if (cancel)
    {
        const int width = 24 + 8 + p.textWidth("Cancel", FontSmall), left = (Width - width) / 2;
        p.face(left + 10, y + 155, 10, Face::Circle);
        p.text(left + 28, y + 144, "Cancel", Grey, FontSmall);
    }
}

void Configurator::drawUpdate(Painter& p) const
{
    const UpdateState state = updateState();
    const OnlineNet::Status& s = m_netStatus;
    const std::string current = "Current version: v" + m_version;
    const Rect button = updaterButtonRect();
    const int noticeTop = state == UpdateState::Available ? button.y - 8 - 2 * PanelLineHeight : 300;
    switch (state)
    {
    case UpdateState::Unavailable:
        p.centred(180, "This build has no updater.", White, FontLarge);
        p.centred(230, current, Grey, FontSmall);
        break;
    case UpdateState::Checking:
        p.centred(180, "Checking for updates...", White, FontLarge);
        p.centred(230, current, Grey, FontSmall);
        break;
    case UpdateState::Latest:
        p.centred(180, "You're on the latest version (v" + m_version + ")", Green, FontLarge);
        break;
    case UpdateState::CheckFailed:
    {
        p.centred(150, "Could not check for updates", White, FontLarge);
        p.centred(196, current, Grey, FontSmall);
        const std::vector<std::string> lines = wrap(p, s.checkError, Width - 120, FontSmall);
        for (size_t l = 0; l < std::min<size_t>(2, lines.size()); ++l)
            p.centred(226 + int(l) * 22, lines[l], Missing, FontSmall);
        p.centred(272, "Checked again in a minute while this tab is open.", DarkGrey, FontSmall);
        break;
    }
    case UpdateState::Available:
    {
        p.centred(ListTop + 2, "Update v" + s.latest + " available", Green, FontLarge);
        p.centred(ListTop + 42, current, Grey, FontSmall);
        const int top = ListTop + 70;
        const int room = ((m_notice.empty() ? button.y - 8 : noticeTop - 4) - top) / PanelLineHeight;
        std::vector<std::string> lines;
        for (const std::string& note : s.notes)
            for (const std::string& line : wrap(p, note, Width - 56, FontSmall))
                lines.push_back(line);
        if (lines.empty())
            lines.push_back("No release notes.");
        for (int l = 0; l < std::min(int(lines.size()), room); ++l)
            p.text(28, top + l * PanelLineHeight, l == room - 1 && int(lines.size()) > room ? lines[l] + " ..." : lines[l],
                   Label, FontSmall);
        const bool focused = !onButtons();
        p.roundRect(button.x, button.y, button.w, button.h, 10, focused ? Bar : Panel);
        const int contentX = button.x + (button.w - 22 - 10 - p.textWidth("Download", FontNormal)) / 2;
        p.face(contentX + 11, button.y + button.h / 2.0f, 11, Face::Cross);
        p.text(contentX + 32, button.y + 6, "Download", White, FontNormal);
        break;
    }
    }
    if (!m_notice.empty())
    {
        const std::vector<std::string> lines = wrap(p, m_notice, Width - 120, FontSmall);
        for (size_t l = 0; l < std::min<size_t>(2, lines.size()); ++l)
            p.centred(noticeTop + int(l) * PanelLineHeight, lines[l], m_noticeGood ? Green : Missing, FontSmall);
    }
    p.rect(0, DescriptionTop - 4, Width, 1, Rule);
    if (onButtons())
        description(p, m_buttonFocus ? "Save: write the changes (cfg and mod settings files) and start the game."
                                     : "Cancel: close without saving the changes.", Grey);
    else
        description(p, "Download: save any changes, fetch the update from the server, install it, and then return to "
                       "the LiveArea. The PS button is off until then.", Label);
}

void Configurator::drawUpdating(Painter& p) const
{
    p.darken();
    const int x = (Width - PopupWidth) / 2, y = (Height - PopupHeight) / 2;
    p.roundRect(x, y, PopupWidth, PopupHeight, 16, Panel);
    p.centred(y + 24, "Updating to version " + m_netStatus.latest, White, FontNormal);
    static const char* const Stages[] = { "Downloading", "Unpacking", "Installing the updater", "Installing the updater",
                                          "", "" };
    const OnlineNet::Install& i = m_install;
    const bool checking = i.stage == UpdateStage::Download && i.total && i.done >= i.total;
    p.centred(y + 58, checking ? "Checking the download" : Stages[int(i.stage)], Label, FontSmall);
    const int barX = x + 40, barY = y + 86, barW = PopupWidth - 80, barH = 12;
    p.roundRect(barX, barY, barW, barH, barH / 2.0f, Rule);
    if (i.total)
    {
        const float filled = barW * float(std::min(i.done, i.total)) / float(i.total);
        if (filled >= float(barH))
            p.roundRect(barX, barY, filled, barH, barH / 2.0f, Green);
        char text[64];
        snprintf(text, sizeof(text), "%.1f of %.1f MB", i.done / 1048576.0, i.total / 1048576.0);
        p.centred(y + 106, text, Grey, FontSmall);
    }
    if (i.stage == UpdateStage::Helper || i.stage == UpdateStage::Ready)
        p.centred(y + 144, "Do not switch off the Vita. The updater app takes over in a moment.", Grey, FontSmall);
    else if (m_cancelUpdate)
        p.centred(y + 144, "Cancelling...", Grey, FontSmall);
    else
    {
        const int width = 24 + 8 + p.textWidth("Cancel", FontSmall), left = (Width - width) / 2;
        p.face(left + 10, y + 155, 10, Face::Circle);
        p.text(left + 28, y + 144, "Cancel", Grey, FontSmall);
    }
}

Rect startButtonRect(int which)
{
    const int w = 450, between = 20;
    return Rect{ (Width - 2 * w - between) / 2 + which * (w + between), 420, w, 44 };
}

void OnlineStartScreen::draw(Canvas& canvas, const Font& font) const
{
    Configurator::Painter p{ canvas, font };
    p.rect(0, 0, canvas.width, canvas.height, Background);
    p.centred(48, m_text.title, White, FontLarge);
    int y = 112;
    for (size_t i = 0; i < m_unmet.size() && y < 380; ++i, y += 26)
        p.centred(y, i < 10 ? m_unmet[i] : "...", Orange, FontNormal);
    for (int b = 0; b < 2; ++b)
    {
        const Rect r = startButtonRect(b);
        p.roundRect(r.x, r.y, r.w, r.h, 10, Panel);
        const std::string label = b ? m_text.start : m_text.circle;
        const int iconWidth = b ? p.textWidth("START", FontSmall) + 14 : 22;
        const int contentX = r.x + (r.w - iconWidth - 10 - p.textWidth(label, FontSmall)) / 2;
        if (b)
            p.badge(contentX, r.y + 10, "START", 24);
        else
            p.face(contentX + 11, r.y + r.h / 2.0f, 11, Face::Circle);
        p.text(contentX + iconWidth + 10, r.y + 11, label, White, FontSmall);
    }
    p.centred(486, m_text.footnote, Grey, FontSmall);
}

}}
