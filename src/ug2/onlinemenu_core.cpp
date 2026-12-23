// Online menu: touch capture, pages, notices and the chat stream.

#include "onlinemenu_core.h"
#include "onlinemenu_icons.h"

#ifdef NFSU_ONLINE

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ug2 { namespace onlinemenu {

namespace controls = win32::controls;

namespace
{

const uint64_t TapUs = 600000;
const float TapMove = 18.0f;
const float TitleHeight = 46, RowHeight = 50, SmallRow = 33, WhyScale = 0.72f, RowGap = 6, Side = 14, BarHeight = 52, Small = 0.8f;
const int64_t ListEveryUs = 5000000;
const uint32_t IconFill = 0x8c000000u, ChosenRow = 0x50caf48au;

}


int TouchCapture::filter(controls::PadSample& pad, const TouchRules& rules, uint64_t nowUs, TouchEvent* events)
{
    int count = 0;
    pad.touchCancelled = false;
    for (Finger& f : m_fingers)
        f.seen = false;
    int kept = 0;
    for (int i = 0; i < pad.touchCount; ++i)
    {
        const controls::PadSample::Touch t = pad.touches[i];
        const float x = t.x * controls::PanelWidth, y = t.y * controls::PanelHeight;
        Finger* finger = nullptr;
        for (Finger& f : m_fingers)
            if (f.id == t.id)
                finger = &f;
        if (!finger)
        {
            for (Finger& f : m_fingers)
                if (f.id < 0 && !finger)
                    finger = &f;
            if (!finger)
                continue;
            *finger = Finger();
            finger->id = t.id;
            finger->menu = rules.away || (rules.active && (rules.open || IconTouch.contains(x, y)
                || Area{ rules.labelLeft, IconTouch.y0, IconTouch.x0, IconTouch.y1 }.contains(x, y)
                || Area{ ResultBox.x0, ResultBox.y0, ResultBox.x1, rules.resultBottom }.contains(x, y)
                || (rules.panelTop > 0 && Area{ Pane.x0, rules.panelTop, Pane.x1, rules.panelBottom }.contains(x, y))));
            finger->silent = rules.keyboard || rules.away;
            finger->startUs = nowUs;
            finger->startX = x;
            finger->startY = finger->lastY = y;
        }
        else if (!finger->menu && (rules.away || (rules.active && rules.open)))
        {
            finger->menu = finger->silent = true;
            pad.touchCancelled = true;
        }
        finger->seen = true;
        if (!finger->menu)
        {
            pad.touches[kept++] = t;
            continue;
        }
        if (rules.keyboard || !rules.active || rules.away)
            finger->silent = true;
        finger->dragged = finger->dragged || std::hypot(x - finger->startX, y - finger->startY) > TapMove;
        if (finger->dragged && !finger->silent && y != finger->lastY && count < MaxEvents)
        {
            events[count++] = { false, finger->startX, finger->startY, y - finger->lastY };
            finger->lastY = y;
        }
    }
    pad.touchCount = kept;
    for (Finger& f : m_fingers)
    {
        if (f.id < 0 || f.seen)
            continue;
        if (f.menu && !f.silent && !f.dragged && rules.active && !rules.keyboard && nowUs - f.startUs <= TapUs
            && count < MaxEvents)
            events[count++] = { true, f.startX, f.startY, 0.0f };
        f.id = -1;
    }
    return count;
}

// ---- State ----

Menu::Menu(Net& net, Glyphs& glyphs) : m_net(net), m_glyphs(glyphs), m_language(&Languages[0])
{
}

void Menu::setLanguage(const Language& language)
{
    if (m_language == &language)
        return;
    m_language = &language;
    ++m_version;
}

void Menu::setSaved(const Saved& saved, bool solidByDefault)
{
    m_saved = saved;
    if (saved.filter != Filter::Event)
        m_saved.filter = keptFilter(saved.filter);
    m_solidDefault = solidByDefault;
    m_net.setHideEvents(saved.hideEvents);
    ++m_version;
}

// The race the icon shows: kept a while, and as long as the menu is open.
void Menu::pickShown()
{
    const auto may = [](const api::Race& r) { return r.notify && r.fit != api::CarFit::Strong; };
    const auto is = [&](const api::Race& r) { return r.lobbyId == m_shownId; };
    auto at = std::find_if(m_races.begin(), m_races.end(), is);
    const bool keep = at != m_races.end() && may(*at) && (m_open || m_now - m_shownUs < ShownUs);
    if (!keep)
    {
        at = m_races.end();
        for (auto r = m_races.begin(); r != m_races.end(); ++r)
            if (may(*r) && (at == m_races.end() || r->priority < at->priority))
                at = r;
    }
    m_shown = size_t(at - m_races.begin());
    const uint32_t id = at == m_races.end() ? 0 : at->lobbyId;
    if (id == m_shownId)
        return;
    m_shownId = id;
    m_shownUs = m_now;
    ++m_version;
}

void Menu::frame(int64_t nowUs, bool visible)
{
    m_now = nowUs;
    if (visible != m_visible)
    {
        m_visible = visible;
        ++m_version;
        if (!visible)
        {
            close();
            setAsk(Ask::None);
        }
    }
    read(nowUs);
    if (m_visible)
        m_net.askRaces();
    pickShown();
    const int dots = int(nowUs / DotUs % 4);
    if (dots != m_dots && m_visible && !waitingText(0).empty())
        ++m_version;
    m_dots = dots;
    checkAsk();
    answers();
    panelFrame();
    resultFrame(nowUs);
    if (m_visible && !m_waitingNotice.empty())
    {
        m_notice.swap(m_waitingNotice);
        m_waitingNotice.clear();
        m_noticeUntil = nowUs + NoticeUs;
        ++m_version;
    }
    if (!m_notice.empty() && nowUs >= m_noticeUntil)
    {
        m_notice.clear();
        ++m_version;
    }
    const size_t told = m_news.size();
    m_news.erase(std::remove_if(m_news.begin(), m_news.end(), [&](const News& n) { return n.untilUs && nowUs >= n.untilUs; }), m_news.end());
    if (m_news.size() != told)
        ++m_version;
    int young = 0;
    for (const api::Message& m : streamed())
        young += nowUs - m.atUs < StreamUs;
    if (young != m_streamed)
    {
        m_streamed = young;
        ++m_version;
    }
    if (api::RoamLobbies && m_open && m_page == Page::Lobbies && !m_list && !m_enter && nowUs - m_listedUs >= ListEveryUs)
    {
        m_list = m_net.refreshLobbies();
        m_listedUs = nowUs;
    }
    if (m_open && m_page == Page::Worlds && m_visible && nowUs - m_worldsAskedUs >= WorldsEveryUs)
    {
        m_net.askWorlds();
        m_worldsAskedUs = nowUs;
    }
}

// Two lists by age, each in its own order.
static std::vector<api::Message> together(const std::vector<api::Message>& a, const std::vector<api::Message>& b)
{
    std::vector<api::Message> out;
    for (size_t i = 0, k = 0; i < a.size() || k < b.size();)
        out.push_back(k == b.size() || (i < a.size() && a[i].atUs <= b[k].atUs) ? a[i++] : b[k++]);
    return out;
}

Filter keptFilter(Filter filter)
{
    return filter > Filter::Global || !api::AllChats ? BaseFilter : filter;
}

uint32_t scopeColor(api::Scope scope)
{
    return scope == api::Scope::Event ? EventChat : scope == api::Scope::Global ? GlobalChat : LobbyChat;
}

const char* Menu::scopeText(api::Scope scope) const
{
    return text(scope == api::Scope::Event ? TxEvent : scope == api::Scope::Global ? TxGlobal : TxThisLobby);
}

api::Scope Menu::target() const
{
    return filter() == Filter::All ? m_target : filter() == Filter::Lobby ? api::Scope::Lobby
         : filter() == Filter::Global ? api::Scope::Global : api::Scope::Event;
}

// The event chat comes with a race lobby we are in, its filter and target go with it.
void Menu::readRaceLobby()
{
    m_race = m_net.raceLobby();
    const bool in = m_race.state == api::RaceState::Waiting || m_race.state == api::RaceState::Starting;
    const uint32_t event = in ? m_race.lobbyId : 0;
    if (event && !m_event)
    {
        m_targetBefore = m_target;
        m_target = api::Scope::Event;
        if (!api::AllChats)
        {
            m_saved.filter = Filter::Event;
            m_scroll = 0;
        }
    }
    else if (!event && m_event)
    {
        if (m_target == api::Scope::Event)
            m_target = m_targetBefore;
        if (filter() == Filter::Event)
            m_scroll = 0;
        m_eventChat = false;
        if (m_saved.filter == Filter::Event)
            m_saved.filter = BaseFilter;
    }
    m_event = event;
}

// Which races qualify changes without the list.
static const int64_t RacesEveryUs = 1000000;
static bool sameRace(const api::Race& a, const api::Race& b)
{
    return a.lobbyId == b.lobbyId && a.raceHash == b.raceHash && a.kind == b.kind && a.reward == b.reward && a.stage == b.stage && a.host == b.host
        && a.lobby == b.lobby && a.players == b.players && a.max == b.max && a.ownLobby == b.ownLobby && a.fit == b.fit && a.rating == b.rating
        && a.mine == b.mine && a.cap == b.cap && a.why == b.why && a.said == b.said && a.notify == b.notify && a.priority == b.priority;
}

void Menu::read(int64_t nowUs)
{
    const api::Revisions now = m_net.revisions();
    const bool first = !m_known;
    m_known = true;
    if (first || now.status != m_seen.status || (m_status.chatWaitSeconds > 0 && nowUs - m_statusUs >= 1000000))
    {
        m_statusUs = nowUs;
        m_status = m_net.status();
        m_ghostAsked = m_ghostAsked && m_status.ghostOffWorld;
        if (api::RoamLobbies && m_status.moves > m_moves && !m_status.lobby.empty())
            note(format(m_status.moved == api::MoveWhy::Merge ? TxMovedToJoin : TxYouAreIn, m_status.lobby));
        m_moves = m_status.moves;
        if (api::GhostChoice && m_status.online && !m_wasOnline && m_saved.solid >= 0)
            m_net.setSolid(m_saved.solid == 1);
        m_wasOnline = m_status.online;
        ++m_version;
    }
    if (first || now.races != m_seen.races || nowUs - m_racesUs >= RacesEveryUs)
    {
        std::vector<api::Race> races = m_net.races();
        m_racesUs = nowUs;
        if (!std::equal(races.begin(), races.end(), m_races.begin(), m_races.end(), sameRace))
        {
            m_races.swap(races);
            ++m_version;
        }
    }
    if (first || now.lobbies != m_seen.lobbies)
    {
        m_lobbies = m_net.lobbies();
        ++m_version;
    }
    if (first || now.worlds != m_seen.worlds)
        readWorlds();
    if (first || now.panel != m_seen.panel)
    {
        m_panel = m_net.racePanel();
        ++m_version;
    }
    if (first || now.raceLobby != m_seen.raceLobby)
    {
        readRaceLobby();
        for (const api::RaceNotice& n : m_net.raceNotices())
        {
            if (int32_t(n.id - m_raceNotice) <= 0)
                continue;
            m_raceNotice = n.id;
            if (!first && n.note < api::RaceNote::Count)
                news(n);
        }
        readResult(first);
        ++m_version;
    }
    if (first || now.chat != m_seen.chat || now.raceLobby != m_seen.raceLobby)
    {
        m_messages[1] = m_net.messages(api::Scope::Lobby);
        m_messages[2] = api::AllChats ? m_net.messages(api::Scope::Global) : std::vector<api::Message>();
        m_messages[3] = m_event ? m_net.messages(api::Scope::Event) : std::vector<api::Message>();
        m_messages[0] = together(together(m_messages[1], m_messages[2]), m_messages[3]);
        ++m_version;
    }
    m_seen = now;
}

void Menu::setAsk(Ask ask)
{
    if (m_ask == ask)
        return;
    m_ask = ask;
    m_askLobby = m_race.lobbyId;
    ++m_version;
}

// What is asked ends with its lobby and as it starts; a car to choose asks by itself.
void Menu::checkAsk()
{
    if (choosing() && m_visible && m_ask != Ask::Car)
    {
        close();
        setAsk(Ask::Car);
    }
    else if (!choosing() && m_ask == Ask::Car)
        setAsk(Ask::None);
    if (m_ask == Ask::None)
        return;
    if (!inRace() || m_race.lobbyId != m_askLobby || m_race.state == api::RaceState::Starting)
        setAsk(Ask::None);
    else if (m_ask == Ask::Start && (!m_race.mine || (m_race.players < 2 && !(m_askSolo && m_race.solo))))
        setAsk(Ask::Options);
    else if (m_ask == Ask::Start && m_race.players >= 2)
        m_askSolo = false;
}

// The first letter as a capital.
std::string capital(const std::string& utf8)
{
    std::string s = utf8;
    const auto byte = [&](size_t i) { return i < s.size() ? uint8_t(s[i]) : 0; };
    if (byte(0) >= 'a' && byte(0) <= 'z')
        s[0] = char(s[0] - 0x20);
    else if (byte(0) == 0xc3 && byte(1) >= 0xa0 && byte(1) <= 0xbe && byte(1) != 0xb7)
        s[1] = char(byte(1) - 0x20);
    else if (byte(0) == 0xc5 && byte(1) == 0xa1)
        s[1] = char(0xa0);
    return s;
}

std::string Menu::raceName() const
{
    return capital(text(Text(TxCircuit + int(m_race.kind))));
}

std::string Menu::raceCount() const
{
    return std::to_string(m_race.players) + "/" + std::to_string(m_race.max);
}

std::string Menu::labelText() const
{
    return !inRace() ? "" : m_race.state == api::RaceState::Asking ? text(TxJoiningRace) : choosing() ? raceName() : raceName() + " " + raceCount();
}

std::string Menu::waitingText(int dots) const
{
    return inRace() && m_race.state == api::RaceState::Waiting && m_race.players < m_race.max ? text(TxWaiting) + std::string(size_t(dots), '.') : "";
}

std::string Menu::secondText(int dots) const
{
    return inRace() && m_race.state == api::RaceState::Starting ? format(TxRaceStarting, std::max(1, m_race.startsIn)) : waitingText(dots);
}

std::string Menu::startText(bool question) const
{
    const int free = std::max(0, m_race.max - m_race.players);
    if (free == 0)
        return text(question ? TxStartFullAsk : TxStartFull);
    return free == 1 ? text(question ? TxStartOneAsk : TxStartOne) : format(question ? TxStartAsk : TxStart, free);
}

std::string Menu::raceNoteText(const api::RaceNotice& n) const
{
    if (n.note == api::RaceNote::Said)
        return n.name;
    if (n.note == api::RaceNote::Started || n.note == api::RaceNote::Friends)
        return text(n.note == api::RaceNote::Started ? TxNoteStarted : TxNoteFriends);
    if (n.note == api::RaceNote::Loaner || n.note == api::RaceNote::NoLoaner)
        return format(n.note == api::RaceNote::Loaner ? TxNoteLoaner : TxNoteNoLoaner, n.name);
    const Text t = Text(TxNoteLeftAlone + int(n.note));
    const char* kind = text(Text(TxCircuit + int(n.kind)));
    if (n.note == api::RaceNote::Power)
        return format(t, n.number, n.of);
    if (n.note == api::RaceNote::Stage || n.note == api::RaceNote::StageAny)
        return format(t, n.number);
    if (n.note == api::RaceNote::Replaced || n.note == api::RaceNote::NewHost)
    {
        char out[512];
        snprintf(out, sizeof(out), text(t), n.name.c_str(), kind);
        return out;
    }
    if (n.note == api::RaceNote::YouHost)
        return format(t, std::string(kind));
    return n.note == api::RaceNote::CalledOff || n.note == api::RaceNote::HostAway ? format(t, n.name)
         : n.note == api::RaceNote::Nobody ? format(t, n.number) : text(t);
}

void Menu::news(const api::RaceNotice& n)
{
    m_news.push_back({ raceNoteText(n), n.ofRace ? EventColors[int(n.kind)] : AccentColor, m_now, 0 });
    if (m_news.size() > size_t(LinesKept))
        m_news.erase(m_news.begin());
}

void Menu::readResult(bool first)
{
    m_raceFee = m_net.raceFee();
    const api::RaceResult r = m_net.raceResult();
    const bool same = r.id == m_result.id;
    m_result = r;
    if (same || first || r.end == api::RaceEnd::None)
        return;
    m_resultLeft = ResultUs;
    m_resultAt = m_resultTick = m_now;
    m_resultSeen = false;
}

// Its time runs while it shows.
void Menu::resultFrame(int64_t nowUs)
{
    const int64_t passed = nowUs - m_resultTick;
    m_resultTick = nowUs;
    if (m_resultLeft <= 0)
        return;
    const int64_t before = m_resultLeft;
    if (inRace() && m_race.state == api::RaceState::Starting)
        m_resultLeft = 0;
    else if (resultUp() && m_resultSeen)
        m_resultLeft -= passed;
    if (nowUs - m_resultAt >= ResultWaitUs)
        m_resultLeft = 0;
    if (before > 0 && m_resultLeft <= 0)
        ++m_version;
}

std::vector<std::string> Menu::raceInfo(bool leaving) const
{
    std::vector<std::string> out;
    const api::RaceFacts& f = m_race.facts;
    const bool alone = m_race.mine && m_race.players < 2;
    if (leaving)
    {
        if (f.fee > 0)
            out = { text(TxLeaveFree), format(TxQuitCosts, f.fee) };
        return out;
    }
    if (f.counts == api::Counts::Yes)
        out.push_back(text(TxCounts));
    else if (f.counts != api::Counts::Unknown)
    {
        static const Text Why[] = { TxWhyWon, TxWhyLater, TxWhySponsor, TxWhyContract, TxWhyMoreWins, TxWhySuv, TxWhyStory };
        const bool known = f.counts >= api::Counts::Won && f.counts <= api::Counts::Story;
        out.push_back(std::string(text(TxCountsNot)) + (known ? std::string(" ") + text(Why[int(f.counts) - int(api::Counts::Won)]) : ""));
    }
    if (alone)
    {
        if (f.fee > 0)
            out.push_back(format(TxQuitCosts, f.fee));
        return out;
    }
    if (f.outpaced)
        out.push_back(text(TxOutpaced));
    if (f.even)
        out.push_back(text(TxEven));
    if (f.fee > 0)
        out.push_back(format(TxQuitCosts, f.fee));
    return out;
}

std::vector<std::string> Menu::carInfo() const
{
    std::vector<std::string> out;
    if (!api::CarSwitch || !m_race.loaner.empty())
        return out;
    if (m_race.strong > 0)
        out.push_back(format(TxCarSwitched, m_race.strong));
    if (m_race.weak && m_race.strong > 0 && m_race.facts.even)
        out.push_back(text(TxCarAdjusted));
    else if (m_race.weak && m_race.rating > 0 && m_race.of > 0)
        out.push_back(format(TxCarWeak, m_race.rating, m_race.of));
    return out;
}

// A long name is cut, its rating stays.
std::string Menu::carText() const
{
    const std::string rating = m_race.rating > 0 ? " - " + std::to_string(m_race.rating) : "";
    const float room = 400 - 16 - 2 * Side - m_glyphs.width(format(TxCarIs, rating), 0.9f);
    return format(TxCarIs, m_glyphs.fit(m_race.car, room, 0.9f) + rating);
}

std::string Menu::whoText() const
{
    const bool all = m_race.who == api::Who::Everyone;
    return format(TxWho, all || !m_race.whoStage ? std::string(text(all ? TxEveryone : TxSimilar)) : format(TxWhoStage, m_race.whoStage));
}

std::string Menu::strongText(const api::Race& race) const
{
    switch (race.why)
    {
    case api::Why::StageAny: return format(TxNoteStageAny, race.cap);
    case api::Why::Kind: return text(TxNoteNoKind);
    case api::Why::NotAllowed: return text(TxNoteNotAllowed);
    case api::Why::Said: return race.said;
    case api::Why::Full: return text(TxNoteFull);
    default: return race.cap ? format(TxNoteStage, race.cap) : format(TxNotePower, race.mine, race.rating);
    }
}

std::vector<std::string> Menu::resultTexts() const
{
    typedef api::RaceEnd E;
    const api::RaceResult& r = m_result;
    std::vector<std::string> out;
    switch (r.end)
    {
    case E::None:
        return out;
    case E::Place:
        out.push_back(r.place == 1 ? std::string(text(TxYouWon)) : format(TxPlace, r.place));
        break;
    case E::Unfinished:
        out.push_back(text(TxUnfinished));
        break;
    case E::Cut:
        out.push_back(text(TxCut));
        break;
    case E::Quit:
        out.push_back(text(TxYouQuit));
        break;
    case E::Off:
        out.push_back(text(TxNotHeld));
        if (r.off == api::RaceOff::Host)
            out.push_back(format(TxOffHost, r.who));
        else if (r.off != api::RaceOff::None)
            out.push_back(text(Text(TxOffOthers + int(r.off) - int(api::RaceOff::Others))));
        return out;
    }
    if (r.alone)
        out.push_back(text(TxOthersQuit));
    if (!r.winner.empty())
        out.push_back(format(TxWinnerIs, r.winner));
    if (!r.heats.empty())
    {
        std::string heats;
        for (size_t k = 0; k < r.heats.size(); ++k)
        {
            char one[96];
            snprintf(one, sizeof(one), text(TxHeatIs), int(k + 1), r.heats[k] ? std::to_string(r.heats[k]).c_str() : "-");
            heats += std::string(heats.empty() ? "" : ",  ") + one;
        }
        out.push_back(heats);
    }
    if (r.points > 0)
        out.push_back(format(TxPointsAre, r.points));
    if (r.prize > 0)
        out.push_back(format(TxPrizeIs, r.prize));
    if (r.fee > 0)
        out.push_back(format(TxFeePaid, r.fee));
    if (r.career != api::RaceCareer::None)
        out.push_back(text(Text(TxCareerTook + int(r.career) - int(api::RaceCareer::Took))));
    if (r.engine)
        out.push_back(format(TxEngineIs, std::string(r.engine > 0 ? "+" : "") + std::to_string(r.engine) + " %"));
    return out;
}

// Takes the answers of what was asked.
void Menu::answers()
{
    const auto done = [&](api::Ticket& ticket, api::Result* out) {
        if (!ticket)
            return false;
        *out = m_net.result(ticket);
        if (*out == api::Result::Pending)
            return false;
        ++m_version;
        return true;
    };
    api::Result r;
    if (done(m_join, &r))
    {
        const std::string reason = m_net.reason(m_join);
        m_join = 0;
        std::string why;
        for (const api::Race& race : r == api::Result::NotAllowed ? m_net.races() : std::vector<api::Race>())
            if (race.lobbyId == m_cardUp.lobbyId && race.fit == api::CarFit::Strong)
                why = strongText(race);
        if (r == api::Result::Ok)
            m_waitingNotice.clear();
        note(why.empty() ? joinAnswer(r, reason) : why);
    }
    if (done(m_panelJoin, &r))
    {
        const std::string reason = m_net.reason(m_panelJoin);
        m_panelJoin = 0;
        m_panelAnswerUs = m_now;
        if (r == api::Result::Ok)
        {
            m_waitingNotice.clear();
            note(joinAnswer(r, reason));
        }
        else
        {
            m_panelWhy = joinAnswer(r, reason);
            m_panelWhyUntil = m_now + PanelWhyUs;
        }
    }
    if (done(m_list, &r))
    {
        m_list = 0;
        m_listKnown = true;
        m_listError = r == api::Result::Ok ? "" : text(resultText(r));
    }
    if (done(m_find, &r))
    {
        m_foundKnown = r == api::Result::Ok && m_net.foundLobby(m_find, &m_found);
        m_find = 0;
        if (m_page == Page::Find)
            m_error = m_foundKnown ? "" : r == api::Result::Ok || r == api::Result::Gone ? text(TxNotFound) : text(resultText(r));
    }
    if (done(m_enter, &r))
    {
        m_enter = 0;
        m_switchedUntil = m_now + SwitchedUs;
        m_listedUs = m_now;
        m_listError.clear();
        m_chosen.clear();
        if (r == api::Result::Ok)
        {
            note(format(TxYouAreIn, m_enterName));
            close();
        }
        else
        {
            m_error = text(resultText(r));
            if (!m_open)
                note(m_error);
        }
    }
    if (done(m_send, &r))
    {
        m_send = 0;
        if (r != api::Result::Ok && r != api::Result::Limited)
            note(text(TxNotSent));
    }
}

// A short notice on the right; waits for free roam.
// What a join's answer says.
std::string Menu::joinAnswer(api::Result r, const std::string& reason) const
{
    const std::string said = r == api::Result::Refused ? reason : "";
    if (r == api::Result::Ok)
        return text(TxJoinedRace);
    if (r == api::Result::NotAllowed && reason == "friends")
        return text(TxNoteFriends);
    if (r == api::Result::Full)
        return text(TxNoteFull);
    if (r == api::Result::Started)
        return text(TxNoteStarted);
    if (r == api::Result::NotAllowed)
        return text(TxNoteNotAllowed);
    if (r == api::Result::Refused || r == api::Result::Failed)
        return said.empty() ? text(TxNoteNotTaken) : said;
    return r == api::Result::Gone ? text(TxRaceGone) : text(resultText(r));
}

void Menu::note(const std::string& text)
{
    m_waitingNotice = text;
}

Text Menu::resultText(api::Result result) const
{
    switch (result)
    {
    case api::Result::Full:
        return TxLobbyFull;
    case api::Result::Gone:
        return TxLobbyGone;
    case api::Result::Taken:
        return TxNameTaken;
    case api::Result::BadName:
        return TxBadName;
    case api::Result::Limited:
        return TxTooMany;
    case api::Result::NoConnection:
        return TxNoConnection;
    default:
        return TxNotNow;
    }
}

std::string Menu::format(Text t, const std::string& s) const
{
    char out[512];
    snprintf(out, sizeof(out), text(t), s.c_str());
    return out;
}

std::string Menu::format(Text t, int n) const
{
    char out[256];
    snprintf(out, sizeof(out), text(t), n);
    return out;
}

std::string Menu::format(Text t, int a, int b) const
{
    char out[512];
    snprintf(out, sizeof(out), text(t), a, b);
    return out;
}

std::string Menu::eventText(const api::Race& race) const
{
    char out[256];
    const std::string count = std::to_string(race.players) + "/" + std::to_string(race.max);
    snprintf(out, sizeof(out), text(TxJoinEvent), capital(text(Text(TxCircuit + int(race.kind)))).c_str(), std::to_string(race.stage).c_str(),
             count.c_str());
    const std::string whole = out;
    return race.stage ? whole : whole.substr(0, whole.find(" - ")) + " (" + count + ")";
}

std::string Menu::entering() const
{
    return format(m_enterCreates ? TxCreatingLobby : TxJoiningLobby, m_enterName);
}

// The event's text on at most two lines, the stage on its own.
std::vector<std::string> Menu::eventLines(const api::Race& race, float room)
{
    const std::string whole = eventText(race);
    const size_t dash = whole.rfind(" - ");
    if (m_glyphs.width(whole, 0.9f) <= room || dash == std::string::npos)
        return { m_glyphs.fit(whole, room, 0.9f) };
    return { m_glyphs.fit(whole.substr(0, dash), room, 0.9f), m_glyphs.fit(whole.substr(dash + 3), room, 0.9f) };
}

const char* Menu::keyboardTitle(Keyboard what) const
{
    return text(what == Keyboard::Chat ? TxMessage : what == Keyboard::World ? TxWorldName : TxLobbyName);
}

// A taken change closes the page, naming the world.
void Menu::readWorlds()
{
    m_worlds = m_net.worlds();
    const api::WorldMove move = m_net.worldMove();
    if (move.id && move.done && (m_moveAsked || (m_move.id == move.id && !m_move.done)))
    {
        m_moveAsked = false;
        note(format(TxYouAreIn, worldNamed(move.name)));
        if (m_page == Page::Worlds)
            close();
    }
    m_move = move;
    ++m_version;
}

void Menu::changeWorld(const std::string& name)
{
    const api::Result r = m_net.changeWorld(name);
    m_moveAsked = m_moveAsked || r == api::Result::Ok;
    m_error = r == api::Result::BadName || r == api::Result::NotAllowed ? text(TxBadName)
            : r == api::Result::Ok || r == api::Result::Busy ? "" : text(resultText(r));
}

std::string Menu::worldLabel(const api::World& w) const
{
    if (w.number)
        return format(w.noGhost ? TxWorldNoGhost : TxWorldN, w.number);
    return w.name.empty() ? text(TxMainWorld) : w.name;
}

std::string Menu::worldNamed(const std::string& name) const
{
    for (const api::World& w : m_worlds)
        if (w.name == name && w.number)
            return format(TxWorldN, w.number);
    return name.empty() ? text(TxMainWorld) : "\"" + name + "\"";
}

std::string Menu::worldWaitText() const
{
    if (!m_move.id || m_move.done || m_move.wait == api::WorldWait::None)
        return "";
    const Text t = m_move.wait == api::WorldWait::Race ? TxWorldAfterRace : m_move.wait == api::WorldWait::Outrun ? TxWorldAfterOutrun
                 : TxWorldAfterLobby;
    return format(t, worldNamed(m_move.name));
}

void Menu::close()
{
    if (!m_open)
        return;
    m_open = false;
    go(Page::Main);
}

void Menu::go(Page page)
{
    m_page = page;
    m_eventChat = false;
    m_scroll = m_content = 0;
    m_error.clear();
    m_chosen.clear();
    m_ghostAsked = false;
    ++m_version;
    if (page == Page::Lobbies && m_open)
        m_listedUs = m_now - ListEveryUs;
    if (page == Page::Find)
        m_foundKnown = false;
    if (page == Page::Worlds)
        m_worldsAskedUs = m_now - WorldsEveryUs;
}

void Menu::tap(float x, float y)
{
    if (!m_visible)
        return;
    if (resultUp() && Area{ ResultBox.x0, ResultBox.y0, ResultBox.x1, m_resultBottom }.contains(x, y))
    {
        m_resultLeft = 0;
        ++m_version;
        return;
    }
    const Area label = { m_labelLeft, IconTouch.y0, IconTouch.x0, IconTouch.y1 };
    if (m_ask == Ask::Car && !m_askArea.contains(x, y))
    {
        act(ActCancel, 0);
        return;
    }
    if (label.contains(x, y))
    {
        const bool asks = m_ask == Ask::None && m_race.state != api::RaceState::Starting;
        close();
        setAsk(asks ? Ask::Options : Ask::None);
        return;
    }
    if (m_ask != Ask::None && !m_askArea.contains(x, y))
        setAsk(Ask::None);
    if (IconTouch.contains(x, y))
    {
        if (m_open)
            close();
        else
        {
            m_open = true;
            go(Page::Main);
        }
        return;
    }
    if (!takesTouches() && !(m_panelTop > 0 && Area{ Pane.x0, m_panelTop, Pane.x1, m_panelBottom }.contains(x, y)))
        return;
    for (size_t i = m_hits.size(); i-- > 0;)
        if (m_hits[i].area.contains(x, y))
        {
            const Hit h = m_hits[i];
            act(h.action, h.index);
            return;
        }
}

void Menu::drag(float x, float y, float dy)
{
    const Area& pane = m_page == Page::Chat ? ChatPane : Pane;
    if (!m_open || !pane.contains(x, y))
        return;
    const float scroll = std::min(std::max(m_scroll + (m_page == Page::Chat ? dy : -dy), 0.0f), std::max(0.0f, m_content - m_room));
    if (scroll == m_scroll)
        return;
    m_scroll = scroll;
    ++m_version;
}

void Menu::typed(Keyboard what, const std::string& utf8)
{
    const size_t first = utf8.find_first_not_of(' '), last = utf8.find_last_not_of(' ');
    if (first == std::string::npos)
        return;
    const std::string text = utf8.substr(first, last - first + 1);
    ++m_version;
    if (what == Keyboard::Chat)
    {
        if (m_writing == api::Scope::Event && !m_event)
        {
            note(this->text(TxNotSent));
            return;
        }
        m_send = m_net.sendChat(m_writing, text);
        m_scroll = 0;
    }
    else if (what == Keyboard::Find)
    {
        m_findName = text;
        m_error.clear();
        m_foundKnown = false;
        m_chosen.clear();
        m_find = m_net.findLobby(text);
    }
    else if (what == Keyboard::Create)
    {
        m_createName = text;
        m_error.clear();
    }
    else if (what == Keyboard::World && m_open && m_page == Page::Worlds)
        changeWorld(text);
}

void Menu::enter(const std::string& name, api::Ticket ticket, bool created)
{
    m_enter = ticket;
    m_enterName = name;
    m_enterCreates = created;
    m_error.clear();
}

void Menu::act(Action action, int index)
{
    ++m_version;
    const bool mayEnter = m_status.canSwitch && !m_enter;
    switch (action)
    {
    case ActBack:
        if (m_page == Page::Main)
            close();
        else
            go(m_page == Page::Find || m_page == Page::Create ? Page::Lobbies : Page::Main);
        break;
    case ActRaces:
        go(Page::Races);
        break;
    case ActChat:
        if (api::PlayerChat)
            go(Page::Chat);
        break;
    case ActLobbies:
        if (api::RoamLobbies)
            go(Page::Lobbies);
        break;
    case ActSettings:
        go(Page::Settings);
        break;
    case ActJoin:
        if (index < int(m_races.size()) && m_races[size_t(index)].fit == api::CarFit::Strong)
            note(strongText(m_races[size_t(index)]));
        else if (index < int(m_races.size()) && !m_join && !m_cardWanted)
        {
            m_card = { m_races[size_t(index)].lobbyId, m_races[size_t(index)].raceHash };
            m_cardWanted = true;
            close();
        }
        break;
    case ActFilterAll:
    case ActFilterLobby:
    case ActFilterGlobal:
    case ActFilterEvent:
        m_saved.filter = Filter(action - ActFilterAll);
        m_eventChat = false;
        m_scroll = 0;
        break;
    case ActTarget:
        m_target = m_target == api::Scope::Lobby ? api::Scope::Global
                 : m_target == api::Scope::Global && m_event ? api::Scope::Event : api::Scope::Lobby;
        break;
    case ActWrite:
        if (m_status.chatWaitSeconds <= 0)
        {
            m_keyboard = Keyboard::Chat;
            m_writing = target();
        }
        break;
    case ActLobby:
        if (mayEnter && index < int(m_lobbies.size()) && !m_lobbies[size_t(index)].current)
        {
            const std::string name = m_lobbies[size_t(index)].name;
            if (m_chosen == name)
                enter(name, m_net.switchLobby(name), false);
            m_chosen = name;
        }
        break;
    case ActFind:
        if (api::OwnLobbies)
            go(Page::Find);
        break;
    case ActCreate:
        if (api::OwnLobbies)
            go(Page::Create);
        break;
    case ActFindName:
        m_keyboard = Keyboard::Find;
        break;
    case ActFound:
        if (mayEnter && m_foundKnown && !m_found.current && m_found.name != m_status.lobby)
        {
            if (m_chosen == m_found.name)
                enter(m_found.name, m_net.switchLobby(m_found.name), false);
            m_chosen = m_found.name;
        }
        break;
    case ActCreateName:
        m_keyboard = Keyboard::Create;
        break;
    case ActPublic:
    case ActPrivate:
        m_createPublic = action == ActPublic;
        break;
    case ActMake:
        if (mayEnter && !m_createName.empty())
            enter(m_createName, m_net.createLobby(m_createName, m_createPublic, api::Regions[0]), true);
        break;
    case ActGhost:
    case ActSolid:
        if (m_status.ghostOffWorld)
        {
            m_ghostAsked = m_ghostAsked || action == ActGhost;
            break;
        }
        m_saved.solid = action == ActSolid;
        m_net.setSolid(action == ActSolid);
        break;
    case ActStreamOn:
    case ActStreamOff:
        m_saved.stream = action == ActStreamOn;
        break;
    case ActHideOn:
    case ActHideOff:
        m_saved.hideEvents = action == ActHideOn;
        m_net.setHideEvents(m_saved.hideEvents);
        break;
    case ActWorlds:
        if (!api::RoamLobbies)
            go(Page::Worlds);
        break;
    case ActWorld:
        if (index < int(m_worlds.size()) && !m_worlds[size_t(index)].current)
            changeWorld(m_worlds[size_t(index)].name);
        break;
    case ActOwnWorld:
        m_keyboard = Keyboard::World;
        break;
    case ActAskStart:
        if (!m_status.canHost)
            break;
        m_askSolo = m_race.solo;
        setAsk(Ask::Start);
        break;
    case ActCar:
        if (api::CarSwitch && m_race.loaner.empty())
            m_net.nextCar();
        break;
    case ActWho:
        if (m_status.canHost)
            m_net.nextWho();
        break;
    case ActOpen:
        if (!m_net.openRace())
            note(text(TxNotNow));
        break;
    case ActCancel:
        m_net.leaveRace();
        break;
    case ActAskLeave:
        setAsk(Ask::Leave);
        break;
    case ActEventChat:
        if (!api::PlayerChat)
            break;
        setAsk(Ask::None);
        m_open = true;
        go(Page::Chat);
        m_eventChat = true;
        break;
    case ActYes:
    {
        if (m_ask != Ask::Start)
            m_join = 0;
        const bool done = m_ask == Ask::Start ? m_net.startRace(m_askSolo) : m_net.leaveRace();
        if (!done)
            note(text(TxNotNow));
        setAsk(Ask::None);
        break;
    }
    case ActNo:
        setAsk(Ask::Options);
        break;
    case ActNothing:
        break;
    case ActPanelJoin:
    case ActPanelNext:
    case ActPanelNew:
    case ActPanelFriends:
        panelAct(action);
        break;
    }
}

Keyboard Menu::takeKeyboard()
{
    const Keyboard wanted = m_keyboard;
    m_keyboard = Keyboard::None;
    return wanted;
}

bool Menu::takeCard(CardRequest* out)
{
    if (!m_cardWanted)
        return false;
    m_cardWanted = false;
    *out = m_cardUp = m_card;
    return true;
}

void Menu::cardOpened(bool opened, bool known)
{
    if (!opened)
        note(text(known ? TxNotNow : TxRaceGone));
}

void Menu::cardAnswered(bool yes)
{
    if (!yes)
    {
        m_net.dismissRace(m_cardUp.lobbyId);
        return;
    }
    read(m_now);
    for (const api::Race& r : m_races)
        if (r.lobbyId == m_cardUp.lobbyId && r.fit == api::CarFit::Strong)
        {
            note(strongText(r));
            return;
        }
        else if (r.lobbyId == m_cardUp.lobbyId)
        {
            m_join = m_net.joinRace(r.lobbyId);
            note(text(TxJoiningRace));
            return;
        }
    note(text(TxRaceGone));
}

// ---- Picture ----

void Menu::hit(const Area& area, Action action, int index)
{
    m_hits.push_back({ area, action, index });
}

// Clamps a scroll to the content; returns it.
float Menu::scrolled(float* scroll, float content, float room)
{
    *scroll = std::min(std::max(*scroll, 0.0f), std::max(0.0f, content - room));
    return *scroll;
}

// The pane with its title; returns the room below.
Area Menu::frameOf(DrawList& d, const Area& pane, const std::string& title, float share)
{
    d.fill(pane, PageFill);
    const Area bar = { pane.x0, pane.y0, pane.x1, pane.y0 + TitleHeight };
    const std::string shown = (m_page == Page::Main ? "" : "<  ") + title;
    const float whole = pane.x1 - pane.x0, wide = std::min(std::max(whole * share, d.glyphs().width(shown, 1) + Side + 26), whole - 4);
    d.bar({ bar.x0, bar.y0, bar.x0 + wide, bar.y1 }, PageRow);
    d.fill({ bar.x0, bar.y0, bar.x0 + 4, bar.y1 }, AccentColor);
    d.fill({ pane.x0, bar.y1 - 1, pane.x1, bar.y1 }, RuleColor);
    d.text(d.glyphs().fit(shown, wide - Side - 20, 1), bar.x0 + Side,
           bar.y0 + (TitleHeight - d.glyphs().lineHeight(1)) / 2, 1, AccentColor);
    hit({ bar.x0, bar.y0, bar.x0 + wide, bar.y1 }, ActBack);
    return { pane.x0, bar.y1, pane.x1, pane.y1 };
}

// A row of the pane; returns where the next one starts.
float Menu::row(DrawList& d, float y, const std::string& text, Action action, bool chosen, bool enabled)
{
    const Area a = { Pane.x0 + 8, y, Pane.x1 - 8, y + RowHeight };
    d.bar(a, PageRow);
    d.text(d.glyphs().fit(text, a.x1 - a.x0 - 2 * Side, 1), a.x0 + Side, y + (RowHeight - d.glyphs().lineHeight(1)) / 2, 1,
           !enabled ? DimColor : chosen ? AccentColor : TextColor);
    if (enabled)
        hit(a, action);
    return y + RowHeight + RowGap;
}

float Menu::paragraph(DrawList& d, const Area& in, float y, const std::string& text, uint32_t color, float scale)
{
    for (const std::string& line : d.glyphs().wrap(text, in.x1 - in.x0 - 2 * Side, scale))
    {
        d.text(line, in.x0 + Side, y, scale, color);
        y += d.glyphs().lineHeight(scale);
    }
    return y;
}

void Menu::choice(DrawList& d, const Area& a, const std::string& text, bool chosen, Action action, bool enabled)
{
    d.fill(a, chosen ? ChosenRow : PageRow);
    const std::string shown = d.glyphs().fit(text, a.x1 - a.x0 - 8, 0.9f);
    d.text(shown, (a.x0 + a.x1 - d.glyphs().width(shown, 0.9f)) / 2, (a.y0 + a.y1 - d.glyphs().lineHeight(0.9f)) / 2, 0.9f,
           !enabled ? DimColor : chosen ? 0xffffffffu : TextColor);
    hit(a, action);
}

std::string Menu::ping() const
{
    return m_status.pingMs >= 0 ? std::to_string(m_status.pingMs) + " ms" : "";
}

std::string Menu::statusLine() const
{
    std::string s;
    const auto add = [&](const std::string& part) {
        if (!part.empty())
            s += (s.empty() ? "" : "  -  ") + part;
    };
    if (m_status.capacity > 0)
        add(std::to_string(m_status.players) + "/" + std::to_string(m_status.capacity));
    else if (m_status.players > 0)
        add(format(TxHereShown, m_status.players, m_status.shownCars));
    add(ping());
    return s;
}

void Menu::drawIcon(DrawList& d)
{
    d.rounded(IconArea, Backing);
    const bool races = !m_open && joinable() && !inRace();
    const Icon which = m_open ? Icon::Cross : !races ? Icon::Online : Icon(int(Icon::Circuit) + int(m_races[m_shown].kind));
    const float x = (IconArea.x0 + IconArea.x1) / 2, y = (IconArea.y0 + IconArea.y1) / 2, half = (m_open ? 34.0f : races ? 47.0f : 44.0f) / 2;
    if (races)
        m_pulseQuad = int(d.quads().size());
    d.icon(which, { x - half, y - half, x + half, y + half },
           m_open ? AccentColor : races ? EventColors[int(m_races[m_shown].kind)] : TextColor);
    if (races)
        d.icon(Icon::Dot, { IconArea.x1 - 10, IconArea.y0 - 4, IconArea.x1 + 4, IconArea.y0 + 10 }, YesColor);
}

// A race's type, its box's left and middle.
void Menu::drawRaceIcon(DrawList& d, api::RaceKind kind, float x, float y, bool dim)
{
    d.icon(Icon(int(Icon::Circuit) + int(kind)), { x, y - 22, x + 44, y + 22 }, dim ? DimColor : EventColors[int(kind)]);
}

// Contracts and swells once a period.
float pulseScale(int64_t us)
{
    const float phase = float(us % PulseUs) / float(PulseUs);
    return PulseSmall + (PulseLarge - PulseSmall) * (0.5f + 0.5f * std::cos(phase * 6.2831853f));
}

std::string Menu::enterText(const api::Race& race) const
{
    char out[256];
    snprintf(out, sizeof(out), text(TxEnterEvent), text(Text(TxCircuit + int(race.kind))),
             (std::to_string(race.players) + "/" + std::to_string(race.max)).c_str(), std::to_string(race.stage).c_str());
    const std::string whole = out;
    return race.stage ? whole : whole.substr(0, whole.rfind(" - "));
}

// The best race, left of the open menu's icon; the stage on a line of its own.
void Menu::drawEnter(DrawList& d)
{
    const Area& a = EnterBox;
    d.rounded(a, Backing);
    drawRaceIcon(d, m_races[m_shown].kind, a.x0 + 7, (a.y0 + a.y1) / 2);
    const std::string whole = m_join ? text(TxJoiningRace) : enterText(m_races[m_shown]);
    const size_t dash = m_join ? std::string::npos : whole.rfind(" - ");
    std::vector<std::string> lines = { whole };
    if (dash != std::string::npos)
        lines = { whole.substr(0, dash), whole.substr(dash + 3) };
    const float room = a.x1 - a.x0 - 56 - 8;
    float scale = Small;
    for (const std::string& l : lines)
        scale = std::min(scale, Small * room / std::max(room, d.glyphs().width(l, Small)));
    const float line = d.glyphs().lineHeight(scale);
    float y = (a.y0 + a.y1 - line * float(lines.size())) / 2;
    for (size_t i = 0; i < lines.size(); ++i, y += line)
        d.text(lines[i], a.x0 + 56, y, scale, i == 0 ? EventColors[int(m_races[m_shown].kind)] : TextColor);
    if (!m_join)
        hit(a, ActJoin, int(m_shown));
}

// The race lobby left of the icon.
void Menu::drawLabel(DrawList& d)
{
    const Area whole = { IconArea.x0 - LabelWidest, IconArea.y0, LabelRight, IconArea.y1 };
    const float room = whole.x1 - whole.x0 - 68;
    const std::string shown = d.glyphs().fit(labelText(), room, 1);
    const std::string widest = secondText(3);
    const float small = widest.empty() ? 0 : std::min(Small, Small * room / std::max(1.0f, d.glyphs().width(widest, Small)));
    const float wide = std::max(d.glyphs().width(shown, 1), widest.empty() ? 0 : d.glyphs().width(widest, small));
    const Area a = { std::floor(whole.x1 - 68 - wide), whole.y0, whole.x1, whole.y1 };
    m_labelLeft = a.x0 - 6;
    d.rounded(a, Backing);
    drawRaceIcon(d, m_race.kind, a.x0 + 7, (a.y0 + a.y1) / 2);
    const float scale = widest.empty() ? 1 : 0.9f, second = widest.empty() ? 0 : d.glyphs().lineHeight(small);
    const float y = a.y0 + (a.y1 - a.y0 - d.glyphs().lineHeight(scale) - second) / 2;
    d.text(shown, a.x0 + 58, y, scale, EventColors[int(m_race.kind)]);
    if (!widest.empty())
        d.text(secondText(m_dots), a.x0 + 58, y + d.glyphs().lineHeight(scale), small, AccentColor);
}

void Menu::askRow(DrawList& d, float y, const std::string& text_, Action action, bool enabled)
{
    const Area a = { m_askArea.x0 + 8, y, m_askArea.x1 - 8, y + m_askRow };
    d.bar(a, PageRow);
    d.text(d.glyphs().fit(text_, a.x1 - a.x0 - 2 * Side, 0.9f), a.x0 + Side, y + (m_askRow - d.glyphs().lineHeight(0.9f)) / 2, 0.9f,
           enabled ? TextColor : DimColor);
    if (enabled)
        hit(a, action);
}

// Host, track, stage, reward and laps, what is known of them.
std::vector<std::string> Menu::raceDetails(float width, float scale)
{
    std::vector<std::string> out;
    const auto add = [&](Text t, const std::string& value) {
        for (const std::string& line : m_glyphs.wrap(format(t, value), width, scale))
            out.push_back(line);
    };
    if (!m_race.mine)
        add(TxHostIs, m_race.host);
    if (!m_race.loaner.empty())
        add(TxCarIs, m_race.loaner);
    else if (api::CarSwitch && m_race.of > 0)
        add(TxHostRating, std::to_string(m_race.of));
    if (!m_race.track.empty())
        add(TxTrackIs, m_race.track + (m_race.heats > 1 ? " (+" + std::to_string(m_race.heats - 1) + ")" : ""));
    if (m_race.stage > 0)
        add(TxStageIs, std::to_string(m_race.stage));
    if (m_race.reward > 0)
        add(TxRewardIs, std::to_string(m_race.reward));
    if (m_race.laps > 0)
        add(TxLapsAre, (m_race.heats > 1 ? std::to_string(m_race.heats) + " x " : "") + std::to_string(m_race.laps));
    return out;
}

// The race lobby's options, or a confirmation, below the label.
void Menu::drawAsk(DrawList& d)
{
    m_streamTop = Pane.y0;
    if (m_ask == Ask::None)
        return;
    const float width = 400, pad = 8, button = 56, tall = 48, gap = 12;
    Area& a = m_askArea;
    a = { Pane.x1 - width, Pane.y0, Pane.x1, Pane.y0 };
    const bool choose = m_ask == Ask::Car, car = api::CarSwitch && m_race.loaner.empty() && !m_race.car.empty() && (choose || m_race.state == api::RaceState::Waiting);
    const bool hosts = m_race.mine && m_status.canHost, chat = api::PlayerChat && m_event;
    const bool options = m_ask == Ask::Options || choose, enough = m_race.players >= 2, start = enough || m_race.solo;
    const std::string question = m_ask == Ask::Start ? m_askSolo ? text(TxSoloAsk) : startText(true) : text(TxLeaveAsk);
    const float scale = options ? 0.9f : 1.0f, line = d.glyphs().lineHeight(scale), need = d.glyphs().lineHeight(Small);
    const bool who = options && !choose && m_status.canHost && m_race.who != api::Who::None;
    std::vector<std::string> lines = options ? raceDetails(width - 2 * pad - 2 * Side, scale)
                                                   : d.glyphs().wrap(question, width - 2 * button - 3 * gap - Side, scale);
    if (choose)
        lines = d.glyphs().wrap(text(TxChooseCar), width - 2 * pad - 2 * Side, scale);
    const float text_ = line * float(lines.size());
    if (options)
    {
        const int rows = choose ? (car ? 3 : 2) : (hosts ? 1 : 0) + (who ? 1 : 0) + (car ? 1 : 0) + 1 + (chat ? 1 : 0);
        const float rest = pad + (lines.empty() ? 0 : text_ + RowGap) + (hosts && !choose && !enough ? need + 4 : 0) + pad;
        const float each = std::floor((controls::PanelHeight - 6 - a.y0 - rest + RowGap) / float(rows)) - RowGap;
        m_askRow = std::min(RowHeight, std::max(SmallRow, each));
        a.y1 = a.y0 + rest + (m_askRow + RowGap) * float(rows) - RowGap;
    }
    else
        a.y1 = a.y0 + std::max(tall, text_) + 24;
    m_streamTop = a.y1 + pad;
    d.rounded(a, PageFill);
    hit(a, ActNothing);
    float y = options ? a.y0 + pad : (a.y0 + a.y1 - text_) / 2;
    for (const std::string& l : lines)
    {
        d.text(l, a.x0 + Side + (options ? pad : 0), y, scale, TextColor);
        y += line;
    }
    if (!options)
    {
        const float by = (a.y0 + a.y1 - tall) / 2, no = a.x1 - gap - button, yes = no - gap - button;
        const auto choose = [&](float x, Icon icon, uint32_t color, Action action) {
            d.fill({ x, by, x + button, by + tall }, PageRow);
            d.icon(icon, { x + (button - IconPixels) / 2, by + (tall - IconPixels) / 2, x + (button + IconPixels) / 2,
                           by + (tall + IconPixels) / 2 }, color);
            hit({ x - gap / 2, a.y0, x + button + gap / 2, a.y1 }, action);
        };
        choose(yes, Icon::Tick, YesColor, ActYes);
        choose(no, Icon::Cross, NoColor, ActNo);
        return;
    }
    y += lines.empty() ? 0 : RowGap;
    if (choose)
    {
        if (car)
        {
            askRow(d, y, carText(), ActCar, m_race.cars > 1);
            y += m_askRow + RowGap;
        }
        askRow(d, y, text(TxOpenRace), ActOpen, true);
        askRow(d, y + m_askRow + RowGap, text(TxCancel), ActCancel, true);
        return;
    }
    if (hosts)
    {
        askRow(d, y, startText(false), ActAskStart, start);
        y += m_askRow;
        if (!enough)
        {
            d.text(d.glyphs().fit(text(start ? TxAlone : TxNeedPlayer), width - 2 * Side, Small), a.x0 + pad + Side, y + 2, Small, WarnColor);
            y += need + 4;
        }
        y += RowGap;
    }
    if (car)
    {
        askRow(d, y, carText(), ActCar, m_race.cars > 1);
        y += m_askRow + RowGap;
    }
    if (who)
    {
        askRow(d, y, whoText(), ActWho, true);
        y += m_askRow + RowGap;
    }
    askRow(d, y, text(TxLeaveRace), ActAskLeave, true);
    if (chat)
        askRow(d, y + m_askRow + RowGap, text(TxOpenChat), ActEventChat, true);
}

// A box of small text; returns its end.
float Menu::infoBox(DrawList& d, float x0, float x1, float y, const std::vector<std::string>& texts, const std::vector<std::string>& first)
{
    if (texts.empty() && first.empty())
        return y;
    const float pad = 8, line = d.glyphs().lineHeight(Small), gap = 4;
    float tall = 2 * pad - gap;
    for (const auto* all : { &first, &texts })
        for (const std::string& t : *all)
            tall += line * float(d.glyphs().wrap(t, x1 - x0 - 2 * Side, Small).size()) + gap;
    d.rounded({ x0, y, x1, y + tall }, PageFill);
    const float end = y + tall;
    y += pad;
    for (const std::string& t : first)
        y = paragraph(d, { x0, y, x1, end }, y, t, WarnColor, Small) + gap;
    for (const std::string& t : texts)
        y = paragraph(d, { x0, y, x1, end }, y, t, TextColor, Small) + gap;
    return end;
}

// Beside the options; under the leave question.
void Menu::drawInfo(DrawList& d)
{
    if (m_ask == Ask::Options)
        infoBox(d, m_askArea.x0 - InfoGap - InfoWidth, m_askArea.x0 - InfoGap, m_askArea.y0, raceInfo(false), carInfo());
    else if (m_ask == Ask::Leave)
    {
        const float end = infoBox(d, m_askArea.x0, m_askArea.x1, m_askArea.y1 + InfoGap, raceInfo(true));
        m_streamTop = std::max(m_streamTop, end + InfoGap);
    }
}

// The last race's result, over the notice and the stream.
void Menu::drawResult(DrawList& d)
{
    if (!resultUp())
        return;
    const std::vector<std::string> texts = resultTexts();
    const float scale = 0.85f, left = ResultBox.x0 + 58, room = ResultBox.x1 - Side - left, pad = 10;
    const float first = d.glyphs().lineHeight(1), line = d.glyphs().lineHeight(scale);
    std::vector<std::string> head = d.glyphs().wrap(texts[0], room, 1), lines;
    for (size_t i = 1; i < texts.size(); ++i)
        for (const std::string& l : d.glyphs().wrap(texts[i], room, scale))
            lines.push_back(l);
    const float tall = std::max(56.0f, 2 * pad + first * float(head.size()) + line * float(lines.size()));
    m_resultBottom = ResultBox.y0 + tall;
    m_streamTop = m_resultBottom + 8;
    m_resultSeen = true;
    d.rounded({ ResultBox.x0, ResultBox.y0, ResultBox.x1, m_resultBottom }, PageFill);
    drawRaceIcon(d, m_result.kind, ResultBox.x0 + 7, ResultBox.y0 + 28);
    float y = ResultBox.y0 + pad + (lines.empty() && head.size() < 2 ? (tall - 2 * pad - first) / 2 : 0);
    for (const std::string& l : head)
    {
        d.text(l, left, y, 1, EventColors[int(m_result.kind)]);
        y += first;
    }
    for (const std::string& l : lines)
    {
        d.text(l, left, y, scale, TextColor);
        y += line;
    }
}

// What quitting costs, over the race's pause menu.
void Menu::drawFee(DrawList& d)
{
    const std::string said = format(TxQuitNow, m_raceFee);
    const float scale = 0.9f, wide = d.glyphs().width(said, scale) + 2 * Side, tall = d.glyphs().lineHeight(scale) + 14;
    const float x = std::floor((controls::PanelWidth - wide) / 2);
    d.rounded({ x, 24, x + wide, 24 + tall }, PageFill);
    d.text(said, x + Side, 31, scale, WarnColor);
}

void Menu::drawNotice(DrawList& d)
{
    if (m_notice.empty())
        return;
    const float scale = 0.9f, width = m_open ? 340.0f : 336.0f, line = d.glyphs().lineHeight(scale);
    std::vector<std::string> lines = d.glyphs().wrap(m_notice, width - 24, scale);
    if (lines.size() > 2)
    {
        lines[1] = d.glyphs().fit(lines[1] + " " + lines[2], width - 24, scale);
        lines.resize(2);
    }
    const float height = line * float(lines.size()) + 10, x1 = m_open ? m_noticeRight : Pane.x1;
    const float top = m_open ? Pane.y0 - 6 - height : m_streamTop;
    const Area a = { x1 - width, top, x1, top + height };
    m_streamTop = a.y1 + 8;
    d.fill(a, IconFill);
    d.fill({ a.x0, a.y0, a.x0 + 4, a.y1 }, AccentColor);
    float y = a.y0 + 5;
    for (const std::string& l : lines)
    {
        d.text(l, a.x0 + Side, y, scale, AccentColor);
        y += line;
    }
}

// The race's news, then chat as set; the newest lowest.
void Menu::drawStream(DrawList& d)
{
    const int chat = api::PlayerChat && m_saved.stream ? m_streamed : 0;
    if (m_open || (!chat && m_news.empty()))
        return;
    struct Block
    {
        std::vector<std::string> lines;
        uint32_t color;
        float    widest;
        int64_t  atUs;
    };
    const float scale = 0.85f, width = 300, gap = 4, line = d.glyphs().lineHeight(scale), dots = line * 0.8f;
    const float bottom = m_panelTop > 0 ? std::min(StreamBottom, m_panelTop - 8) : StreamBottom;
    const std::vector<api::Message>& all = streamed();
    std::vector<Block> blocks;
    float tall = 0;
    const auto add = [&](const std::string& said, uint32_t color, int64_t atUs, size_t most, float below) {
        Block b = { d.glyphs().wrap(said, width, scale), color, 0, atUs };
        if (b.lines.size() > most)
        {
            b.lines[most - 1] = d.glyphs().fit(b.lines[most - 1] + " " + b.lines[most], width, scale);
            b.lines.resize(most);
        }
        for (const std::string& l : b.lines)
            b.widest = std::max(b.widest, d.glyphs().width(l, scale));
        const float more = line * float(b.lines.size()) + (blocks.empty() ? 0 : gap);
        if (bottom - tall - more - below < m_streamTop)
            return false;
        tall += more;
        blocks.push_back(std::move(b));
        return true;
    };
    for (size_t i = m_news.size(); i-- > 0 && int(blocks.size()) < StreamLines;)
    {
        if (!add(m_news[i].text, m_news[i].color, m_news[i].atUs, 4, 0))
            break;
    }
    for (News& n : m_news)
        if (!n.untilUs && !blocks.empty())
            n.untilUs = m_now + NewsUs;
    int said = 0;
    while (said < chat && int(blocks.size()) < StreamMessages)
    {
        const api::Message& m = all[all.size() - 1 - size_t(said)];
        if (!add(m.name + ": " + m.text, scopeColor(m.scope), m.atUs, 2, chat > said + 1 ? dots : 0))
            break;
        ++said;
    }
    std::stable_sort(blocks.begin(), blocks.end(), [](const Block& a, const Block& b) { return a.atUs > b.atUs; });
    float y = bottom;
    for (const Block& b : blocks)
    {
        y -= line * float(b.lines.size());
        for (size_t k = 0; k < b.lines.size(); ++k)
            d.edged(b.lines[k], StreamRight - b.widest, y + line * float(k), scale, b.color);
        y -= gap;
    }
    if (chat > said && y + gap - dots >= m_streamTop)
        d.edged("...", StreamRight - d.glyphs().width("...", 1), y + gap - dots - line * 0.25f, 1, TextColor);
}

// Asks the host, in the middle of the screen.
void Menu::drawAway(DrawList& d)
{
    const float width = 460, pad = 18, title = 1.1f, scale = 0.9f, count = 1.5f;
    const std::vector<std::string> lines = d.glyphs().wrap(text(TxAwayText), width - 2 * pad, scale);
    const float first = d.glyphs().lineHeight(title), line = d.glyphs().lineHeight(scale), last = d.glyphs().lineHeight(count);
    const float tall = pad + first + 8 + line * float(lines.size()) + 6 + last + pad - 6;
    const float x = (controls::PanelWidth - width) / 2, top = std::floor((controls::PanelHeight - tall) / 2);
    d.rounded({ x, top, x + width, top + tall }, PageFill);
    const auto middle = [&](const std::string& s, float y, float size, uint32_t color) {
        d.text(s, x + (width - d.glyphs().width(s, size)) / 2, y, size, color);
    };
    middle(text(TxAwayTitle), top + pad, title, AccentColor);
    float y = top + pad + first + 8;
    for (const std::string& l : lines)
    {
        middle(l, y, scale, TextColor);
        y += line;
    }
    middle(std::to_string(m_race.awayIn), y + 6, count, WarnColor);
}

void Menu::drawMain(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxOnline));
    float y = in.y0 + RowGap;
    y = row(d, y, format(TxAllRaces, int(m_races.size())), ActRaces, false);
    if (api::PlayerChat)
        y = row(d, y, text(TxPlayerChat), ActChat, false);
    if (api::RoamLobbies)
        y = row(d, y, text(TxLobbies), ActLobbies, false);
    else
        y = row(d, y, text(TxChangeWorld), ActWorlds, false);
    row(d, y, text(TxSettings), ActSettings, false);
    const float line = d.glyphs().lineHeight(Small);
    float ty = in.y1 - 2 * line - 6;
    d.text(d.glyphs().fit(m_status.lobby, in.x1 - in.x0 - 2 * Side, Small), in.x0 + Side, ty, Small, TextColor);
    d.text(d.glyphs().fit(statusLine(), in.x1 - in.x0 - 2 * Side, Small), in.x0 + Side, ty + line, Small, DimColor);
}

void Menu::drawRaces(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxJoinRace));
    if (m_races.empty())
    {
        paragraph(d, in, in.y0 + 12, text(TxNoRaces), DimColor, 1);
        return;
    }
    const float height = 84, step = height + RowGap;
    m_room = in.y1 - in.y0 - RowGap;
    m_content = step * float(m_races.size());
    float y = in.y0 + RowGap - scrolled(&m_scroll, m_content, m_room);
    for (size_t i = 0; i < m_races.size(); ++i, y += step)
    {
        if (y < in.y0 || y + height > in.y1)
            continue;
        const api::Race& r = m_races[i];
        const Area a = { in.x0 + 8, y, in.x1 - 8, y + height };
        d.bar(a, PageRow);
        drawRaceIcon(d, r.kind, a.x0 + 4, a.y0 + 30, r.fit == api::CarFit::Strong);
        const float room = a.x1 - a.x0 - 66, line = d.glyphs().lineHeight(0.9f);
        const std::vector<std::string> lines = eventLines(r, room);
        hit(a, ActJoin, int(i));
        if (r.fit == api::CarFit::Strong)
        {
            d.text(d.glyphs().fit(eventText(r), room, Small), a.x0 + 52, a.y0 + 5, Small, DimColor);
            float wy = a.y0 + 5 + d.glyphs().lineHeight(Small), scale = WhyScale;
            while (scale > 0.6f && d.glyphs().lineHeight(scale) * float(d.glyphs().wrap(strongText(r), room, scale).size()) > a.y1 - wy)
                scale -= 0.04f;
            for (const std::string& l : d.glyphs().wrap(strongText(r), room, scale))
            {
                d.text(l, a.x0 + 52, wy, scale, WarnColor);
                wy += d.glyphs().lineHeight(scale);
            }
            continue;
        }
        const float top = r.host.empty() ? (height - line * float(lines.size())) / 2 : lines.size() > 1 ? 6 : 14;
        for (size_t k = 0; k < lines.size(); ++k)
            d.text(lines[k], a.x0 + 52, a.y0 + top + line * float(k), 0.9f, EventColors[int(r.kind)]);
        const std::string who = r.host + (r.rating > 0 ? " - " + std::to_string(r.rating) : "");
        d.text(d.glyphs().fit(who, room, Small), a.x0 + 52, a.y1 - d.glyphs().lineHeight(Small) - (lines.size() > 1 ? 5 : 14), Small,
               r.fit == api::CarFit::Weak ? WarnColor : DimColor);
    }
    if (m_content > m_room)
    {
        const float tall = std::max(24.0f, m_room * m_room / m_content);
        const float at = in.y0 + (m_room - tall) * (m_scroll / (m_content - m_room));
        d.fill({ in.x1 - 5, at, in.x1 - 2, at + tall }, RuleColor);
    }
}

std::vector<Menu::Line> Menu::chatLines(float width)
{
    std::vector<Line> out;
    for (const api::Message& m : messages())
    {
        std::string text_ = m.name + ": " + m.text;
        const size_t said = text_.size();
        if (m.delivery == api::Delivery::Sending)
            text_ += std::string("  (") + text(TxSending) + ")";
        else if (m.delivery == api::Delivery::Refused)
            text_ += std::string("  (") + text(TxNotSent) + ")";
        size_t at = 0;
        for (std::string& l : m_glyphs.wrap(text_, width, 1))
        {
            at = text_.find(l, at);
            const size_t size = l.size();
            out.push_back({ std::move(l), scopeColor(m.scope), said > at ? std::min(said - at, size) : 0,
                            m.delivery == api::Delivery::Refused ? WarnColor : DimColor });
            at += size;
        }
    }
    return out;
}

void Menu::drawChat(DrawList& d)
{
    const Text names[] = { TxAll, TxThisLobby, TxGlobal, TxEvent };
    std::vector<Filter> shown;
    if (api::AllChats)
        shown = { Filter::All, Filter::Lobby, Filter::Global };
    else if (m_event)
        shown = { Filter::Lobby };
    if (m_event)
        shown.push_back(Filter::Event);
    const int count = int(shown.size());
    const float part = 0.155f, wide = (ChatPane.x1 - ChatPane.x0) * part;
    const Area in = frameOf(d, ChatPane, text(TxPlayerChat), count ? 1 - part * float(count) - 0.02f : 0.62f);
    for (int i = 0; i < count; ++i)
        choice(d, { in.x1 - wide * float(count - i) - 4, ChatPane.y0 + 5, in.x1 - wide * float(count - 1 - i) - 6, in.y0 - 6 },
               text(names[int(shown[size_t(i)])]), filter() == shown[size_t(i)], Action(ActFilterAll + int(shown[size_t(i)])));

    const Area view = { in.x0, in.y0 + 4, in.x1, in.y1 - BarHeight - 4 };
    const float width = view.x1 - view.x0 - 2 * Side, line = d.glyphs().lineHeight(1);
    const std::vector<Line> lines = chatLines(width);
    const float before = m_content;
    m_room = view.y1 - view.y0;
    m_content = line * float(lines.size());
    if (m_scroll > 0 && before > 0 && m_content > before)
        m_scroll += m_content - before;
    const float scroll = scrolled(&m_scroll, m_content, m_room);
    float y = m_content <= m_room ? view.y0 : view.y1 - m_content + scroll;
    for (const Line& l : lines)
    {
        if (y >= view.y0 - 0.5f && y + line <= view.y1 + 0.5f)
        {
            const float x = d.text(l.text.substr(0, l.state), view.x0 + Side, y, 1, l.color);
            d.text(l.text.substr(l.state), x, y, 1, l.stateColor);
        }
        y += line;
    }
    if (m_content > m_room)
    {
        const float tall = std::max(24.0f, m_room * m_room / m_content), at = (m_content - m_room - scroll) / (m_content - m_room);
        const float top = view.y0 + (m_room - tall) * at;
        d.fill({ view.x1 - 5, top, view.x1 - 2, top + tall }, RuleColor);
    }
    if (lines.empty())
        paragraph(d, view, view.y0 + 8, text(TxNoMessages), DimColor, 1);

    const float by0 = in.y1 - BarHeight + 2, by1 = in.y1 - 8;
    Area bar = { in.x0 + 8, by0, in.x1 - 8, by1 };
    if (filter() == Filter::All)
    {
        float wide = 0;
        for (const api::Scope scope : { api::Scope::Lobby, api::Scope::Global, api::Scope::Event })
            wide = std::max(wide, d.glyphs().width(scopeText(scope), 0.9f) + 28);
        const Area to = { bar.x0, by0, bar.x0 + wide, by1 };
        d.bar(to, PageRow);
        d.fill({ to.x0, to.y0, to.x0 + 4, to.y1 }, scopeColor(m_target));
        d.text(scopeText(m_target), to.x0 + 12, (to.y0 + to.y1 - d.glyphs().lineHeight(0.9f)) / 2, 0.9f, scopeColor(m_target));
        hit(to, ActTarget);
        bar.x0 = to.x1 + 6;
    }
    d.fill(bar, PageRow);
    const bool wait = m_status.chatWaitSeconds > 0;
    d.text(d.glyphs().fit(wait ? format(TxNextMessage, m_status.chatWaitSeconds) : text(TxTapToWrite), bar.x1 - bar.x0 - 2 * Side, 1),
           bar.x0 + Side, (bar.y0 + bar.y1 - line) / 2, 1, wait ? WarnColor : DimColor);
    hit(bar, ActWrite);
}

// A lobby with its ping and players.
float Menu::lobbyRow(DrawList& d, const Area& in, float y, const api::Lobby& l, bool chosen, Action action, int index)
{
    chosen = chosen && m_status.canSwitch;
    const Area a = { in.x0 + 8, y, in.x1 - 8, y + RowHeight + 4 };
    const bool may = m_status.canSwitch && !l.current;
    d.fill(a, chosen ? ChosenRow : PageRow);
    if (l.current)
        d.fill({ a.x0, a.y0, a.x0 + 4, a.y1 }, AccentColor);
    const std::string count = std::to_string(l.players) + "/" + std::to_string(l.capacity);
    const float countWidth = d.glyphs().width(count, 1);
    d.text(count, a.x1 - Side - countWidth, a.y0 + 4, 1, l.players >= l.capacity ? WarnColor : TextColor);
    d.text(d.glyphs().fit(l.name, a.x1 - a.x0 - 3 * Side - countWidth, 1), a.x0 + Side, a.y0 + 4, 1,
           l.current ? AccentColor : may ? TextColor : DimColor);
    std::string sub = ping();
    if (chosen)
        sub = text(TxTapAgain);
    else if (l.current)
        sub = std::string(text(TxCurrentLobby)) + (sub.empty() ? "" : "  -  " + sub);
    d.text(d.glyphs().fit(sub, a.x1 - a.x0 - 2 * Side, Small), a.x0 + Side, a.y1 - d.glyphs().lineHeight(Small) - 3, Small,
           chosen ? 0xffffffffu : DimColor);
    if (may)
        hit(a, action, index);
    return a.y1 + RowGap;
}

void Menu::drawLobbies(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxLobbies));
    float y = in.y0 + RowGap;
    const float mid = (in.x0 + in.x1) / 2;
    if (api::OwnLobbies)
    {
        choice(d, { in.x0 + 8, y, mid - 3, y + 38 }, text(TxFindLobby), false, ActFind);
        choice(d, { mid + 3, y, in.x1 - 8, y + 38 }, text(TxCreateLobby), false, ActCreate);
        y += 38 + RowGap;
    }
    if (m_enter)
        y = paragraph(d, in, y, entering(), AccentColor, Small) + 4;
    else if (!m_status.canSwitch)
        y = paragraph(d, in, y, text(TxCannotSwitch), WarnColor, Small) + 4;
    else if (!m_error.empty() || !m_listError.empty())
        y = paragraph(d, in, y, m_error.empty() ? m_listError : m_error, WarnColor, Small) + 4;
    else if (m_status.shownCars > 0 && m_status.players - 1 > m_status.shownCars)
    {
        char here[256];
        snprintf(here, sizeof(here), text(TxHereShown), m_status.players, m_status.shownCars);
        y = paragraph(d, in, y, here, DimColor, Small) + 4;
    }
    if (m_lobbies.empty())
    {
        if (m_listError.empty())
            paragraph(d, in, y, text(m_listKnown ? TxNoLobbies : TxLoading), DimColor, 1);
        return;
    }
    const float step = RowHeight + 4 + RowGap, top = y;
    m_room = in.y1 - top;
    m_content = step * float(m_lobbies.size());
    y = top - scrolled(&m_scroll, m_content, m_room);
    for (size_t i = 0; i < m_lobbies.size(); ++i, y += step)
        if (y >= top - 0.5f && y + step - RowGap <= in.y1)
            lobbyRow(d, in, y, m_lobbies[i], m_chosen == m_lobbies[i].name, ActLobby, int(i));
    if (m_content > m_room)
    {
        const float tall = std::max(24.0f, m_room * m_room / m_content);
        const float at = top + (m_room - tall) * (m_scroll / (m_content - m_room));
        d.fill({ in.x1 - 5, at, in.x1 - 2, at + tall }, RuleColor);
    }
}

void Menu::drawFind(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxFindLobby));
    float y = in.y0 + 8;
    y = paragraph(d, in, y, text(TxLobbyName), DimColor, Small) + 2;
    y = row(d, y, m_findName.empty() ? text(TxEnterName) : m_findName, ActFindName, !m_findName.empty());
    if (m_enter)
        y = paragraph(d, in, y, entering(), AccentColor, 0.9f) + 4;
    else if (!m_status.canSwitch)
        y = paragraph(d, in, y, text(TxCannotSwitch), WarnColor, Small) + 4;
    else if (!m_error.empty())
        y = paragraph(d, in, y, m_error, WarnColor, 0.9f) + 4;
    if (m_find)
        paragraph(d, in, y, text(TxSearching), DimColor, 1);
    else if (m_foundKnown)
        lobbyRow(d, in, y, m_found, m_chosen == m_found.name, ActFound, 0);
}

void Menu::drawCreate(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxCreateLobby));
    const float mid = (in.x0 + in.x1) / 2;
    float y = in.y0 + 6;
    y = paragraph(d, in, y, text(TxLobbyName), DimColor, Small);
    y = row(d, y, m_createName.empty() ? text(TxEnterName) : m_createName, ActCreateName, !m_createName.empty());
    choice(d, { in.x0 + 8, y, mid - 3, y + 38 }, text(TxPublic), m_createPublic, ActPublic);
    choice(d, { mid + 3, y, in.x1 - 8, y + 38 }, text(TxPrivate), !m_createPublic, ActPrivate);
    y += 38 + RowGap;
    const bool may = m_status.canSwitch && !m_enter && !m_createName.empty();
    y = row(d, y, text(TxCreate), ActMake, true, may);
    if (m_enter)
        paragraph(d, in, y, entering(), AccentColor, Small);
    else if (!m_status.canSwitch)
        paragraph(d, in, y, text(TxCannotSwitch), WarnColor, Small);
    else if (!m_error.empty())
        paragraph(d, in, y, m_error, WarnColor, Small);
    else if (!m_createPublic)
        paragraph(d, in, y, text(TxPrivateNote), DimColor, Small);
}

void Menu::drawSettings(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxSettings));
    const float mid = (in.x0 + in.x1) / 2;
    const int ghostOff = m_status.ghostOffWorld;
    const bool solid = ghostOff || (m_saved.solid < 0 ? m_solidDefault : m_saved.solid == 1);
    float y = in.y0 + 12 - 44 - 18;         // the next row's paragraph at the top
    if (api::GhostChoice)
    {
        y = paragraph(d, in, in.y0 + 12, text(TxOtherCars), TextColor, 0.9f) + 6;
        choice(d, { in.x0 + 8, y, mid - 3, y + 44 }, text(TxGhost), !solid, ActGhost, !ghostOff);
        choice(d, { mid + 3, y, in.x1 - 8, y + 44 }, text(TxSolid), solid, ActSolid);
        if (ghostOff && m_ghostAsked)
            y = paragraph(d, in, y + 44 + 6, format(TxGhostStaysOff, format(TxWorldN, ghostOff)), WarnColor, Small) - 44;
    }
    if (api::PlayerChat)
    {
        y = paragraph(d, in, y + 44 + 18, text(TxShowChat), TextColor, 0.9f) + 6;
        choice(d, { in.x0 + 8, y, mid - 3, y + 44 }, text(TxOn), m_saved.stream, ActStreamOn);
        choice(d, { mid + 3, y, in.x1 - 8, y + 44 }, text(TxOff), !m_saved.stream, ActStreamOff);
    }
    y = paragraph(d, in, y + 44 + 18, text(TxHideEvents), TextColor, 0.9f) + 6;
    choice(d, { in.x0 + 8, y, mid - 3, y + 44 }, text(TxOn), m_saved.hideEvents, ActHideOn);
    choice(d, { mid + 3, y, in.x1 - 8, y + 44 }, text(TxOff), !m_saved.hideEvents, ActHideOff);
}

// Worlds with players, the current marked, then Own World.
void Menu::drawWorlds(DrawList& d)
{
    const Area in = frameOf(d, Pane, text(TxChangeWorld));
    float y = in.y0 + RowGap;
    const std::string waits = worldWaitText();
    if (!waits.empty())
        y = paragraph(d, in, y, waits, WarnColor, Small) + 4;
    else if (!m_error.empty())
        y = paragraph(d, in, y, m_error, WarnColor, Small) + 4;
    else
        y = paragraph(d, in, y, text(TxOwnWorldNote), DimColor, Small) + 4;
    const float tall = 40, step = tall + RowGap, top = y;
    m_room = in.y1 - top;
    m_content = step * float(m_worlds.size() + 1);
    y = top - scrolled(&m_scroll, m_content, m_room);
    for (size_t i = 0; i <= m_worlds.size(); ++i, y += step)
    {
        if (y < top - 0.5f || y + tall > in.y1)
            continue;
        const Area a = { in.x0 + 8, y, in.x1 - 8, y + tall };
        const float ty = y + (tall - d.glyphs().lineHeight(1)) / 2;
        if (i == m_worlds.size())
        {
            d.bar(a, PageRow);
            d.text(d.glyphs().fit(text(TxOwnWorld), a.x1 - a.x0 - 2 * Side, 1), a.x0 + Side, ty, 1, TextColor);
            hit(a, ActOwnWorld);
            continue;
        }
        const api::World& w = m_worlds[i];
        const bool asked = m_move.id && !m_move.done && w.name == m_move.name;
        d.fill(a, asked ? ChosenRow : PageRow);
        if (w.current)
            d.fill({ a.x0, a.y0, a.x0 + 4, a.y1 }, AccentColor);
        const std::string count = w.players >= 0 ? std::to_string(w.players) : "";
        const float countWidth = count.empty() ? 0 : d.glyphs().width(count, 1);
        if (!count.empty())
            d.text(count, a.x1 - Side - countWidth, ty, 1, DimColor);
        d.text(d.glyphs().fit(worldLabel(w), a.x1 - a.x0 - 3 * Side - countWidth, 1), a.x0 + Side, ty, 1,
               w.current ? AccentColor : TextColor);
        if (!w.current)
            hit(a, ActWorld, int(i));
    }
    if (m_content > m_room)
    {
        const float bar = std::max(24.0f, m_room * m_room / m_content);
        const float at = top + (m_room - bar) * (m_scroll / (m_content - m_room));
        d.fill({ in.x1 - 5, at, in.x1 - 2, at + bar }, RuleColor);
    }
}

void Menu::build(DrawList& d)
{
    d.clear();
    m_hits.clear();
    m_labelLeft = IconTouch.x0;
    m_pulseQuad = -1;
    m_panelTop = 0;
    m_panelBottom = 0;
    if (!m_visible)
    {
        if (awayUp() && m_glyphs.ready())
            drawAway(d);
        if (m_raceFee > 0 && m_glyphs.ready())
            drawFee(d);
        return;
    }
    drawIcon(d);
    if (!m_glyphs.ready())
        return;
    const bool enter = m_open && !inRace() && joinable();
    if (inRace())
        drawLabel(d);
    else if (enter)
        drawEnter(d);
    m_noticeRight = (enter ? EnterBox.x0 : std::min(IconTouch.x0, m_labelLeft)) - 12;
    if (m_open)
    {
        switch (m_page)
        {
        case Page::Main:
            drawMain(d);
            break;
        case Page::Races:
            drawRaces(d);
            break;
        case Page::Chat:
            drawChat(d);
            break;
        case Page::Lobbies:
            drawLobbies(d);
            break;
        case Page::Find:
            drawFind(d);
            break;
        case Page::Create:
            drawCreate(d);
            break;
        case Page::Settings:
            drawSettings(d);
            break;
        case Page::Worlds:
            drawWorlds(d);
            break;
        }
    }
    drawAsk(d);
    drawInfo(d);
    drawResult(d);
    drawNotice(d);
    drawPanel(d);
    drawStream(d);
    if (awayUp())
        drawAway(d);
}

}}

#endif
