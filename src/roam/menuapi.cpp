// The online menu's interface: status and worlds from nfsu2.xyz (xyzapi.h); races from it (a jump to the start, then
// th0mk's join) or, with Vita races, from our server's MenuLink, with its chat.
#include "lobbyrule.h"
#include "menuapi_host.h"
#include "racefeed.h"
#include "ruleswire.h"
#include "roam_core.h"
#include "worlds.h"
#include "xyzapi.h"

#include <platform/config.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/time.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <set>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#else
#include <cstdlib>
#endif

#ifdef NFSU_ONLINE

namespace roam { namespace menuapi
{

namespace
{

const int64_t SwitchWaitUs = 8000000;       // a place waits this long for the game to be able to switch
const int64_t JoinWaitUs = 11000000;        // as Net's ten joins a second apart
const int64_t RejoinUs = 120000000;         // the server keeps a place this long
const int64_t WatchUs = 2000000;
const size_t NoticesKept = 8;
const int64_t TravelUs = 4000000;           // the jump to a race's start
const int64_t AnswerUs = 30000000;          // the join's answer, at most
const int64_t QuietUs = 2000000;            // a join that never starts
const int64_t AskEveryUs = 1000000;         // the hub's race lobbies, while the menu shows
const int64_t FeedEveryUs = 250000;
const int64_t KeptUs = 60000000;            // a lobby's refusal holds on its row this long
// roam_game.c's MP_COUNTS_ON, MP_STAGED, MP_PAST and MP_HSTAGE.
const uint16_t AdvertOn = 0x8000, AdvertStaged = 0x80, AdvertPast = 0x100;
const int AdvertStage = 9;

enum class Step { Idle, Place, Joining, Back };

const Host* s_host;
std::atomic<int> s_solid{-1};
std::atomic<bool> s_hideEvents{false};
Step s_step = Step::Idle;
Ticket s_ticket, s_inner;                   // the caller's ticket, the place's
int64_t s_until;
std::string s_joinText, s_oldKey;
Result s_why = Result::NoConnection;
MenuLink::RaceRow s_row;                     // our server's race joined last
bool s_race;                                // Vita races: a join through our server under way
Ticket s_raceTicket, s_raceInner;
int64_t s_raceAt, s_raceUntil;
MenuLink::RaceGo s_go;
const int64_t RaceDelayUs = 600000;         // the host hears of us from the server first
const int64_t RaceWaitUs = 5000000;
uint32_t s_shown, s_state;
RaceLobby s_lobby;
std::vector<RaceNotice> s_notices;           // the last ones, the oldest first
uint32_t s_noticeId;
uint32_t s_lobbyRevision;
int64_t s_watchedAt;
RaceResult s_result;
int s_raceFee;

enum class JoinStep { Idle, Travel, Asked };
struct Join
{
    JoinStep    step = JoinStep::Idle;
    Ticket      ticket = 0;
    uint32_t    id = 0, race = 0, lobby = 0;
    RaceKind    kind = RaceKind::Circuit;
    int         players = 0, max = 0;
    std::string host;
    float       x = 0, y = 0;
    int64_t     since = 0, until = 0;
    bool        heard = false;              // the join said more than Idle
    bool        exact = false;              // the race panel's: that lobby alone
};
Join s_join;
std::map<Ticket, std::string> s_reasons;    // a refusal's words, the last few
struct Kept
{
    int64_t     at = 0;
    uint32_t    race = 0, lobby = 0;        // its lobby's, as the row had them (lobby 0: the hub's alone)
    bool        friends = false;            // else its stage
};
std::map<uint32_t, Kept> s_kept;            // rows whose join was refused, by row id
std::set<uint32_t> s_dismissed;             // races whose event page said No
uint32_t s_statusRevision, s_racesRevision, s_statusSeen, s_racesSeen;
int64_t s_askedAt, s_feedAt;
uint32_t s_worldRevision, s_moveGen, s_countsSeen;
WorldMove s_move;
std::string s_inWorld;                      // once a change was taken; else free_roam_room's
bool s_inKnown;
std::map<uint32_t, int> s_counts;           // by room hash
RacePanel s_panel;
uint32_t s_panelRevision, s_panelPage;      // page: its lobby
int64_t s_panelAt;
std::atomic<bool> s_panelUp{false};

std::string currentWorld()
{
    return s_inKnown ? s_inWorld : pf::Config::getString("free_roam_room", "");
}

WorldWait waitOf(xyz::RoomHold h)
{
    return h == xyz::RoomHold::Race ? WorldWait::Race : h == xyz::RoomHold::Outrun ? WorldWait::Outrun
         : h == xyz::RoomHold::Lobby ? WorldWait::Lobby : WorldWait::None;
}

// The change taken or held, and new counts.
void worldFrame()
{
    if (s_move.id && !s_move.done)
    {
        if (xyz::roomTaken() == s_moveGen)
        {
            s_move.done = true;
            s_move.wait = WorldWait::None;
            s_inWorld = s_move.name;
            s_inKnown = true;
            ++s_worldRevision;
            ++s_statusRevision;
            pf::logInfo("roam: in world \"%s\" now", s_inWorld.c_str());
        }
        else if (waitOf(xyz::roomHold()) != s_move.wait)
        {
            s_move.wait = waitOf(xyz::roomHold());
            ++s_worldRevision;
        }
    }
    std::vector<uint32_t> rooms;
    std::vector<int> counts;
    const uint32_t answer = xyz::worldCounts(&rooms, &counts);
    if (answer == s_countsSeen)
        return;
    s_countsSeen = answer;
    for (size_t i = 0; i < rooms.size() && i < counts.size(); ++i)
        s_counts[rooms[i]] = counts[i];
    ++s_worldRevision;
}

uint32_t seed()
{
    uint32_t v = 0;
#ifdef __vita__
    sceKernelGetRandomNumber(&v, sizeof(v));
#else
    arc4random_buf(&v, sizeof(v));
#endif
    return v;
}

int64_t nowUs()
{
    return int64_t(pf::ticksUs());
}

uint32_t gameState()
{
    return s_host ? s_host->state() : 0;
}

void done(Result r)
{
    if (s_ticket)
        link().setResult(s_ticket, r);
    s_ticket = s_inner = 0;
    s_step = Step::Idle;
    link().statusChanged();
}

// Leaves the lobby for a reserved place.
void go(const MenuLink::Place& place, bool asked, int64_t now)
{
    char text[16];
    snprintf(text, sizeof(text), "%c%08x", relay::JoinReserved, place.id);
    s_oldKey = link().key();
    s_joinText = text;
    link().expect(asked ? place.key : s_oldKey);
    s_step = Step::Joining;
    s_until = now + JoinWaitUs;
    pf::logInfo("roam: switching lobbies");
    s_host->restart();
}

void switchFrame(int64_t now)
{
    if (s_step == Step::Idle)
    {
        MenuLink::Place place;
        if ((gameState() & GameIdle) && s_host->net() == NetState::Online && link().takeMove(&place, now))
        {
            pf::logInfo("roam: the server moves us to %s: %s", place.key.c_str(),
                        place.why == relay::MoveMerge ? "to join more players" : place.why == relay::MoveShrink ? "our lobby was made smaller" : "our lobby is full");
            go(place, false, now);
        }
        return;
    }
    if (s_step == Step::Place)
    {
        MenuLink::Place place;
        const Result r = link().result(s_inner);
        if (r == Result::Pending)
            return;
        if (r != Result::Ok || !link().reserved(s_inner, &place))
            done(r == Result::Ok ? Result::Gone : r);
        else if (gameState() & GameIdle)
            go(place, true, now);
        else if (now >= s_until)
            done(Result::Busy);
        return;
    }
    const NetState net = s_host->net();
    if (net == NetState::Online)
    {
        done(s_step == Step::Back ? s_why : Result::Ok);
        return;
    }
    const bool failed = net == NetState::Refused || net == NetState::Failed || net == NetState::Off;
    if (!failed && now < s_until)
        return;
    if (s_step == Step::Back)
    {
        done(Result::NoConnection);
        return;
    }
    s_why = net == NetState::Refused && s_host->refusedFull() ? Result::Full : Result::NoConnection;
    pf::logInfo("roam: the lobby could not be joined (%d): back to the old one", int(s_why));
    s_joinText = std::string(1, relay::JoinRejoin) + s_oldKey;
    link().expect(s_oldKey);
    s_step = Step::Back;
    s_until = now + JoinWaitUs;
    s_host->restart();
}

float distance(float ax, float ay, float bx, float by)
{
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

// th0mk's refusals (LEAVE 1-4) as the menu's results.
Result refusal(const char* why)
{
    std::string w = why ? why : "";
    std::transform(w.begin(), w.end(), w.begin(), [](char c) { return char(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (w.find("full") != std::string::npos)
        return Result::Full;
    if (w.find("start") != std::string::npos)
        return Result::Started;
    if (w.find("stage") != std::string::npos || w.find("friends") != std::string::npos)
        return Result::NotAllowed;
    if (w.find("gone") != std::string::npos || w.find("closed") != std::string::npos)
        return Result::Gone;
    return Result::Refused;
}

void joined(Result r, const char* why = "")
{
    if (why && *why && r != Result::Ok)
    {
        s_reasons[s_join.ticket] = why;
        while (s_reasons.size() > 4)
            s_reasons.erase(s_reasons.begin());
    }
    if (r == Result::NotAllowed && s_join.id)
    {
        Kept& k = s_kept[s_join.id];
        k.at = nowUs();
        k.race = s_join.race;
        k.lobby = s_join.lobby;
        k.friends = why && std::string(why).find("friends") != std::string::npos;
        ++s_racesRevision;
    }
    pf::logInfo("roam: menu join of race %08x: %d%s%s", s_join.race, int(r), why && *why ? ", " : "", why ? why : "");
    link().setResult(s_join.ticket, r);
    s_join = Join();
    link().statusChanged();
}

// The jump, then th0mk's join within JoinM of the start.
void joinFrame(int64_t now)
{
    if (s_join.step == JoinStep::Travel)
    {
        float x = 0, y = 0;
        const bool there = s_host->place && s_host->place(&x, &y) && distance(x, y, s_join.x, s_join.y) <= JoinM;
        if (!there && now < s_join.until)
            return;
        if (!there)
        {
            joined(Result::Busy, "the car did not reach the start");
            return;
        }
        if (!xyz::requestJoin(s_join.race, s_join.x, s_join.y, s_join.exact ? s_join.lobby : 0))
        {
            joined(Result::Failed);
            return;
        }
        s_join.step = JoinStep::Asked;
        s_join.since = now;
        s_join.until = now + AnswerUs;
        return;
    }
    if (s_join.step != JoinStep::Asked)
        return;
    typedef xyz::JoinState J;
    switch (xyz::joinState())
    {
    case J::InLobby:
    case J::OnTrip:
        joined(Result::Ok);
        return;
    case J::Refused:
    {
        const char* why = xyz::joinReason();
        joined(refusal(why), why);
        return;
    }
    case J::Failed:
        joined(Result::Failed, xyz::joinReason());
        return;
    case J::Idle:
        if (s_join.heard || now - s_join.since >= QuietUs)
            joined(Result::Failed);
        return;
    default:
        s_join.heard = true;
        if (now >= s_join.until)
        {
            xyz::leaveLobby();
            joined(Result::Failed, "no answer");
        }
        return;
    }
}

Ticket busyTicket()
{
    const Ticket t = link().ticket();
    link().setResult(t, Result::Busy);
    return t;
}

// Vita races: our server keeps a place, then the game asks the host from wherever it is.
void raceFrame(int64_t now)
{
    if (!s_race)
        return;
    if (s_raceInner)
    {
        const Result r = link().result(s_raceInner);
        if (r == Result::Pending)
            return;
        if (r != Result::Ok || !link().raceGo(s_raceInner, &s_go))
        {
            link().setResult(s_raceTicket, r == Result::Ok ? Result::Gone : r);
            s_race = false;
            return;
        }
        s_raceInner = 0;
        s_raceAt = now + RaceDelayUs;
        s_raceUntil = now + RaceWaitUs;
    }
    if (now < s_raceAt)
        return;
    if (gameState() & GameCanJoin)
    {
        s_host->joinRace(s_go.host, s_go.lobby, s_go.race);
        link().setResult(s_raceTicket, Result::Ok);
        s_race = false;
    }
    else if (now >= s_raceUntil)
    {
        link().setResult(s_raceTicket, Result::Busy);
        s_race = false;
    }
}

bool mayStart(Ticket* t)
{
    if (s_step == Step::Idle && s_join.step == JoinStep::Idle && !s_race && (gameState() & GameIdle))
        return true;
    *t = busyTicket();
    return false;
}

Ticket startSwitch(Ticket inner, int64_t now)
{
    s_ticket = link().ticket();
    s_inner = inner;
    s_step = Step::Place;
    s_until = now + SwitchWaitUs;
    link().statusChanged();
    return s_ticket;
}

}

MenuLink& link()
{
    static MenuLink s_link(seed());
    return s_link;
}

void attach(const Host* host)
{
    s_host = host;
    s_step = Step::Idle;
    s_join = Join();
    s_joinText.clear();
}

int solid()
{
    if (ghostOff())
        return 1;
    const int own = s_solid.load();
    return own >= 0 ? own : carsSetting();
}

bool ghostOff()
{
    return worlds::numberOf(currentWorld()) == worlds::NoGhost;
}

int carsSetting()
{
    [[maybe_unused]] static const char* const kinds[] = { "ghost", "solid", "ghost_all" };
    return NFSU_DEV_CHOICE("free_roam_cars", kinds, 3, 0);
}

void setSolid(bool on)
{
    s_solid.store(on ? 1 : 0);
}

bool hideEvents()
{
    return s_hideEvents.load();
}

void setHideEvents(bool hide)
{
    s_hideEvents.store(hide);
}

std::string joinRoom(const char* configured, int64_t now)
{
    if (!s_joinText.empty())
    {
        std::string text;
        text.swap(s_joinText);
        return text;
    }
    const std::string key = link().key();
    if (!key.empty() && link().lastMenu() && now - link().lastOnline() < RejoinUs)
        return std::string(1, relay::JoinRejoin) + key;
    link().expect("");
    return configured;
}

// New revisions when nfsu2.xyz's status or lobbies change.
void feedFrame(int64_t now)
{
    if (now - s_feedAt < FeedEveryUs)
        return;
    s_feedAt = now;
    const xyz::Status x = xyz::status();
    uint32_t st = uint32_t(x.phase) * 0x01000193u ^ uint32_t(x.players) * 0x9e3779b1u ^ uint32_t(x.rttMs + 1) * 0x85ebca77u;
    for (char c : x.server)
        st = st * 31u + uint8_t(c);
    if (st != s_statusSeen)
    {
        s_statusSeen = st;
        ++s_statusRevision;
    }
    std::vector<xyz::OpenRace> hub;
    uint32_t rs = xyz::hubLobbies(&hub) * 0x9e3779b1u ^ uint32_t(hub.size());
    for (const xyz::OpenRace& a : xyz::adverts())
        rs = rs * 0x01000193u ^ (a.lobby + a.race * 7u + uint32_t(a.players) * 131u + uint32_t(a.max) * 1031u + uint32_t(a.state) * 8191u);
    if (rs != s_racesSeen)
    {
        s_racesSeen = rs;
        ++s_racesRevision;
    }
}

// The lobbies at the start, four times a second.
void panelFrame(int64_t now)
{
    if (now - s_panelAt < FeedEveryUs)
        return;
    s_panelAt = now;
    static RacePanelView v;
    RacePanel p;
    v.n = 0;
    if ((gameState() & GameFreeRoam) && s_host->racePanel && s_host->racePanel(&v))
        for (int i = 0; i < v.n && i < RP_LOBBIES; ++i)
        {
            const RacePanelLobby& l = v.l[i];
            PanelLobby o;
            o.lobbyId = l.lobby;
            o.raceHash = l.race;
            o.kind = raceKind(l.mode);
            o.players = l.n;
            o.max = l.max;
            o.stage = l.stage;
            o.laps = l.laps;
            o.heats = l.heats;
            o.track = l.track;
            o.counts = l.counts != 0;
            o.rules = uint8_t(l.rules);
            o.vs = l.vs;
            o.x = l.x;
            o.y = l.y;
            for (int k = 0; k < l.np && k < RP_PLAYERS; ++k)
            {
                PanelPlayer pl;
                pl.name = l.p[k].name;
                pl.car = l.p[k].car;
                pl.host = (l.p[k].marks & RP_HOST) != 0;
                pl.back = (l.p[k].marks & RP_BACK) != 0;
                pl.star = (l.p[k].marks & RP_STAR) != 0;
                o.people.push_back(pl);
            }
            if (o.lobbyId == s_panelPage)
                p.page = p.lobbies.size();
            p.lobbies.push_back(o);
        }
    s_panelPage = p.lobbies.empty() ? 0 : p.lobbies[p.page].lobbyId;
    if (!(p == s_panel))
    {
        s_panel = p;
        ++s_panelRevision;
    }
}

void frame(int64_t now)
{
    if (!s_host)
        return;
    switchFrame(now);
    joinFrame(now);
    raceFrame(now);
    feedFrame(now);
    panelFrame(now);
    worldFrame();
    const uint32_t state = gameState(), shown = uint32_t(s_host->shownCars());
    if (state != s_state || shown != s_shown)
        link().statusChanged();
    s_state = state;
    s_shown = shown;
    const RaceLobby lobby = raceLobby();
    const int fee = raceFee();
    if (!(lobby == s_lobby) || fee != s_raceFee)
        ++s_lobbyRevision;
    s_raceFee = fee;
    link().eventLobby(lobby.state == RaceState::Waiting || lobby.state == RaceState::Starting ? lobby.lobbyId : 0, now);
    s_lobby = lobby;
}

Revisions revisions()
{
    s_watchedAt = nowUs();
    Revisions r = link().revisions();
    r.raceLobby = s_lobbyRevision;
    r.panel = s_panelRevision;
    r.status += s_statusRevision;
    r.races += s_racesRevision;
    r.worlds = s_worldRevision;
    return r;
}

// The game's race lobby; while the menu's join runs, that race as Asking.
RaceLobby raceLobby()
{
    RaceLobby lobby;
    if (s_host && s_host->raceLobby && s_host->raceLobby(&lobby))
        return lobby;
    if (s_join.step == JoinStep::Idle)
        return RaceLobby();
    lobby.lobbyId = s_join.id;
    lobby.raceHash = s_join.race;
    lobby.kind = s_join.kind;
    lobby.state = RaceState::Asking;
    lobby.players = s_join.players;
    lobby.max = s_join.max;
    lobby.host = s_join.host;
    return lobby;
}

RaceKind raceKind(int mode)
{
    return mode == 4 ? RaceKind::Url : mode == 1 ? RaceKind::Sprint : mode == 10 ? RaceKind::StreetX : mode == 2 ? RaceKind::Drag
         : mode == 3 ? RaceKind::Drift : RaceKind::Circuit;
}

bool watched(int64_t now)
{
    return s_watchedAt && now - s_watchedAt < WatchUs;
}

bool raceNote(RaceNote note, const char* name, int number, int of, int mode, int64_t now)
{
    if (!watched(now))
        return false;
    RaceNotice n;
    n.id = ++s_noticeId;
    n.note = note;
    n.name = name;
    n.number = number;
    n.of = of;
    n.ofRace = mode >= 0;
    n.kind = raceKind(mode);
    s_notices.push_back(n);
    if (s_notices.size() > NoticesKept)
        s_notices.erase(s_notices.begin());
    ++s_lobbyRevision;
    return true;
}

std::vector<RaceNotice> raceNotices()
{
    return s_notices;
}

static_assert(int(Counts::No) == RACE_COUNTS_NO && int(RaceEnd::Off) == RACE_END_OFF && int(RaceOff::Nobody) == RACE_OFF_NOBODY
              && int(RaceCareer::OnlyWin) == RACE_CAREER_ONLY_WIN, "raceinfo.h's values are menuapi.h's");

RaceFacts raceFacts(const RaceFactsView& v)
{
    RaceFacts f;
    f.counts = Counts(v.counts);
    f.fee = v.fee;
    f.even = v.even != 0;
    f.outpaced = v.outpaced != 0;
    return f;
}

bool raceResult(const RaceResultView& v, int64_t now)
{
    if (!watched(now) || v.end == RACE_END_NONE)
        return false;
    RaceResult r;
    r.id = s_result.id + 1;
    r.kind = raceKind(v.mode);
    r.end = RaceEnd(v.end);
    r.off = RaceOff(v.off);
    r.place = v.place;
    r.points = v.points;
    r.alone = v.alone != 0;
    r.prize = v.prize;
    r.fee = v.fee;
    r.career = RaceCareer(v.career);
    r.engine = v.engine;
    r.heats.assign(v.heat, v.heat + v.nheats);
    r.winner = v.winner;
    r.who = v.who;
    s_result = r;
    ++s_lobbyRevision;
    return true;
}

RaceResult raceResult()
{
    return s_result;
}

int raceFee()
{
    return s_host && s_host->raceFee ? s_host->raceFee() : 0;
}

bool startRace(bool solo)
{
    const RaceLobby lobby = raceLobby();
    if (!lobby.canStart || lobby.solo != solo || lobby.state == RaceState::Choosing)
        return false;
    s_host->raceAct(solo ? RaceAct::Solo : RaceAct::Start);
    return true;
}

bool nextCar()
{
    const RaceLobby lobby = raceLobby();
    if ((lobby.state != RaceState::Waiting && lobby.state != RaceState::Choosing) || lobby.cars < 2)
        return false;
    s_host->raceAct(RaceAct::Car);
    return true;
}

bool openRace()
{
    if (raceLobby().state != RaceState::Choosing)
        return false;
    s_host->raceAct(RaceAct::Open);
    return true;
}

bool nextWho()
{
    const RaceLobby lobby = raceLobby();
    if (lobby.state != RaceState::Waiting || lobby.who == Who::None)
        return false;
    s_host->raceAct(RaceAct::Who);
    return true;
}

bool leaveRace()
{
    const RaceLobby lobby = raceLobby();
    if (lobby.state != RaceState::Waiting && lobby.state != RaceState::Asking && lobby.state != RaceState::Choosing)
        return false;
    if (s_join.step != JoinStep::Idle)
        joined(Result::Failed, "left");
    if (!lobby.mine)
        xyz::leaveLobby();
    s_host->raceAct(RaceAct::Leave);
    return true;
}

Status status()
{
    Status s;
    link().fill(&s, nowUs());
    if (RoamLobbies)                        // our server's free roam: its lobby, players, places and ping
    {
        const uint32_t g = gameState();
        s.online = s.online && s_host && s_host->net() == NetState::Online;
        s.freeRoam = s.online && (g & GameFreeRoam);
        s.racing = (g & GameRacing) != 0;
        s.canSwitch = s.online && (g & GameIdle) && s_step == Step::Idle && !s_race && link().serverMenu();
        s.canHost = xyz::canHost();
        s.shownCars = s_host ? s_host->shownCars() : 0;
        return s;
    }
    const xyz::Status x = xyz::status();
    const uint32_t g = gameState();
    s.online = x.phase == xyz::Phase::Online && s_host && s_host->net() == NetState::Online;
    s.freeRoam = s.online && (g & GameFreeRoam);
    s.racing = (g & GameRacing) != 0;
    s.canSwitch = false;
    s.canHost = xyz::canHost();
    if (VitaRaces)
    {
        Status ours;
        link().fill(&ours, nowUs());
        s.chatWaitSeconds = ours.chatWaitSeconds;
    }
    const std::string room = currentWorld();
    s.lobby = x.server + (!room.empty() ? " - " + room : std::string());
    s.ghostOffWorld = ghostOff() ? worlds::NoGhost : 0;
    s.region.clear();
    s.players = x.players;
    s.capacity = 0;
    s.pingMs = x.rttMs;
    s.shownCars = s_host ? s_host->shownCars() : 0;
    return s;
}

bool raceRow(uint32_t lobby, MenuLink::RaceRow* out)
{
    for (const MenuLink::RaceRow& r : link().races())
        if (r.lobby == lobby)
        {
            *out = r;
            return true;
        }
    if (!lobby || s_row.lobby != lobby)
        return false;
    *out = s_row;
    return true;
}

// Vita races: our server's list, its order and words; the game's rules where it has none.
std::vector<Race> serverRaces()
{
    struct Scored
    {
        Race     race;
        uint32_t key;
    };
    std::vector<Scored> all;
    std::vector<rules::Listed> told;
    const RaceLobby in = raceLobby();
    for (const MenuLink::RaceRow& r : link().races())
    {
        Scored sc;
        bool counts = false, side = false;
        const bool known = s_host && s_host->race(r, &sc.race, &counts, &side);
        rules::Listed row;
        row.lobby = r.lobby;
        row.flags = uint8_t((counts ? 1 : 0) | (known ? 2 : 0));
        told.push_back(row);
        if (!known || (r.ruled && (r.word.flags & RVF_HIDDEN)) || (in.lobbyId && r.lobby == in.lobbyId))
            continue;
        sc.race.lobbyId = r.lobby;
        sc.race.raceHash = r.race;
        sc.race.host = r.hostName;
        sc.race.lobby = r.room;
        sc.race.players = r.players;
        sc.race.max = r.max;
        sc.race.ownLobby = r.own;
        sc.key = r.ruled ? r.word.key[counts] : rr_key(int(sc.race.fit), r.ownPrivate, counts, side, r.own, r.players);
        sc.race.notify = (r.ruled ? (r.word.flags & RVF_NOTIFY) != 0 : sc.race.fit != CarFit::Strong) && !s_dismissed.count(r.lobby);
        sc.race.priority = r.ruled ? r.word.notice[counts] : sc.key;
        all.push_back(sc);
    }
    std::sort(told.begin(), told.end(), [](const rules::Listed& a, const rules::Listed& b) { return a.lobby < b.lobby; });
    link().tell(rules::RecListed, 0, rules::listedBody(0, told, 0, rules::ListedMax));
    std::sort(all.begin(), all.end(), [](const Scored& a, const Scored& b) { return a.key != b.key ? a.key < b.key : a.race.lobbyId < b.race.lobbyId; });
    std::vector<Race> out;
    for (const Scored& sc : all)
        out.push_back(sc.race);
    return out;
}

// Lobbies best first: joinable, counting, our side, fuller, nearer.
std::vector<Race> races()
{
    if (VitaRaces)
        return serverRaces();
    struct Scored
    {
        Race     race;
        uint32_t key;
    };
    std::vector<Scored> all;
    std::vector<xyz::OpenRace> hub;
    xyz::hubLobbies(&hub);
    const RaceLobby in = raceLobby();
    float px = 0, py = 0;
    const bool placed = s_host && s_host->place && s_host->place(&px, &py);
    const int64_t now = nowUs();
    for (auto k = s_kept.begin(); k != s_kept.end();)
        k = now - k->second.at > KeptUs ? s_kept.erase(k) : std::next(k);
    for (const racefeed::Row& row : racefeed::merge(hub, xyz::adverts()))
    {
        const xyz::OpenRace& o = row.race;
        LobbyFacts f = {};
        f.state = o.state;
        f.priv = o.priv;
        f.mate = o.mate;
        f.staged = o.staged;
        f.career = o.career;
        f.hstage = o.hostStage;
        auto kept = s_kept.find(row.id);
        if (kept != s_kept.end() && (kept->second.race != o.race || (kept->second.lobby && o.lobby && kept->second.lobby != o.lobby)))
            kept = s_kept.end();
        if (lr_hidden(&f) || (kept != s_kept.end() && kept->second.friends) || o.state != RC_LS_OPEN
            || (in.lobbyId && (o.lobby == in.lobbyId || o.race == in.raceHash)))
            continue;
        MenuLink::RaceRow r;
        r.lobby = row.id;
        r.race = o.race;
        r.host = o.host;
        r.players = uint8_t(o.players);
        r.max = uint8_t(o.max);
        r.bits = uint16_t(AdvertOn | (o.career ? 1 : 0) | (o.staged ? AdvertStaged : 0) | (o.past ? AdvertPast : 0) | (o.hostStage & 7) << AdvertStage);
        Scored sc;
        bool counts = false, side = false;
        if (!s_host || !s_host->race(r, &sc.race, &counts, &side))
            continue;
        Race& race = sc.race;
        f.rstage = race.stage;
        int cap = o.mate ? 0 : race.cap;
        if (!cap && kept != s_kept.end())
            cap = lr_cap(&f);
        const bool full = o.max > 0 && o.players >= o.max;
        race.lobbyId = row.id;
        race.raceHash = o.race;
        const char* name = o.host && s_host->name ? s_host->name(o.host) : nullptr;
        race.host = name ? name : "";
        race.lobby.clear();
        race.players = o.players;
        race.max = o.max;
        race.ownLobby = false;
        race.rating = race.mine = 0;
        race.said.clear();
        race.cap = cap > 0 ? cap : 0;
        const bool refused = !race.cap && !full && kept != s_kept.end();
        race.fit = race.cap || full || refused ? CarFit::Strong : CarFit::Fits;
        race.why = race.cap ? (o.career ? Why::Stage : Why::StageAny) : full ? Why::Full : refused ? Why::NotAllowed : Why::None;
        const float far = placed ? distance(px, py, o.x, o.y) : 0;
        sc.key = uint32_t(race.fit == CarFit::Strong) << 31 | uint32_t(!counts) << 30 | uint32_t(!side) << 29
               | uint32_t(15 - std::min(15, std::max(0, o.players))) << 25 | uint32_t(std::min(far / 10, float((1 << 25) - 1)));
        race.notify = race.fit != CarFit::Strong && !s_dismissed.count(row.id);
        race.priority = sc.key;
        all.push_back(sc);
    }
    std::sort(all.begin(), all.end(), [](const Scored& a, const Scored& b) { return a.key != b.key ? a.key < b.key : a.race.lobbyId < b.race.lobbyId; });
    std::vector<Race> out;
    for (const Scored& sc : all)
        out.push_back(sc.race);
    return out;
}

void dismissRace(uint32_t lobbyId)
{
    if (VitaRaces)
        link().tell(rules::RecDismissed, 0, rules::dismissedBody(lobbyId), true);
    s_dismissed.insert(lobbyId);
    ++s_racesRevision;
}

void askRaces()
{
    if (VitaRaces)
        return;
    const int64_t now = nowUs();
    if (s_askedAt && now - s_askedAt < AskEveryUs)
        return;
    if (xyz::askHubLobbies(0))
        s_askedAt = now;
}

std::vector<Message> messages(Scope scope)
{
    return link().messages(scope);
}

std::vector<Lobby> lobbies()
{
    return link().lobbies();
}

std::vector<World> worlds()
{
    const std::string now = currentWorld();
    std::vector<World> out;
    for (int i = 0; i <= worlds::Fixed; ++i)
    {
        World w;
        w.name = i ? worlds::Names[i - 1] : "";
        w.number = i;
        out.push_back(w);
    }
    if (worlds::hash(now) && !worlds::numberOf(now))
    {
        World w;
        w.name = now;
        out.push_back(w);
    }
    for (World& w : out)
    {
        const auto c = s_counts.find(worlds::hash(w.name));
        w.players = c == s_counts.end() ? -1 : c->second;
        w.current = worlds::same(w.name, now);
        w.noGhost = w.number == worlds::NoGhost;
    }
    return out;
}

void askWorlds()
{
    xyz::askWorldCounts(worlds::rooms(currentWorld()));
}

Result changeWorld(const std::string& typed)
{
    std::string name;
    if (worlds::hash(typed))
    {
        const worlds::Check c = worlds::check(typed, &name);
        if (c == worlds::Check::Blocked)
            return Result::NotAllowed;
        if (c != worlds::Check::Ok)
            return Result::BadName;
        if (const int n = worlds::numberOf(name))
            name = worlds::Names[n - 1];
    }
    const std::string target = s_move.id && !s_move.done ? s_move.name : currentWorld();
    if (worlds::same(name, target))
        return Result::Busy;
    if (!s_inKnown)
    {
        s_inWorld = currentWorld();
        s_inKnown = true;
    }
    pf::Config::set("free_roam_room", name.c_str());
    if (!pf::Config::save())
        pf::logError("roam: the world \"%s\" is not saved in the cfg", name.c_str());
    s_moveGen = xyz::changeRoom(name);
    s_move.id = s_move.id + 1;
    s_move.name = name;
    s_move.done = false;
    s_move.wait = waitOf(xyz::roomHold());
    ++s_worldRevision;
    pf::logInfo("roam: the menu asks for world \"%s\"%s", name.c_str(), s_move.wait == WorldWait::None ? "" : ", once nothing holds it");
    return Result::Ok;
}

WorldMove worldMove()
{
    return s_move;
}

Ticket refreshLobbies()
{
    return link().list(nowUs());
}

Ticket findLobby(const std::string& name)
{
    return link().find(name, nowUs());
}

bool foundLobby(Ticket ticket, Lobby* out)
{
    return link().found(ticket, out);
}

Ticket switchLobby(const std::string& name)
{
    Ticket t;
    const int64_t now = nowUs();
    return mayStart(&t) ? startSwitch(link().reserve(name, now), now) : t;
}

Ticket createLobby(const std::string& name, bool isPublic, const std::string& region)
{
    Ticket t;
    const int64_t now = nowUs();
    return mayStart(&t) ? startSwitch(link().create(name, isPublic, region, now), now) : t;
}

// The event page's Yes: jump to the start, then join.
Ticket joinRace(uint32_t lobbyId)
{
    if (VitaRaces)
    {
        if (s_race || s_join.step != JoinStep::Idle || s_step != Step::Idle)
            return busyTicket();
        raceRow(lobbyId, &s_row);
        s_dismissed.erase(lobbyId);
        s_race = true;
        s_raceInner = link().joinRace(lobbyId, nowUs());
        s_raceTicket = link().ticket();
        pf::logInfo("roam: menu join of our server's race lobby %08x", lobbyId);
        return s_raceTicket;
    }
    if (s_join.step != JoinStep::Idle || s_step != Step::Idle)
        return busyTicket();
    const std::vector<Race> listed = races();
    const auto at = std::find_if(listed.begin(), listed.end(), [&](const Race& r) { return r.lobbyId == lobbyId; });
    const Ticket t = link().ticket();
    if (at == listed.end() || at->fit == CarFit::Strong)
    {
        link().setResult(t, at == listed.end() ? Result::Gone : at->why == Why::Full ? Result::Full : Result::NotAllowed);
        return t;
    }
    float x = 0, y = 0;
    uint32_t lobby = 0;
    bool found = false;
    std::vector<xyz::OpenRace> hub;
    xyz::hubLobbies(&hub);
    for (const racefeed::Row& row : racefeed::merge(hub, xyz::adverts()))
        if (row.id == lobbyId)
        {
            x = row.race.x;
            y = row.race.y;
            lobby = row.race.lobby;
            found = true;
        }
    const uint32_t g = gameState();
    if (!found || !(g & GameIdle) || !(g & GameCanJoin) || !s_host->travel || !s_host->travel(x, y))
    {
        link().setResult(t, found ? Result::Busy : Result::Gone);
        return t;
    }
    const int64_t now = nowUs();
    s_join = Join();
    s_join.step = JoinStep::Travel;
    s_join.ticket = t;
    s_join.id = lobbyId;
    s_join.race = at->raceHash;
    s_join.lobby = lobby;
    s_join.kind = at->kind;
    s_join.players = at->players;
    s_join.max = at->max;
    s_join.host = at->host;
    s_join.x = x;
    s_join.y = y;
    s_join.since = now;
    s_join.until = now + TravelUs;
    s_dismissed.erase(lobbyId);
    pf::logInfo("roam: menu join of race %08x: the car to its start %.0f %.0f", s_join.race, double(x), double(y));
    link().statusChanged();
    return t;
}

RacePanel racePanel()
{
    return s_panel;
}

bool nextPanelLobby()
{
    if (s_panel.lobbies.size() < 2)
        return false;
    s_panel.page = (s_panel.page + 1) % s_panel.lobbies.size();
    s_panelPage = s_panel.lobbies[s_panel.page].lobbyId;
    ++s_panelRevision;
    pf::logInfo("roam: race panel: lobby %d of %d", int(s_panel.page) + 1, int(s_panel.lobbies.size()));
    return true;
}

// From where the car is, no jump.
Ticket joinPanelLobby(uint32_t lobbyId)
{
    if (VitaRaces)
        return joinRace(lobbyId);
    if (s_join.step != JoinStep::Idle || s_step != Step::Idle)
        return busyTicket();
    const auto at = std::find_if(s_panel.lobbies.begin(), s_panel.lobbies.end(), [&](const PanelLobby& l) { return l.lobbyId == lobbyId; });
    const Ticket t = link().ticket();
    const uint32_t g = gameState();
    if (at == s_panel.lobbies.end() || !(g & GameIdle) || !(g & GameCanJoin))
    {
        link().setResult(t, at == s_panel.lobbies.end() ? Result::Gone : Result::Busy);
        return t;
    }
    std::vector<xyz::OpenRace> hub;
    xyz::hubLobbies(&hub);
    const int64_t now = nowUs();
    s_join = Join();
    for (const racefeed::Row& row : racefeed::merge(hub, xyz::adverts()))
        if (row.race.lobby == lobbyId)
            s_join.id = row.id;
    s_join.step = JoinStep::Travel;
    s_join.ticket = t;
    s_join.race = at->raceHash;
    s_join.lobby = lobbyId;
    s_join.exact = true;
    s_join.kind = at->kind;
    s_join.players = at->players;
    s_join.max = at->max;
    s_join.host = at->people.empty() ? std::string() : at->people[0].name;
    s_join.x = at->x;
    s_join.y = at->y;
    s_join.since = now;
    s_join.until = now + TravelUs;
    pf::logInfo("roam: race panel join of lobby %08x, race %08x", lobbyId, s_join.race);
    link().statusChanged();
    return t;
}

// Hosting has no way in yet: vita-host's to give.
bool hostHere(bool friendsOnly)
{
    if (VitaRaces && s_host && (gameState() & GameIdle) && status().canHost)
    {
        pf::logInfo("roam: race panel: a new lobby here on our server");
        s_host->raceAct(RaceAct::Here);
        return true;
    }
    pf::logInfo("roam: race panel: a new lobby%s asked for, no hosting here", friendsOnly ? " (friends only)" : "");
    return false;
}

void panelShown(bool shown)
{
    s_panelUp.store(shown);
}

bool panelUp()
{
    return s_panelUp.load();
}

Ticket sendChat(Scope scope, const std::string& text)
{
    return link().chat(scope, text, nowUs());
}

Result result(Ticket ticket)
{
    return link().result(ticket);
}

std::string reason(Ticket ticket)
{
    const auto at = s_reasons.find(ticket);
    return at == s_reasons.end() ? std::string() : at->second;
}

#ifdef DEV_TOOLS
// The online menu's test commands: 1 done, 0 wait, -1 not one of them.
int testCommand(const std::string& command)
{
    const size_t space = command.find(' ');
    const std::string verb = command.substr(0, space), arg = space == std::string::npos ? "" : command.substr(space + 1);
    if (verb == "chat")
    {
        sendChat(Scope::Lobby, arg);
        return 1;
    }
    if (verb == "waitchat")
    {
        for (const Message& m : messages(Scope::Lobby))
            if (!m.mine && m.text == arg)
            {
                pf::logInfo("roam: test: chat from %s: %s", m.name.c_str(), m.text.c_str());
                return 1;
            }
        return 0;
    }
    if (verb == "waitrace" || verb == "menujoin")
    {
        const std::vector<Race> listed = races();
        if (listed.empty())
            return 0;
        for (const Race& r : listed)
            pf::logInfo("roam: test: race %08x of %s, %d/%d, fit %d, why %d, loaner %d, rating %d, mine %d, notify %d", r.lobbyId,
                        r.host.c_str(), r.players, r.max, int(r.fit), int(r.why), int(r.loaner), r.rating, r.mine, int(r.notify));
        if (verb == "menujoin")
            pf::logInfo("roam: test: the menu joins %08x (ticket %u)", listed[0].lobbyId, unsigned(joinRace(listed[0].lobbyId)));
        return 1;
    }
    if (verb == "nextcar")
    {
        pf::logInfo("roam: test: next car %s", nextCar() ? "taken" : "not possible");
        return 1;
    }
    if (verb == "startrace")
        return startRace(false) ? 1 : 0;
    if (verb == "lobbylog")
    {
        const RaceLobby l = raceLobby();
        pf::logInfo("roam: test: race lobby %08x state %d, %d/%d, host %s, car %s, loaner %s, rating %d of %d", l.lobbyId, int(l.state),
                    l.players, l.max, l.host.c_str(), l.car.c_str(), l.loaner.c_str(), l.rating, l.of);
        return 1;
    }
    return -1;
}
#endif

}}

#endif
