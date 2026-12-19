// Online menu: the scripted network's races, lobbies, chat and answers.

#include "onlinemenu_fake.h"

#ifdef DEV_SETTINGS

#include <algorithm>

namespace ug2 { namespace onlinemenu {

using api::Result;
using api::Scope;

FakeNet::FakeNet()
{
    state.online = state.freeRoam = state.canSwitch = state.canHost = true;
    state.lobby = "Lobby 1";
    state.region = api::Regions[0];
    state.players = 12;
    state.capacity = 16;
    state.shownCars = 7;
    state.pingMs = 38;
    const auto lobby = [&](const char* name, const char* region, int players, bool isPublic) {
        api::Lobby l;
        l.name = name;
        l.region = region;
        l.players = players;
        l.capacity = 16;
        l.isPublic = isPublic;
        m_lobbies.push_back(l);
    };
    lobby("Lobby 1", api::Regions[0], 12, true);
    lobby("Lobby 2", api::Regions[0], 16, true);
    lobby("Lobby 3", api::Regions[0], 3, true);
    lobby("Drift kings", api::Regions[0], 5, true);
    lobby("Nur Sprint", api::Regions[0], 9, true);
    lobby("夜の峠", api::Regions[0], 7, true);
    lobby("Beacon Hill", api::Regions[0], 1, true);
    lobby("Coal Harbor", api::Regions[0], 2, true);
    lobby("secret", api::Regions[0], 2, false);
}

api::Status FakeNet::status()
{
    api::Status s = state;
    s.chatWaitSeconds = wait();
    return s;
}

int FakeNet::wait() const
{
    if (int(m_sentUs.size()) < ChatPerMinute)
        return 0;
    return int((m_sentUs.front() + 60000000 - m_now + 999999) / 1000000);
}

void FakeNet::addRace(const api::Race& race)
{
    m_races.push_back(race);
    ++m_revisions.races;
}

void FakeNet::removeRace(uint32_t lobbyId)
{
    m_races.erase(std::remove_if(m_races.begin(), m_races.end(), [&](const api::Race& r) { return r.lobbyId == lobbyId; }),
                  m_races.end());
    ++m_revisions.races;
}

void FakeNet::setRaceLobby(const api::RaceLobby& lobby)
{
    if (lobby.lobbyId != m_raceLobby.lobbyId)
    {
        m_messages.erase(std::remove_if(m_messages.begin(), m_messages.end(), [](const api::Message& m) { return m.scope == Scope::Event; }),
                         m_messages.end());
        ++m_revisions.chat;
    }
    m_raceLobby = lobby;
    if (lobby.lobbyId)
        m_raceKind = lobby.kind;
    m_raceLobby.canStart = lobby.mine && lobby.state == api::RaceState::Waiting && (lobby.players >= 2 || lobby.solo);
    state.canSwitch = !lobby.lobbyId;
    ++m_revisions.raceLobby;
    ++m_revisions.status;
}

void FakeNet::raceNote(api::RaceNote note, const char* name, int number)
{
    api::RaceNotice n;
    n.id = m_raceNotices.empty() ? 1 : m_raceNotices.back().id + 1;
    n.note = note;
    n.name = name;
    n.number = number;
    n.ofRace = note != api::RaceNote::NoCar;
    n.kind = m_raceKind;
    m_raceNotices.push_back(n);
    if (m_raceNotices.size() > 8)
        m_raceNotices.erase(m_raceNotices.begin());
    ++m_revisions.raceLobby;
}

void FakeNet::raceResult(const api::RaceResult& result)
{
    const uint32_t id = m_raceResult.id + 1;
    m_raceResult = result;
    m_raceResult.id = id;
    ++m_revisions.raceLobby;
}

void FakeNet::raceFeeIs(int fee)
{
    m_raceFee = fee;
    ++m_revisions.raceLobby;
}

const std::vector<api::RaceResult>& FakeNet::scriptResults()
{
    typedef api::RaceKind K;
    typedef api::RaceEnd E;
    typedef api::RaceCareer C;
    static std::vector<api::RaceResult> all;
    if (!all.empty())
        return all;
    const auto add = [&](K kind, E end, int place, int prize, C career) -> api::RaceResult& {
        api::RaceResult r;
        r.kind = kind;
        r.end = end;
        r.place = place;
        r.prize = prize;
        r.career = career;
        if (place > 1 || end == E::Unfinished)
            r.winner = "Rachel";
        all.push_back(r);
        return all.back();
    };
    add(K::Circuit, E::Place, 1, 400, C::Took).engine = -8;
    add(K::Sprint, E::Place, 1, 400, C::None).engine = 12;
    add(K::StreetX, E::Place, 2, 300, C::OnlyWin);
    add(K::Drift, E::Place, 1, 0, C::Waits);
    add(K::Drag, E::Place, 1, 1200, C::Refused);
    add(K::Sprint, E::Place, 1, 400, C::None).alone = true;
    add(K::Circuit, E::Unfinished, 0, 0, C::None);
    add(K::Circuit, E::Quit, 0, 0, C::None).fee = 75;
    add(K::Sprint, E::Quit, 0, 0, C::None);
    {
        api::RaceResult& r = add(K::Url, E::Place, 2, 1500, C::OnlyWin);
        r.heats = { 2, 1, 0 };
        r.points = 14;
    }
    add(K::Url, E::Cut, 0, 0, C::None).heats = { 2 };
    add(K::Circuit, E::Cut, 0, 0, C::None);
    for (int k = 0; k <= int(api::RaceOff::Nobody); ++k)
    {
        api::RaceResult& r = add(K::StreetX, E::Off, 0, 0, C::None);
        r.off = api::RaceOff(k);
        r.who = r.off == api::RaceOff::Host ? "Rachel" : "";
    }
    return all;
}

const std::vector<api::RaceFacts>& FakeNet::scriptFacts()
{
    static std::vector<api::RaceFacts> all;
    for (int k = int(api::Counts::Yes); all.size() < size_t(api::Counts::No); ++k)
    {
        api::RaceFacts f;
        f.counts = api::Counts(k);
        f.fee = k < 4 ? 75 : k < 7 ? 225 : 375;
        f.even = k % 2 == 1;
        f.outpaced = k % 3 == 1;
        all.push_back(f);
    }
    return all;
}

bool FakeNet::startRace(bool solo)
{
    if (!m_raceLobby.canStart || m_raceLobby.solo != solo)
        return false;
    if (solo)
    {
        ++raceSolos;
        setRaceLobby(api::RaceLobby());
        return true;
    }
    ++raceStarts;
    api::RaceLobby lobby = m_raceLobby;
    lobby.state = api::RaceState::Starting;
    lobby.startsIn = 5;
    setRaceLobby(lobby);
    m_raceOffAt = m_now + 5000000;
    return true;
}

bool FakeNet::nextCar()
{
    if ((m_raceLobby.state != api::RaceState::Waiting && m_raceLobby.state != api::RaceState::Choosing) || m_raceLobby.cars < 2)
        return false;
    static const char* const Names[] = { "Skyline", "Hummer H2", "RX-8" };
    static const int Ratings[] = { 312, 187, 254 };
    ++carTaps;
    api::RaceLobby lobby = m_raceLobby;
    lobby.car = Names[carTaps % std::min(lobby.cars, 3)];
    lobby.rating = Ratings[carTaps % std::min(lobby.cars, 3)];
    setRaceLobby(lobby);
    return true;
}

bool FakeNet::openRace()
{
    if (m_raceLobby.state != api::RaceState::Choosing)
        return false;
    ++raceOpens;
    api::RaceLobby lobby = m_raceLobby;
    lobby.state = api::RaceState::Waiting;
    lobby.players = 1;
    lobby.cars = 1;
    setRaceLobby(lobby);
    return true;
}

bool FakeNet::nextWho()
{
    api::RaceLobby lobby = m_raceLobby;
    if (lobby.who == api::Who::None)
        return false;
    lobby.who = lobby.who == api::Who::Similar ? api::Who::Everyone : api::Who::Similar;
    setRaceLobby(lobby);
    return true;
}

bool FakeNet::leaveRace()
{
    if (!m_raceLobby.lobbyId || m_raceLobby.state == api::RaceState::Starting)
        return false;
    ++raceLeaves;
    setRaceLobby(api::RaceLobby());
    raceNote(api::RaceNote::Left);
    return true;
}

// Hosts a race that fills, starts and is called off; then a guest's.
void FakeNet::raceScript(int event)
{
    const int at = event % 24;
    api::RaceLobby lobby = m_raceLobby;
    const std::vector<api::RaceFacts>& facts = scriptFacts();
    lobby.facts = facts[size_t(event / 24 * 2 + (at >= 14)) % facts.size()];
    const std::vector<api::RaceResult>& results = scriptResults();
    if (at == 1 || at == 19 || at == 22)
        raceResult(results[size_t(event / 24 * 3 + (at == 1 ? 0 : at == 19 ? 1 : 2)) % results.size()]);
    if (at >= 5 && at <= 11 && (at == 5 || lobby.mine))
    {
        lobby.lobbyId = 900;
        lobby.kind = api::RaceKind::StreetX;
        lobby.reward = 800;
        lobby.stage = 5;
        lobby.laps = 4;
        lobby.track = "Industrial Park Track 3 Reverse";
        lobby.state = api::RaceState::Waiting;
        lobby.players = std::min(at - 4, 4);
        lobby.solo = lobby.players < 2;
        if (lobby.car.empty())
        {
            lobby.car = "Skyline";
            lobby.rating = 312;
        }
        lobby.cars = 3;
        lobby.max = 4;
        lobby.host = "You";
        lobby.mine = true;
        if (at == 8)
        {
            setRaceLobby(lobby);
            startRace(false);
        }
        else if (at == 11)
        {
            setRaceLobby(api::RaceLobby());
            raceNote(api::RaceNote::Nobody, "", 5);
        }
        else if (at < 8)
            setRaceLobby(lobby);
        if (at == 6 || at == 7)
            say(Scope::Event, at == 6 ? "Rachel" : "Caleb", at == 6 ? "Waiting for one more?" : "Start it, the last one is not coming");
    }
    else if (at >= 14 && at <= 18 && (at == 14 || (lobby.lobbyId && !lobby.mine)))
    {
        lobby.lobbyId = 901;
        lobby.kind = api::RaceKind::Sprint;
        lobby.reward = 500;
        lobby.stage = 2;
        lobby.track = "Garibaldi Run";
        lobby.state = at == 14 ? api::RaceState::Asking : api::RaceState::Waiting;
        lobby.players = std::min(at - 13, 3);
        lobby.max = 4;
        lobby.host = "Rachel";
        lobby.mine = false;
        lobby.car = "MX-5 Miata";
        lobby.cars = 2;
        lobby.rating = 180;
        lobby.of = 320;
        lobby.weak = true;
        lobby.strong = 594;
        setRaceLobby(at == 18 ? api::RaceLobby() : lobby);
        if (at == 16)
            say(Scope::Event, "Rachel", "I start as soon as Caleb is here");
        if (at == 18)
            raceNote(api::RaceNote::CalledOff, "Rachel");
    }
}

void FakeNet::say(Scope scope, const char* name, const char* text)
{
    api::Message m;
    m.id = m_nextMessage++;
    m.scope = scope;
    m.name = name;
    m.text = text;
    m.atUs = m_now;
    m_messages.push_back(m);
    if (m_messages.size() > 60)
        m_messages.erase(m_messages.begin());
    ++m_revisions.chat;
}

std::vector<api::Message> FakeNet::messages(Scope scope)
{
    std::vector<api::Message> out;
    for (const api::Message& m : m_messages)
        if (m.scope == scope)
            out.push_back(m);
    return out;
}

api::Ticket FakeNet::ask(Result result, const std::string& lobby, bool enters)
{
    const api::Ticket ticket = m_next++;
    m_requests[ticket] = { m_now + 600000, m_forced == Result::Pending ? result : m_forced, lobby, enters, false, 0 };
    return ticket;
}

api::Ticket FakeNet::refreshLobbies()
{
    const api::Ticket ticket = ask(Result::Ok);
    m_requests[ticket].listed = true;
    return ticket;
}

api::Ticket FakeNet::findLobby(const std::string& name)
{
    bool found = false;
    for (const api::Lobby& l : m_lobbies)
        found = found || l.name == name;
    return ask(found ? Result::Ok : Result::Gone, name);
}

bool FakeNet::foundLobby(api::Ticket ticket, api::Lobby* out)
{
    const auto r = m_requests.find(ticket);
    if (r == m_requests.end() || result(ticket) != Result::Ok)
        return false;
    for (const api::Lobby& l : m_lobbies)
        if (l.name == r->second.lobby)
        {
            *out = l;
            return true;
        }
    return false;
}

api::Ticket FakeNet::switchLobby(const std::string& name)
{
    for (const api::Lobby& l : m_lobbies)
        if (l.name == name)
            return ask(l.players >= l.capacity ? Result::Full : Result::Ok, name, true);
    return ask(Result::Gone, name, true);
}

api::Ticket FakeNet::createLobby(const std::string& name, bool isPublic, const std::string& region)
{
    for (const api::Lobby& l : m_lobbies)
        if (l.name == name)
            return ask(Result::Taken, name, true);
    if (name.find_first_not_of(' ') == std::string::npos)
        return ask(Result::BadName, name, true);
    api::Lobby l;
    l.name = name;
    l.region = region;
    l.capacity = 16;
    l.isPublic = isPublic;
    m_lobbies.push_back(l);
    return ask(Result::Ok, name, true);
}

api::Ticket FakeNet::joinRace(uint32_t lobbyId)
{
    joinedRace = lobbyId;
    bool there = false;
    for (const api::Race& r : m_races)
        there = there || (r.lobbyId == lobbyId && r.players < r.max);
    return ask(there ? Result::Ok : Result::Gone);
}

void FakeNet::setPanel(const api::RacePanel& panel)
{
    m_panel = panel;
    ++m_revisions.panel;
}

bool FakeNet::nextPanelLobby()
{
    if (m_panel.lobbies.size() < 2)
        return false;
    m_panel.page = (m_panel.page + 1) % m_panel.lobbies.size();
    ++m_revisions.panel;
    return true;
}

api::Ticket FakeNet::joinPanelLobby(uint32_t lobbyId)
{
    panelJoined = lobbyId;
    bool there = false;
    for (const api::PanelLobby& l : m_panel.lobbies)
        there = there || (l.lobbyId == lobbyId && l.players < l.max);
    return ask(there ? Result::Ok : Result::Gone);
}

api::Ticket FakeNet::sendChat(Scope scope, const std::string& text)
{
    if (wait() > 0)
        return ask(Result::Limited);
    if (scope == Scope::Event && !m_raceLobby.lobbyId)
        return ask(Result::NotAllowed);
    m_sentUs.push_back(m_now);
    ++m_revisions.status;
    say(scope, "You", text.c_str());
    api::Message& m = m_messages.back();
    m.mine = true;
    m.delivery = api::Delivery::Sending;
    const api::Ticket ticket = ask(Result::Ok);
    m_requests[ticket].message = m.id;
    return ticket;
}

Result FakeNet::result(api::Ticket ticket)
{
    const auto r = m_requests.find(ticket);
    return r == m_requests.end() ? Result::Gone : r->second.dueUs > 0 ? Result::Pending : r->second.result;
}

void FakeNet::finish(Request& r)
{
    r.dueUs = 0;
    if (r.listed && r.result == Result::Ok)
    {
        m_listed.clear();
        for (api::Lobby l : m_lobbies)
        {
            l.current = l.name == state.lobby;
            if (l.isPublic || l.current)
                m_listed.push_back(l);
        }
        ++m_revisions.lobbies;
    }
    if (r.enters && r.result == Result::Ok)
    {
        for (api::Lobby& l : m_lobbies)
        {
            l.players -= l.name == state.lobby;
            if (l.name != r.lobby)
                continue;
            ++l.players;
            state.region = l.region;
            state.players = l.players;
        }
        state.lobby = r.lobby;
        ++m_revisions.status;
    }
    if (r.message)
    {
        for (api::Message& m : m_messages)
            if (m.id == r.message)
                m.delivery = r.result == Result::Ok ? api::Delivery::Sent : api::Delivery::Refused;
        ++m_revisions.chat;
    }
}

static std::string folded(const std::string& name)
{
    std::string f;
    for (char c : name)
        if (c != ' ')
            f += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return f;
}

std::vector<api::World> FakeNet::worlds()
{
    static const int Counts[] = { 1092, 59, 37, 29, 23 };
    std::vector<api::World> out;
    for (int i = 0; i <= 4; ++i)
    {
        api::World w;
        w.name = i ? "World " + std::to_string(i) : "";
        w.number = i;
        w.noGhost = i == 4;
        w.players = m_counted ? Counts[i] : -1;
        out.push_back(w);
    }
    const std::string own = folded(world);
    if (!own.empty() && (own.size() != 6 || own.compare(0, 5, "world") != 0 || own[5] < '1' || own[5] > '4'))
    {
        api::World w;
        w.name = world;
        w.players = m_counted ? 2 : -1;
        out.push_back(w);
    }
    for (api::World& w : out)
        w.current = folded(w.name) == own;
    return out;
}

void FakeNet::askWorlds()
{
    ++worldAsks;
    if (!m_countsAt)
        m_countsAt = m_now + 300000;
}

api::Result FakeNet::changeWorld(const std::string& name)
{
    if (name.size() > size_t(api::WorldNameBytes))
        return Result::BadName;
    if (folded(name).find("blocked") != std::string::npos)
        return Result::NotAllowed;
    if (folded(name) == folded(!m_move.done && m_move.id ? m_move.name : world))
        return Result::Busy;
    m_move.id++;
    m_move.name = name;
    m_move.done = false;
    m_move.wait = worldHold;
    m_moveAt = m_now + 200000;
    ++m_revisions.worlds;
    return Result::Ok;
}

void FakeNet::worldStep()
{
    if (m_countsAt && m_now >= m_countsAt)
    {
        m_countsAt = 0;
        if (countsKnown)
        {
            m_counted = true;
            ++m_revisions.worlds;
        }
    }
    if (!m_move.id || m_move.done)
        return;
    if (m_move.wait != worldHold)
    {
        m_move.wait = worldHold;
        ++m_revisions.worlds;
    }
    if (worldHold != api::WorldWait::None || m_now < m_moveAt)
        return;
    m_move.done = true;
    world = m_move.name;
    state.lobby = "nfsu2.xyz" + (world.empty() ? std::string() : " - " + world);
    state.ghostOffWorld = folded(world) == "world4" ? 4 : 0;
    ++m_revisions.worlds;
    ++m_revisions.status;
}

void FakeNet::step(int64_t nowUs, bool script)
{
    const int before = wait();
    if (script && m_now)
        m_scripted += nowUs - m_now;
    m_now = nowUs;
    while (!m_sentUs.empty() && m_sentUs.front() + 60000000 <= nowUs)
        m_sentUs.pop_front();
    if (wait() != before)
        ++m_revisions.status;
    for (auto& r : m_requests)
        if (r.second.dueUs > 0 && r.second.dueUs <= nowUs)
            finish(r.second);
    while (m_requests.size() > 64)
        m_requests.erase(m_requests.begin());
    if (m_raceOffAt && nowUs < m_raceOffAt)
    {
        api::RaceLobby lobby = m_raceLobby;
        lobby.startsIn = int((m_raceOffAt - nowUs + 999999) / 1000000);
        if (!(lobby == m_raceLobby))
            setRaceLobby(lobby);
    }
    if (m_raceOffAt && nowUs >= m_raceOffAt)
    {
        m_raceOffAt = 0;
        api::RaceLobby lobby = m_raceLobby;
        lobby.state = api::RaceState::Waiting;
        lobby.startsIn = 0;
        lobby.players = 1;
        setRaceLobby(lobby);
        raceNote(api::RaceNote::LeftAlone);
    }
    worldStep();
    if (!script)
        return;
    static const int Every = 5;
    const int due = int(m_scripted / 1000000 / Every);
    for (; m_event < due; ++m_event)
    {
        static const struct { Scope scope; const char* name; const char* text; } Lines[] = {
            { Scope::Lobby, "Rachel", "Meet at the airport" },
            { Scope::Global, "Kovač", "Anyone up for a URL race in Jackson Heights?" },
            { Scope::Lobby, "Caleb", "Drift at Coal Harbor, the prize is good and there are two places left for anyone in stage 3" },
            { Scope::Lobby, "ドリフト", "いい車ですね！" },
            { Scope::Lobby, "Юрий", "Кто на спринт?" },
            { Scope::Global, "박지훈", "안녕하세요" },
        };
        const auto& line = Lines[m_event % 6];
        say(line.scope, line.name, line.text);
        if (m_event % 12 == 1 || m_event % 12 == 3)
        {
            api::Race r;
            r.lobbyId = uint32_t(100 + m_event);
            r.kind = api::RaceKind((m_event / 2) % 6);
            r.reward = uint32_t(400 + 100 * (m_event % 5));
            r.stage = 1 + m_event % 5;
            r.host = m_event % 12 == 1 ? "Rachel" : "Caleb";
            r.lobby = m_event % 12 == 1 ? "Lobby 1" : "Lobby 3";
            r.players = 1;
            r.max = 4;
            addRace(r);
        }
        raceScript(m_event);
        if (m_event % 12 == 9 && !m_races.empty())
            removeRace(m_races.front().lobbyId);
        if (m_event == 30)
        {
            state.lobby = "Lobby 3";
            ++state.moves;
            ++m_revisions.status;
        }
    }
}

}}

#endif
