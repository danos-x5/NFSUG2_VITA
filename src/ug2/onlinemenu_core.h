// Online menu: touch capture and the menu itself, pages, notices and stream. No game access; host tested.
#ifndef UG2_ONLINEMENU_CORE_H_
#define UG2_ONLINEMENU_CORE_H_

#ifdef DEV_SETTINGS

#include "onlinemenu_draw.h"
#include "onlinemenu_net.h"
#include "onlinemenu_text.h"
#include <lib/controls.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace onlinemenu {

const Area BankBar = { 723, 46, 925, 83 };
const Area IconArea = { 869, 88, 925, 142 }, IconTouch = { 857, 83, 960, 148 };
const Area Pane = { 592, 148, 936, 532 }, ChatPane = { 96, 148, 936, 532 };
// The race lobby's label ends here; its question hangs below.
const float LabelRight = IconArea.x0 - 6, LabelWidest = 340;
// With the menu open and a race to join: the way to its event page.
const Area EnterBox = { Pane.x0, IconArea.y0, LabelRight, IconArea.y1 };
// The race icon's pulse, as the world's event markers: their icon's particle lives a second (GLOBALB, XEE_EVENT_*).
const int64_t PulseUs = 1000000;
const float PulseSmall = 0.9f, PulseLarge = 1.15f;
// The top of the speedometer's nitrous ring: HUD_SingleRace's group (142, 195) with NOS_Fill at -94, its 128-unit picture opaque
// from row 28: (195 - 94 - 64 + 28) * 1.1333 + 272.
const float SpeedometerTop = 346;
// The chat stream's right end (the bank balance's) and bottom, from which it grows.
const float StreamRight = IconArea.x1, StreamBottom = SpeedometerTop - 50;
// The last race's result; as tall as it needs. Its touch puts it away.
const Area ResultBox = { Pane.x1 - 400, Pane.y0, Pane.x1, Pane.y1 };
// What a race does beside the options, up to them.
const float InfoWidth = 330, InfoGap = 8;
float pulseScale(int64_t us);
// The text with its first letter a capital.
std::string capital(const std::string& utf8);

struct TouchRules
{
    bool active;        // the icon shows
    bool open;          // a page is open
    bool keyboard;      // the Vita keyboard has the screen
    float labelLeft = IconTouch.x0;     // the label's touches begin here
    bool away = false;                  // the question whether the host is there takes every touch
    float resultBottom = 0;             // the result's box ends here; 0: none
    float panelTop = 0;                 // the race panel begins here; 0: none
    float panelBottom = Pane.y1;        // ...and ends here
};

struct TouchEvent
{
    bool  tap;          // else a drag
    float x, y;         // where the finger went down
    float dy;           // drag: movement since the last event
};

// The menu's touches, taken out of the pad before the game sees it.
class TouchCapture
{
public:
    static const int MaxEvents = 8;
    // Takes the menu's fingers out of pad; returns its events.
    int filter(win32::controls::PadSample& pad, const TouchRules& rules, uint64_t nowUs, TouchEvent* events);

private:
    struct Finger
    {
        int      id = -1;
        bool     menu = false;
        bool     silent = false;    // gives no events
        bool     dragged = false;
        bool     seen = false;
        uint64_t startUs = 0;
        float    startX = 0, startY = 0, lastY = 0;
    };
    Finger m_fingers[win32::controls::PadSample::MaxTouches];
};

enum class Page : uint8_t { Main, Races, Chat, Lobbies, Find, Create, Settings, Worlds };
enum class Keyboard : uint8_t { None, Chat, Find, Create, World };
// Below the race lobby's label: what it offers, and the confirmations.
enum class Ask : uint8_t { None, Options, Start, Leave, Car };   // Car: before our race opens
enum class Filter : uint8_t { All, Lobby, Global, Event };    // Event: only in a race lobby
const Filter BaseFilter = api::AllChats ? Filter::All : Filter::Lobby;
// The filter a kept one stands for now; Event is never kept.
Filter keptFilter(Filter filter);
uint32_t scopeColor(api::Scope scope);

// What the menu keeps between runs.
struct Saved
{
    bool stream = true;         // chat messages on the right
    Filter filter = BaseFilter;
    int  solid = -1;            // -1 never chosen
    bool hideEvents = false;    // no dots on the world map
    bool operator==(const Saved& o) const { return stream == o.stream && filter == o.filter && solid == o.solid && hideEvents == o.hideEvents; }
};

// The race panel's texts, as drawn.
struct PanelRow
{
    std::string name, car, mark;        // mark: host or coming back
    bool        star = false;
};
struct PanelText
{
    std::string title, count, career, open, speed, why;
    std::vector<std::string> where, rules;      // shown with dots between
    std::vector<PanelRow> rows;
    std::string join, next, page;       // next: "" with one lobby; page: "Lobby k of n"
    std::string host, friends;          // "" unless this Vita can host
    bool        joining = false;
};
// The race panel hangs below the touch buttons, down to here at most.
const float PanelBottom = Pane.y1;
// A refusal stays on the race panel this long; a vanished lobby's panel this long after its answer.
const int64_t PanelWhyUs = 8000000, PanelHeldUs = 1500000;

// The event page asked for with a tap on a race.
struct CardRequest
{
    uint32_t lobbyId = 0, raceHash = 0;
};

// State, what a tap does, and the picture.
class Menu
{
public:
    static const int64_t ShownUs = 10000000, DotUs = 500000, StreamUs = 30000000, NoticeUs = 5000000, SwitchedUs = 3000000;
    static const int64_t NewsUs = 5000000;     // a status line on the right, then gone
    static const int64_t ResultUs = 15000000, ResultWaitUs = 120000000;   // shown; waiting to be shown
    static const int64_t WorldsEveryUs = 15000000;
    static const int StreamMessages = 3, StreamLines = 2, LinesKept = 8;
    Menu(Net& net, Glyphs& glyphs);

    void setLanguage(const Language& language);
    void setSaved(const Saved& saved, bool solidByDefault);
    const Saved& saved() const { return m_saved; }
    // Each game frame; visible: driving in free roam with nothing over it.
    void frame(int64_t nowUs, bool visible);
    void tap(float x, float y);
    void drag(float x, float y, float dy);
    void typed(Keyboard what, const std::string& utf8);
    // The event page: opened or not, and its answer.
    void cardOpened(bool opened, bool known);
    void cardAnswered(bool yes);
    bool takeCard(CardRequest* out);
    Keyboard takeKeyboard();
    const char* keyboardTitle(Keyboard what) const;

    bool open() const { return m_open; }
    // Every touch is the menu's.
    bool takesTouches() const { return m_open || m_ask != Ask::None; }
    // The race panel shows; its top, 0 none.
    bool panelUp() const;
    float panelTop() const { return m_panelTop; }
    float panelBottom() const { return m_panelBottom; }
    PanelText panelText() const;
    Ask ask() const { return m_ask; }
    // The host is asked whether it is there.
    bool awayUp() const { return m_race.awayIn > 0; }
    // Where the race lobby's label begins; IconTouch.x0 without one.
    float labelLeft() const { return m_labelLeft; }
    std::string labelText() const;
    std::string waitingText(int dots) const;        // empty unless waiting for players
    std::string secondText(int dots) const;         // under the label: that, or the countdown
    bool visible() const { return m_visible; }
    const api::Status& status() const { return m_status; }
    // A lobby switch takes us offline for a while: the page stays.
    bool switching() const { return m_enter || m_now < m_switchedUntil; }
    Page page() const { return m_page; }
    const std::string& notice() const { return m_notice; }
    // The newest of the race's news, empty once it has been shown its time.
    std::string lastNews() const { return m_news.empty() ? std::string() : m_news.back().text; }
    // The last race's result shows.
    bool resultUp() const { return m_resultLeft > 0 && m_visible && !takesTouches(); }
    float resultBottom() const { return resultUp() ? m_resultBottom : 0; }
    // Its headline, then the rest.
    std::vector<std::string> resultTexts() const;
    // What a win and a quit of the race lobby's race do; leaving: for the question.
    std::vector<std::string> raceInfo(bool leaving) const;
    // What our car is beside the host's.
    std::vector<std::string> carInfo() const;
    std::string carText() const;
    std::string whoText() const;
    std::string strongText(const api::Race& race) const;
    float askRowHeight() const { return m_askRow; }
    // Where a message goes: the filter's chat, All's own choice.
    api::Scope target() const;
    // What the chat page shows: the saved filter, or Event when opened from the race lobby.
    Filter filter() const { return m_eventChat ? Filter::Event : m_saved.filter; }
    // Changes whenever the picture does.
    uint32_t version() const { return m_version; }
    void build(DrawList& list);
    // The quad of the pulsing race icon; -1: it does not pulse.
    int pulseQuad() const { return m_pulseQuad; }
    std::string enterText(const api::Race& race) const;
    const char* text(Text t) const { return m_language->texts[t]; }
    std::string eventText(const api::Race& race) const;
    std::vector<std::string> raceDetails(float width, float scale);
    // A world's row label, and its name in a sentence.
    std::string worldLabel(const api::World& world) const;
    std::string worldNamed(const std::string& name) const;
    const std::vector<api::World>& worlds() const { return m_worlds; }
    const api::WorldMove& worldMove() const { return m_move; }

private:
    enum Action : uint8_t
    {
        ActBack, ActRaces, ActChat, ActLobbies, ActSettings, ActJoin, ActFilterAll, ActFilterLobby, ActFilterGlobal, ActFilterEvent, ActTarget, ActWrite,
        ActLobby, ActFind, ActCreate, ActFindName, ActFound, ActCreateName, ActPublic, ActPrivate, ActMake,
        ActGhost, ActSolid, ActStreamOn, ActStreamOff, ActHideOn, ActHideOff, ActWorlds, ActWorld, ActOwnWorld,
        ActAskStart, ActCar, ActWho, ActOpen, ActCancel, ActAskLeave, ActEventChat, ActYes, ActNo, ActNothing,
        ActPanelJoin, ActPanelNext, ActPanelNew, ActPanelFriends
    };
    struct Hit
    {
        Area   area;
        Action action;
        int    index;
    };
    // A race's news in the chat stream, whatever chat is shown.
    struct News
    {
        std::string text;
        uint32_t    color;
        int64_t     atUs, untilUs;  // until: 0 before it was shown
    };
    struct Line
    {
        std::string text;
        uint32_t    color;
        size_t      state;      // where "(Sending...)" or "(Not sent)" begins
        uint32_t    stateColor;
    };

    void act(Action action, int index);
    void go(Page page);
    void close();
    void read(int64_t nowUs);
    void answers();
    void note(const std::string& text);
    void enter(const std::string& name, api::Ticket ticket, bool created);
    std::string format(Text t, const std::string& s) const;
    std::string format(Text t, int n) const;
    std::string format(Text t, int a, int b) const;
    std::string entering() const;
    std::vector<std::string> eventLines(const api::Race& race, float room);
    Text resultText(api::Result result) const;
    const std::vector<api::Message>& messages() const { return m_messages[int(filter())]; }
    // What streams: the filter's chat; without All every chat we are in.
    const std::vector<api::Message>& streamed() const { return m_messages[int(api::AllChats ? filter() : Filter::All)]; }
    std::string statusLine() const;
    std::string ping() const;
    bool inRace() const { return m_race.lobbyId != 0; }
    bool choosing() const { return m_race.state == api::RaceState::Choosing; }
    // The list has a race to join, the first one.
    bool joinable() const { return m_shown < m_races.size() && m_races[m_shown].notify && m_races[m_shown].fit != api::CarFit::Strong; }
    void setAsk(Ask ask);
    void checkAsk();
    std::string raceName() const;
    std::string raceCount() const;
    std::string raceNoteText(const api::RaceNotice& n) const;
    std::string startText(bool question) const;

    void hit(const Area& area, Action action, int index = 0);
    Area frameOf(DrawList& d, const Area& pane, const std::string& title, float share = 0.62f);
    float row(DrawList& d, float y, const std::string& text, Action action, bool chosen, bool enabled = true);
    float paragraph(DrawList& d, const Area& in, float y, const std::string& text, uint32_t color, float scale);
    void choice(DrawList& d, const Area& area, const std::string& text, bool chosen, Action action, bool enabled = true);
    void drawIcon(DrawList& d);
    void drawLabel(DrawList& d);
    void drawEnter(DrawList& d);
    void pickShown();
    void drawAsk(DrawList& d);
    void askRow(DrawList& d, float y, const std::string& text, Action action, bool enabled);
    void drawNotice(DrawList& d);
    void drawStream(DrawList& d);
    void drawAway(DrawList& d);
    void drawPanel(DrawList& d);
    void drawGauge(DrawList& d, float x, float y, float size, float vs);
    void panelAct(Action action);
    void panelFrame();
    const api::RacePanel& shownPanel() const;
    std::string joinAnswer(api::Result r, const std::string& reason) const;
    void readResult(bool first);
    void resultFrame(int64_t nowUs);
    float infoBox(DrawList& d, float x0, float x1, float y, const std::vector<std::string>& texts, const std::vector<std::string>& first = {});
    void drawInfo(DrawList& d);
    void drawResult(DrawList& d);
    void drawFee(DrawList& d);
    void news(const api::RaceNotice& n);
    void drawRaceIcon(DrawList& d, api::RaceKind kind, float x, float y, bool dim = false);
    void readRaceLobby();
    const char* scopeText(api::Scope scope) const;
    void drawMain(DrawList& d);
    void drawRaces(DrawList& d);
    void drawChat(DrawList& d);
    void drawLobbies(DrawList& d);
    void drawFind(DrawList& d);
    void drawCreate(DrawList& d);
    void drawSettings(DrawList& d);
    void drawWorlds(DrawList& d);
    void readWorlds();
    void changeWorld(const std::string& name);
    std::string worldWaitText() const;
    float lobbyRow(DrawList& d, const Area& in, float y, const api::Lobby& lobby, bool chosen, Action action, int index);
    std::vector<Line> chatLines(float width);
    static float scrolled(float* scroll, float content, float room);

    Net&            m_net;
    Glyphs&         m_glyphs;
    const Language* m_language;
    Saved           m_saved;
    bool            m_solidDefault = false;
    bool            m_open = false, m_visible = false, m_known = false, m_wasOnline = false;
    Page            m_page = Page::Main;
    float           m_scroll = 0, m_content = 0, m_room = 0;
    uint32_t        m_version = 1;
    int64_t         m_now = 0, m_statusUs = 0;
    api::Revisions  m_seen;
    api::Status     m_status;
    uint32_t        m_moves = 0;
    std::vector<api::Race>    m_races;
    int64_t                   m_racesUs = 0;    // when they were read
    size_t                    m_shown = 0;      // in m_races: the icon's and the Enter box's
    uint32_t                  m_shownId = 0;    // its lobby
    int64_t                   m_shownUs = 0;    // since when
    int                       m_dots = 0;       // of the waiting text, 0 to 3
    std::vector<api::Message> m_messages[4];     // by Filter
    std::vector<api::Lobby>   m_lobbies;
    std::vector<api::World>   m_worlds;
    api::WorldMove            m_move;
    int64_t                   m_worldsAskedUs = 0;
    bool                      m_moveAsked = false;
    bool                      m_ghostAsked = false;     // Ghost tapped in World 4
    int             m_streamed = 0;             // messages young enough for the stream
    api::Scope      m_target = api::Scope::Lobby, m_targetBefore = api::Scope::Lobby, m_writing = api::Scope::Lobby;
    uint32_t        m_event = 0;                // the race lobby of the event chat
    bool            m_eventChat = false;        // the chat page was opened from the race lobby
    std::vector<Hit> m_hits;

    api::RaceLobby  m_race;
    uint32_t        m_raceNotice = 0;           // the last one seen
    Ask             m_ask = Ask::None;
    uint32_t        m_askLobby = 0;
    bool            m_askSolo = false;      // the question is of a solo start
    Area            m_askArea = {};
    float           m_askRow = 50;          // its rows' height
    float           m_labelLeft = IconTouch.x0, m_noticeRight = 0;
    int             m_pulseQuad = -1;

    Keyboard        m_keyboard = Keyboard::None;
    CardRequest     m_card, m_cardUp;
    bool            m_cardWanted = false;
    api::Ticket     m_join = 0, m_list = 0, m_find = 0, m_enter = 0, m_send = 0;
    bool            m_enterCreates = false, m_listKnown = false, m_foundKnown = false;
    int64_t         m_listedUs = 0, m_switchedUntil = 0;
    std::string     m_enterName, m_chosen, m_error, m_listError, m_findName, m_createName;
    bool            m_createPublic = true;
    api::Lobby      m_found;

    std::string     m_notice, m_waitingNotice;
    int64_t         m_noticeUntil = 0;
    float           m_streamTop = 0;
    std::vector<News> m_news;

    api::RacePanel  m_panel, m_panelHeld;       // held: as the join began
    api::Ticket     m_panelJoin = 0;
    uint32_t        m_panelLobby = 0;           // joined, or refused
    std::string     m_panelWhy;
    int64_t         m_panelAnswerUs = 0, m_panelWhyUntil = 0;
    bool            m_panelFriends = false, m_panelShown = false;
    float           m_panelTop = 0;
    float           m_panelBottom = 0;

    api::RaceResult m_result;
    int             m_raceFee = 0;
    int64_t         m_resultLeft = 0, m_resultAt = 0, m_resultTick = 0;     // left: to show it
    bool            m_resultSeen = false;
    float           m_resultBottom = 0;
};

}}

#endif

#endif
