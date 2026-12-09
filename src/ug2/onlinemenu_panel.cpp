// Online menu: the race panel at a start, as nfsu2.xyz's desktop card shows it, over the speedometer. Touch only.

#include "onlinemenu_core.h"
#include "onlinemenu_icons.h"

#ifdef DEV_SETTINGS

#include <algorithm>
#include <cmath>

namespace ug2 { namespace onlinemenu {

namespace
{

const float Edge = 14, Pad = 10, HeadScale = 0.9f, LineScale = 0.75f, NameScale = 0.8f, SmallScale = 0.68f, Button = 40, Gap = 6, Rule = 9;
const float Least = 0.7f;           // the most a full panel shrinks
const int MostRows = 6;             // a lobby's most players: the panel's height is a full one's
const float GaugeEnd = 1.6f, GaugeRed = 1.25f;    // th0mk's lobby.ts: speed over ours at the gauge's end, the red's start
const uint32_t NameColor = 0xffe8e8e8u, JoinRow = 0x40caf48au;

std::string sentence(const char* s)
{
    std::string t = s;
    if (!t.empty() && t.back() == '.')
        t.pop_back();
    return t;
}

}

// The panel's data, or what it showed as a join began.
const api::RacePanel& Menu::shownPanel() const
{
    static const api::RacePanel none;
    if (!m_panel.lobbies.empty())
        return m_panel;
    return m_panelJoin || m_now - m_panelAnswerUs < PanelHeldUs ? m_panelHeld : none;
}

bool Menu::panelUp() const
{
    return m_visible && !m_open && m_ask == Ask::None && !resultUp() && !shownPanel().lobbies.empty() && (!inRace() || m_panelJoin);
}

PanelText Menu::panelText() const
{
    PanelText t;
    const api::RacePanel& p = shownPanel();
    if (p.lobbies.empty())
        return t;
    const size_t page = std::min(p.page, p.lobbies.size() - 1);
    const api::PanelLobby& l = p.lobbies[page];
    t.title = capital(text(Text(TxCircuit + int(l.kind))));
    t.count = format(TxPanelLobby, l.players, l.max);
    if (l.stage > 0)
        t.where.push_back(format(TxPanelStage, l.stage));
    if (l.heats > 1)
        t.where.push_back(format(TxPanelHeats, l.heats));
    else if (!l.track.empty())
        t.where.push_back(l.track);
    if (l.laps > 0 && l.heats <= 1 && l.kind != api::RaceKind::Url)
        t.where.push_back(format(TxPanelLaps, l.laps));
    static const Text Rules[] = { TxPanelGhost, TxPanelWalls, TxPanelAi, TxPanelTraffic };
    for (int i = 0; i < 4; ++i)
        if (l.rules & (1 << i))
            t.rules.push_back(text(Rules[i]));
    if (l.counts)
        t.career = sentence(text(TxCounts));
    for (const api::PanelPlayer& who : l.people)
    {
        PanelRow r;
        r.name = who.name.empty() ? text(TxPanelPlayer) : who.name;
        r.car = who.car;
        r.mark = who.host ? text(TxPanelHost) : who.back ? text(TxPanelBack) : "";
        r.star = who.star;
        t.rows.push_back(r);
    }
    const int open = l.max - l.players;
    t.open = open == 1 ? text(TxPanelOpenOne) : open > 1 ? format(TxPanelOpen, open) : "";
    t.speed = l.vs > 0 ? text(TxPanelSpeed) : "";
    if (!m_panelWhy.empty() && m_panelLobby == l.lobbyId)
        t.why = m_panelWhy;
    t.joining = m_panelJoin != 0;
    t.join = text(t.joining ? TxJoiningRace : TxPanelJoin);
    if (p.lobbies.size() > 1)
    {
        t.next = text(TxPanelSwitch);
        t.page = format(TxPanelLobbyOf, int(page) + 1, int(p.lobbies.size()));
    }
    if (m_status.canHost)
    {
        t.host = text(TxPanelNew);
        t.friends = text(TxPanelFriends);
    }
    return t;
}

// A refusal's words stay a while; the game hears whether it shows.
void Menu::panelFrame()
{
    const bool up = panelUp();
    if (!m_panelWhy.empty() && (m_now >= m_panelWhyUntil || !up))
    {
        if (!up && m_now - m_panelAnswerUs < PanelHeldUs + 1000000)
            note(m_panelWhy);
        m_panelWhy.clear();
        ++m_version;
    }
    if (up != m_panelShown)
    {
        m_panelShown = up;
        m_net.panelShown(up);
        ++m_version;
    }
}

void Menu::panelAct(Action action)
{
    const api::RacePanel& p = shownPanel();
    if (p.lobbies.empty())
        return;
    const api::PanelLobby& l = p.lobbies[std::min(p.page, p.lobbies.size() - 1)];
    switch (action)
    {
    case ActPanelJoin:
        if (m_panelJoin || m_join || inRace())
            return;
        m_panelHeld = m_panel;
        m_panelLobby = l.lobbyId;
        m_panelWhy.clear();
        m_panelJoin = m_net.joinPanelLobby(l.lobbyId);
        break;
    case ActPanelNext:
        m_net.nextPanelLobby();
        break;
    case ActPanelNew:
        if (!m_status.canHost || !m_net.hostHere(m_panelFriends))
            note(text(TxNotNow));
        break;
    case ActPanelFriends:
        m_panelFriends = !m_panelFriends;
        break;
    default:
        break;
    }
}

// th0mk's speedometer: upright as fast as ours.
void Menu::drawGauge(DrawList& d, float x, float y, float size, float vs)
{
    d.icon(Icon::Gauge, { x, y, x + size, y + size }, DimColor);
    const float u = size / 40, cx = x + GaugeX * u, cy = y + GaugeY * u, r = GaugeR * u, dot = 4 * u;
    const auto at = [&](float deg, float radius, uint32_t color) {
        const float px = cx + radius * std::cos(deg / 57.29578f), py = cy - radius * std::sin(deg / 57.29578f);
        d.icon(Icon::Dot, { px - dot / 2, py - dot / 2, px + dot / 2, py + dot / 2 }, color);
    };
    const auto angle = [](float k) { return 90 - std::max(-1.0f, std::min(1.0f, std::log(k) / std::log(GaugeEnd))) * 80; };
    for (float a = GaugeFrom; a <= angle(GaugeRed); a += 4)
        at(a, r, NoColor);
    const float deg = angle(vs);
    for (int i = 0; i < 9; ++i)
        at(deg, r * (0.05f + 0.1f * float(i)), NameColor);
}

// Below the touch buttons, growing downwards; never a button prompt.
void Menu::drawPanel(DrawList& d)
{
    if (!panelUp())
        return;
    const PanelText t = panelText();
    const api::RacePanel& p = shownPanel();
    const api::PanelLobby& l = p.lobbies[std::min(p.page, p.lobbies.size() - 1)];
    Glyphs& g = d.glyphs();
    const float x0 = Pane.x0, x1 = Pane.x1, inner = x1 - x0 - 2 * Edge;
    const int buttons = 1 + !t.next.empty() + !t.host.empty(), most = 2 + !t.host.empty();
    const auto lines = [&](float k, bool full) {
        float h = g.lineHeight(HeadScale * k) + 4 + Rule * k;
        for (bool on : { !t.where.empty(), !t.rules.empty(), !t.career.empty(), !t.open.empty() })
            h += full || on ? g.lineHeight(LineScale * k) + 2 : 0;
        h += float(full ? MostRows : int(t.rows.size())) * (g.lineHeight(NameScale * k) + 4 * k);
        h += full || !t.speed.empty() ? std::max(g.lineHeight(LineScale * k), 26 * k) + 2 : 0;
        if (!full && !t.why.empty())
            h += float(g.wrap(t.why, inner, SmallScale * k).size()) * g.lineHeight(SmallScale * k) + 4;
        return h;
    };
    const auto body = [&](float k) { return std::max(lines(k, true), lines(k, false)); };
    const auto tall = [&](float k, int n) { return 2 * Pad + body(k) + Rule * k + float(n) * (Button * k + Gap) - Gap; };
    const float ceiling = std::max(m_streamTop, Pane.y0), room = PanelBottom - ceiling;
    float k = 1;
    for (int i = 0; i < 6 && tall(k, most) > room && k > Least; ++i)
        k = std::max(Least, k * room / tall(k, most) - 0.002f);
    const float top = std::floor(ceiling), bottom = std::min(PanelBottom, std::ceil(top + tall(k, buttons)));
    m_panelTop = top;
    m_panelBottom = bottom;
    d.rounded({ x0, top, x1, bottom }, PageFill);
    hit({ x0, top, x1, bottom }, ActNothing);
    float y = top + Pad;
    const auto dotted = [&](const std::vector<std::string>& parts, float scale, uint32_t color) {
        const float h = g.lineHeight(scale);
        float wide = 0.5f * h * float(parts.size() - 1);
        for (const std::string& s : parts)
            wide += g.width(s, scale);
        const float fit = wide > inner ? scale * inner / wide : scale, gap = 0.5f * g.lineHeight(fit), r = 0.12f * h, cy = y + 0.58f * h;
        float x = x0 + Edge;
        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (i)
            {
                d.icon(Icon::Dot, { x + gap / 2 - r, cy - r, x + gap / 2 + r, cy + r }, color);
                x += gap;
            }
            x = d.text(parts[i], x, y + (h - g.lineHeight(fit)) / 2, fit, color);
        }
        y += h + 2;
    };
    const float head = g.lineHeight(HeadScale * k) + 4, mark = head - 6;
    d.icon(Icon(int(Icon::Circuit) + int(l.kind)), { x0 + Edge - 4, y + 3, x0 + Edge - 4 + mark, y + 3 + mark }, EventColors[int(l.kind)]);
    const float countWide = g.width(t.count, NameScale * k);
    d.text(g.fit(t.title, inner - mark - countWide - 12, HeadScale * k), x0 + Edge + mark, y + 2, HeadScale * k, EventColors[int(l.kind)]);
    d.text(t.count, x1 - Edge - countWide, y + (head - g.lineHeight(NameScale * k)) / 2, NameScale * k, TextColor);
    y += head;
    if (!t.where.empty())
        dotted(t.where, LineScale * k, TextColor);
    if (!t.rules.empty())
        dotted(t.rules, LineScale * k, TextColor);
    if (!t.career.empty())
    {
        const float h = g.lineHeight(LineScale * k), s = 0.8f * h;
        d.icon(Icon::Star, { x0 + Edge, y + (h - s) / 2, x0 + Edge + s, y + (h + s) / 2 }, AccentColor);
        d.text(g.fit(t.career, inner - s - 6, LineScale * k), x0 + Edge + s + 6, y, LineScale * k, TextColor);
        y += h + 2;
    }
    d.fill({ x0 + Edge, y + Rule * k / 2, x1 - Edge, y + Rule * k / 2 + 1 }, RuleColor);
    y += Rule * k;
    const float star = g.lineHeight(NameScale * k) * 0.75f, markRight = x1 - Edge - star - 8;
    for (const PanelRow& r : t.rows)
    {
        const float h = g.lineHeight(NameScale * k) + 4 * k;
        const float markWide = r.mark.empty() ? 0 : g.width(r.mark, SmallScale * k);
        if (!r.mark.empty())
            d.text(r.mark, markRight - markWide, y + (h - g.lineHeight(SmallScale * k)) / 2, SmallScale * k, DimColor);
        if (r.star)
            d.icon(Icon::Star, { x1 - Edge - star, y + (h - star) / 2, x1 - Edge, y + (h + star) / 2 }, AccentColor);
        const float left = markRight - markWide - (markWide > 0 ? 10 : 0) - (x0 + Edge);
        const std::string name = g.fit(r.name, left * 0.7f, NameScale * k);
        const float after = d.text(name, x0 + Edge, y + 2 * k, NameScale * k, NameColor);
        if (!r.car.empty())
            d.text(g.fit(r.car, x0 + Edge + left - after - 8, SmallScale * k), after + 8, y + (h - g.lineHeight(SmallScale * k)) / 2 + k, SmallScale * k, DimColor);
        y += h;
    }
    if (!t.open.empty())
    {
        d.text(t.open, x0 + Edge, y, LineScale * k, DimColor);
        y += g.lineHeight(LineScale * k) + 2;
    }
    if (!t.speed.empty())
    {
        const float h = std::max(g.lineHeight(LineScale * k), 26 * k), size = 26 * k;
        drawGauge(d, x0 + Edge + 10 * k, y + (h - size) / 2, size, l.vs);
        d.text(g.fit(t.speed, inner - size - 22 * k, LineScale * k), x0 + Edge + size + 18 * k, y + (h - g.lineHeight(LineScale * k)) / 2, LineScale * k, TextColor);
        y += h + 2;
    }
    for (const std::string& w : t.why.empty() ? std::vector<std::string>() : g.wrap(t.why, inner, SmallScale * k))
    {
        d.text(w, x0 + Edge, y, SmallScale * k, WarnColor);
        y += g.lineHeight(SmallScale * k);
    }
    y = top + Pad + body(k);
    d.fill({ x0 + Edge, y + Rule * k / 2, x1 - Edge, y + Rule * k / 2 + 1 }, RuleColor);
    y += Rule * k;
    const float bh = Button * k, bs = 0.88f * k, by = (bh - g.lineHeight(bs)) / 2;
    const Area join = { x0 + 8, y, x1 - 8, y + bh };
    d.bar(join, t.joining ? PageRow : JoinRow);
    d.text(g.fit(t.join, join.x1 - join.x0 - 2 * Edge, bs), join.x0 + Edge, y + by, bs, t.joining ? DimColor : AccentColor);
    if (!t.joining)
        hit(join, ActPanelJoin);
    y += bh + Gap;
    if (!t.next.empty())
    {
        const Area next = { x0 + 8, y, x1 - 8, y + bh };
        const float pageWide = g.width(t.page, SmallScale * k);
        d.bar(next, PageRow);
        d.text(g.fit(t.next, next.x1 - next.x0 - 3 * Edge - pageWide, bs), next.x0 + Edge, y + by, bs, TextColor);
        d.text(t.page, next.x1 - Edge - pageWide, y + (bh - g.lineHeight(SmallScale * k)) / 2, SmallScale * k, DimColor);
        hit(next, ActPanelNext);
        y += bh + Gap;
    }
    if (!t.host.empty())
    {
        const float mid = std::floor((x0 + x1) / 2);
        const Area made = { x0 + 8, y, mid - Gap / 2, y + bh }, friends = { mid + Gap / 2, y, x1 - 8, y + bh };
        d.bar(made, PageRow);
        d.bar(friends, m_panelFriends ? JoinRow : PageRow);
        d.text(g.fit(t.host, made.x1 - made.x0 - 2 * Edge, bs), made.x0 + Edge, y + by, bs, TextColor);
        d.text(g.fit(t.friends, friends.x1 - friends.x0 - 2 * Edge, bs), friends.x0 + Edge, y + by, bs, m_panelFriends ? AccentColor : TextColor);
        hit(made, ActPanelNew);
        hit(friends, ActPanelFriends);
    }
}

}}

#endif
