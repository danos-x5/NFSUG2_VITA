// The online menu's side of the relay (docs/online-menu-server.md). Chat text is never logged.
#include "menulink.h"
#include "chattext.h"
#include "ruleswire.h"
#include "roam_core.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace roam
{

using menuapi::Result;
using menuapi::Ticket;

namespace
{

const int64_t ResendUs = 1000000;
const int64_t RequestUs = 6000000;
const int64_t ChatUs = 15000000;
const int64_t SyncUs = 5000000;         // a question now and then, in case the last answer is old
const size_t  ChatKeep = 100;           // messages per scope the menu keeps
const size_t  RequestsKeep = 64;
const size_t  MembersKeep = 4;
const int64_t MembersUs = 10000000;     // a race's players not said for this long are old
const int64_t MoveUs = 3000000;         // a move the server no longer repeats is off
const int64_t TellUs = 200000;          // between two frames of what changed
const size_t  LobbyRulesKeep = 4;
const int64_t LoanKeptUs = 120000000;   // a loaner record of a lobby we are not in or shown
const int     LendTries = 10;           // then the server takes no loaners

// A room key's name until the server says it.
std::string nameOf(const std::string& key)
{
    return key.empty() || key.compare(0, 2, "@~") == 0 ? std::string() : key.substr(1);
}

menuapi::Lobby lobbyRow(relay::FrameReader& r)
{
    menuapi::Lobby l;
    const uint8_t flags = r.u8();
    l.isPublic = (flags & relay::LobbyPublic) != 0;
    l.current = (flags & relay::LobbyCurrent) != 0;
    l.players = r.u16();
    l.capacity = r.u16();
    int n = 0;
    const char* t = r.text(&n);
    l.name.assign(t, size_t(n));
    l.region = relay::regionName(r.u8());
    return l;
}

}

MenuLink::MenuLink(uint32_t seed) : m_lock("roam_menu"), m_next(seed ? seed : 1), m_loanLock("roam_loan")
{
}

void MenuLink::welcome(const relay::WelcomeMsg& w, bool caps, int64_t now)
{
    pf::LockGuard guard(m_lock);
    const std::string key = w.roomKey;
    m_online = true;
    m_menu = m_lastMenu = caps && (w.caps & relay::CapMenu);
    m_hosts = m_menu && (w.caps & relay::CapHost);
    m_rules = m_menu && (w.caps & relay::CapRules);
    m_toldAck = m_ruleVersion = m_ruleAck = 0;
    m_nextTell = now;
    m_lobbyRules.clear();
    ++m_words;
    m_synced = false;
    m_nextSync = now;
    m_lastOnline = now;
    m_raceVersion = m_raceAck = 0;
    m_racePart.clear();
    m_races.clear();
    m_move = Place();
    m_moveSeen = 0;
    ++m_rev.races;
    if (key != m_key)
    {
        m_chat[0].clear();
        m_epoch[0] = m_have[0] = 0;
        m_players = 0;
        m_name = nameOf(key);
        m_region.clear();
        ++m_rev.chat;
    }
    m_capacity = w.lobbyMax ? w.lobbyMax : w.roomMax;
    if (m_menu && !m_expect.empty() && key != m_expect)
    {
        ++m_moves;
        m_movedWhy = key == m_whyKey ? m_whyOf : uint8_t(relay::MoveFull);
    }
    m_key = m_expect = key;
    ++m_rev.status;
    ++m_rev.lobbies;
}

void MenuLink::offline()
{
    pf::LockGuard guard(m_lock);
    if (!m_online)
        return;
    m_online = m_menu = m_synced = m_rules = false;
    m_ping = -1;
    m_races.clear();
    m_lobbyRules.clear();
    ++m_words;
    m_members.clear();
    m_memberOrder.clear();
    m_loanAcks.clear();
    m_idents.clear();
    m_idAcks.clear();
    m_idDue = !m_idRecord.empty();
    m_idTries = 0;
    m_idNext = 0;
    m_lendDue = m_lendLobby != 0;
    m_lendNext = 0;
    m_lendTries = 0;
    {
        pf::LockGuard loans(m_loanLock);
        m_loans.clear();
    }
    for (auto& r : m_requests)
        if (r.second.kind != Kind::Own && r.second.result == Result::Pending)
            if (r.second.kind != Kind::Chat || r.second.scope != menuapi::Scope::Global)
                finish(r.first, r.second, Result::NoConnection);
    ++m_rev.status;
    ++m_rev.races;
}

Ticket MenuLink::add(Kind kind, int64_t now, int64_t wait, Request** out)
{
    while (m_requests.size() >= RequestsKeep)
    {
        auto old = m_requests.end();
        for (auto i = m_requests.begin(); i != m_requests.end(); ++i)
            if (i->second.result != Result::Pending && (old == m_requests.end() || int32_t(i->first - old->first) < 0))
                old = i;
        m_requests.erase(old == m_requests.end() ? m_requests.begin() : old);
    }
    if (!++m_next)
        ++m_next;
    Request& r = m_requests[m_next];
    r.kind = kind;
    r.next = now;
    r.until = now + wait;
    if (kind != Kind::Own && !(m_online && m_menu))
        r.result = Result::NoConnection;
    *out = &r;
    return m_next;
}

void MenuLink::seal(Request& r, relay::FrameWriter& w, const uint8_t* bytes)
{
    const int n = w.size();
    r.frame.assign(bytes, bytes + n);
    if (!n)
        r.result = Result::NotAllowed;
}

void MenuLink::finish(Ticket t, Request& r, Result result)
{
    r.result = result;
    if (r.kind == Kind::Chat)
        chatDelivery(t, result == Result::Ok ? menuapi::Delivery::Sent : menuapi::Delivery::Refused);
}

void MenuLink::chatDelivery(Ticket t, menuapi::Delivery d)
{
    for (auto& log : m_chat)
        for (menuapi::Message& m : log)
            if (m.mine && m.id == t && m.delivery != d)
            {
                m.delivery = d;
                ++m_rev.chat;
            }
}

Ticket MenuLink::ticket()
{
    pf::LockGuard guard(m_lock);
    Request* r;
    return add(Kind::Own, 0, 0, &r);
}

void MenuLink::setResult(Ticket t, Result result)
{
    pf::LockGuard guard(m_lock);
    auto i = m_requests.find(t);
    if (i != m_requests.end())
        i->second.result = result;
}

Result MenuLink::result(Ticket t)
{
    pf::LockGuard guard(m_lock);
    auto i = m_requests.find(t);
    return i == m_requests.end() ? Result::Gone : i->second.result;
}

void MenuLink::listPage(Ticket t, Request& r)
{
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::LobbyList);
    w.u32(0);
    w.u32(t);
    w.u8(uint32_t(r.page));
    seal(r, w, b);
    r.next = 0;
}

Ticket MenuLink::list(int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const Ticket t = add(Kind::List, now, RequestUs, &r);
    listPage(t, *r);
    return t;
}

Ticket MenuLink::find(const std::string& name, int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const Ticket t = add(Kind::Find, now, RequestUs, &r);
    const std::string clean = chattext::cleanName(name, relay::LobbyNameChars, relay::LobbyNameBytes);
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::LobbyFind);
    w.u32(0);
    w.u32(t);
    w.text(clean.data(), int(clean.size()));
    seal(*r, w, b);
    return t;
}

bool MenuLink::found(Ticket t, menuapi::Lobby* out)
{
    pf::LockGuard guard(m_lock);
    auto i = m_requests.find(t);
    if (i == m_requests.end() || i->second.kind != Kind::Find || i->second.rows.empty())
        return false;
    *out = i->second.rows[0];
    return true;
}

Ticket MenuLink::reserve(const std::string& name, int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const Ticket t = add(Kind::Reserve, now, RequestUs, &r);
    const std::string clean = chattext::cleanName(name, relay::LobbyNameChars, relay::LobbyNameBytes);
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::LobbyReserve);
    w.u32(0);
    w.u32(t);
    w.text(clean.data(), int(clean.size()));
    seal(*r, w, b);
    return t;
}

Ticket MenuLink::create(const std::string& name, bool isPublic, const std::string& region, int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const Ticket t = add(Kind::Create, now, RequestUs, &r);
    const std::string clean = chattext::cleanName(name, relay::LobbyNameChars, relay::LobbyNameBytes);
    const int label = region.empty() ? relay::RegionDefault : relay::regionIndex(region.c_str());
    if (clean.empty() || chattext::characters(name) > relay::LobbyNameChars)
        r->result = Result::BadName;
    if (label < 0)
        r->result = Result::NotAllowed;
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::LobbyCreate);
    w.u32(0);
    w.u32(t);
    w.u8(isPublic ? relay::LobbyPublic : 0);
    w.text(clean.data(), int(clean.size()));
    w.u8(uint32_t(label < 0 ? 0 : label));
    seal(*r, w, b);
    return t;
}

bool MenuLink::reserved(Ticket t, Place* out)
{
    pf::LockGuard guard(m_lock);
    auto i = m_requests.find(t);
    if (i == m_requests.end() || i->second.result != Result::Ok || !i->second.place.id)
        return false;
    *out = i->second.place;
    return true;
}

Ticket MenuLink::joinRace(uint32_t lobby, int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const Ticket t = add(Kind::Race, now, RequestUs, &r);
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::RaceJoin);
    w.u32(0);
    w.u32(t);
    w.u32(lobby);
    seal(*r, w, b);
    return t;
}

bool MenuLink::raceGo(Ticket t, RaceGo* out)
{
    pf::LockGuard guard(m_lock);
    auto i = m_requests.find(t);
    if (i == m_requests.end() || i->second.result != Result::Ok || !i->second.go.lobby)
        return false;
    *out = i->second.go;
    return true;
}

Ticket MenuLink::chat(menuapi::Scope scope, const std::string& text, int64_t now)
{
    pf::LockGuard guard(m_lock);
    Request* r;
    const std::string clean = chattext::clean(text, relay::ChatChars, relay::ChatBytes);
    const Ticket t = add(Kind::Chat, now, ChatUs, &r);
    r->scope = scope;
    const bool event = scope == menuapi::Scope::Event;
    if (clean.find_first_not_of(' ') == std::string::npos || (event && !m_event)
        || (scope == menuapi::Scope::Global && !menuapi::AllChats))
    {
        r->result = Result::NotAllowed;
        return t;
    }
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::ChatSend);
    w.u32(0);
    w.u32(t);
    w.u8(uint32_t(scope));
    w.text(clean.data(), int(clean.size()), true);
    if (event)
        w.u32(m_event);
    seal(*r, w, b);
    menuapi::Message m;
    m.id = t;
    m.scope = scope;
    m.text = clean;
    m.mine = true;
    m.delivery = r->result == Result::Pending ? menuapi::Delivery::Sending : menuapi::Delivery::Refused;
    m.atUs = now;
    m_chat[int(scope)].push_back(m);
    keep(m_chat[int(scope)]);
    ++m_rev.chat;
    return t;
}

void MenuLink::eventLobby(uint32_t lobby, int64_t now)
{
    pf::LockGuard guard(m_lock);
    if (lobby == m_event)
        return;
    m_event = lobby;
    m_eventOn = false;
    m_epoch[relay::ChatEvent] = m_have[relay::ChatEvent] = 0;
    for (auto& r : m_requests)
        if (r.second.kind == Kind::Chat && r.second.scope == menuapi::Scope::Event && r.second.result == Result::Pending)
            r.second.result = Result::NotAllowed;
    m_chat[relay::ChatEvent].clear();
    m_nextSync = now;
    ++m_rev.chat;
}

void MenuLink::keep(std::deque<menuapi::Message>& log)
{
    while (log.size() > ChatKeep)
        log.pop_front();
}

// Of an event chat before: all but what we are still sending.
void MenuLink::dropSent(std::deque<menuapi::Message>& log)
{
    for (auto m = log.begin(); m != log.end();)
        m = m->mine && m->delivery == menuapi::Delivery::Sending ? std::next(m) : log.erase(m);
    ++m_rev.chat;
}

// A chat message in order; a repeat or one past a gap waits for the server's next try.
void MenuLink::chatRow(const uint8_t* f, int n, int64_t now)
{
    relay::FrameReader r(f, n);
    const int scope = r.u8();
    const bool oldest = r.u8() != 0;
    const uint32_t epoch = r.u32(), seq = r.u32(), client = r.u32(), age = r.u32();
    int nameLen = 0, textLen = 0;
    const char* name = r.text(&nameLen);
    const char* text = r.text(&textLen, true);
    if (r.bad() || scope >= relay::ChatScopes || !m_synced || epoch != m_epoch[scope])
        return;
    m_nextSync = std::min(m_nextSync, now);
    if (seq <= m_have[scope] || (seq != m_have[scope] + 1 && !oldest))
    {
        ++m_stats.chatRepeats;
        return;
    }
    m_have[scope] = seq;
    if (scope == int(menuapi::Scope::Global) && !menuapi::AllChats)
        return;
    ++m_stats.chatRows;
    for (menuapi::Message& m : m_chat[scope])
        if (m.mine && m.id == client)
        {
            m.name.assign(name, size_t(nameLen));
            if (m.delivery == menuapi::Delivery::Sending)
                m.delivery = menuapi::Delivery::Sent;
            ++m_rev.chat;
            return;
        }
    menuapi::Message m;
    if (!++m_next)
        ++m_next;
    m.id = m_next;
    m.scope = menuapi::Scope(scope);
    m.name.assign(name, size_t(nameLen));
    m.text = chattext::clean(std::string(text, size_t(textLen)), relay::ChatChars, relay::ChatBytes);
    m.atUs = now - int64_t(age) * 1000000;
    m_chat[scope].push_back(m);
    keep(m_chat[scope]);
    ++m_rev.chat;
}

// The joinable races, in parts of one version.
void MenuLink::raceList(const uint8_t* f, int n)
{
    relay::FrameReader r(f, n);
    const uint32_t version = r.u32();
    const int part = r.u8(), parts = r.u8(), rows = r.u8();
    std::vector<RaceRow> got;
    for (int k = 0; k < rows; ++k)
    {
        RaceRow row;
        row.lobby = r.u32();
        row.race = r.u32();
        row.host = r.u32();
        row.x = int16_t(r.u16());
        row.y = int16_t(r.u16());
        row.bits = r.u16();
        row.players = r.u8();
        row.max = r.u8();
        const uint8_t flags = r.u8();
        row.own = (flags & relay::LobbyCurrent) != 0;
        row.ownPrivate = row.own && !(flags & relay::LobbyPublic);
        int len = 0;
        const char* t = r.text(&len);
        row.hostName.assign(t, size_t(len));
        t = r.text(&len);
        row.room.assign(t, size_t(len));
        got.push_back(row);
    }
    if (r.bad() || part >= parts || int32_t(version - m_raceVersion) < 0)
        return;
    for (RaceRow& row : got)        // after the rows: an older server sends none
        row.rating = r.u16();
    for (RaceRow& row : got)        // and one before CapRules no verdicts
    {
        int len = 0;
        const char* t = r.text(&len);
        row.ruled = len > 0;
        row.word = rules::verdictOf(rules::Fields(reinterpret_cast<const uint8_t*>(t), len));
    }
    if (version != m_raceVersion)
    {
        m_raceVersion = version;
        m_racePart.clear();
    }
    m_racePart[part] = got;
    if (int(m_racePart.size()) != parts)
        return;
    std::vector<RaceRow> all;
    for (const auto& p : m_racePart)
        all.insert(all.end(), p.second.begin(), p.second.end());
    m_races.swap(all);
    {
        pf::LockGuard loans(m_loanLock);
        for (auto i = m_loans.begin(); i != m_loans.end();)
        {
            const bool listed = std::any_of(m_races.begin(), m_races.end(), [&](const RaceRow& r) { return r.lobby == i->first; });
            const bool ours = listed || i->first == m_event || m_members.count(i->first);
            i = !ours && m_now - i->second.at > LoanKeptUs ? m_loans.erase(i) : std::next(i);
        }
    }
    ++m_words;
    m_raceAck = version;
    ++m_stats.raceLists;
    ++m_rev.races;
}

bool MenuLink::receive(const uint8_t* f, int n, int64_t now)
{
    const bool ruled = n >= relay::Header && f[0] >= relay::PlayerInfo && f[0] <= relay::LoanerCarAck;
    if (n < relay::Header || !relay::menuFrame(f[0]))
        return false;
    pf::LockGuard guard(m_lock);
    ++m_stats.received;
    if (f[0] == relay::LoanerCar || f[0] == relay::LoanerCarAck)
    {
        loanerFrame(f, n, now);
        return true;
    }
    if (f[0] == relay::CarIdentity || f[0] == relay::CarIdentityAck)
    {
        identityFrame(f, n);
        return true;
    }
    if (f[0] == relay::RaceRules)
    {
        raceRules(f, n);
        return true;
    }
    if (f[0] == relay::PlayerInfoAck)
    {
        const uint32_t version = relay::get32(f + 4);
        if (int32_t(version - m_toldAck) > 0 && int32_t(m_toldVersion - version) >= 0)
            m_toldAck = version;
        for (auto i = m_told.begin(); i != m_told.end();)
            i = i->second.once && int32_t(m_toldAck - i->second.version) >= 0 ? m_told.erase(i) : std::next(i);
        return true;
    }
    if (ruled)
        return true;
    relay::FrameReader r(f, n);
    const uint32_t id = r.u32();
    int len = 0;
    auto q = m_requests.find(id);
    Request* request = q != m_requests.end() && q->second.result == Result::Pending ? &q->second : nullptr;
    switch (f[0])
    {
    case relay::LobbyRows:
    {
        const int page = r.u8(), pages = r.u8(), rows = r.u8();
        if (!request || (request->kind != Kind::List && request->kind != Kind::Find) || page != request->page)
            return true;
        std::vector<menuapi::Lobby> got;
        for (int k = 0; k < rows; ++k)
            got.push_back(lobbyRow(r));
        if (r.bad())
            return true;
        request->rows.insert(request->rows.end(), got.begin(), got.end());
        if (request->kind == Kind::Find)
        {
            finish(id, *request, request->rows.empty() ? Result::Gone : Result::Ok);
            return true;
        }
        if (++request->page < pages)
        {
            listPage(id, *request);
            request->until = now + RequestUs;
            return true;
        }
        m_lobbies = request->rows;
        ++m_rev.lobbies;
        finish(id, *request, Result::Ok);
        return true;
    }
    case relay::LobbyAnswer:
    {
        const uint8_t outcome = r.u8();
        Place p;
        p.id = r.u32();
        r.u32();
        const char* t = r.text(&len);
        p.key.assign(t, size_t(len));
        if (!request || r.bad() || (request->kind != Kind::Reserve && request->kind != Kind::Create))
            return true;
        request->place = p;
        finish(id, *request, outcome >= relay::OutOk && outcome <= relay::OutNotAllowed ? Result(outcome) : Result::NotAllowed);
        return true;
    }
    case relay::RaceAnswer:
    {
        const uint8_t outcome = r.u8();
        RaceGo go;
        go.lobby = r.u32();
        if (outcome == relay::OutOk)
        {
            go.host = r.u32();
            go.race = r.u32();
        }
        if (!request || r.bad() || request->kind != Kind::Race)
            return true;
        const char* word = outcome == relay::OutNotAllowed ? r.text(&len) : "";
        for (RaceRow& row : m_races)
            if (len > 0 && row.lobby == go.lobby)
            {
                row.ruled = true;
                row.word = rules::verdictOf(rules::Fields(reinterpret_cast<const uint8_t*>(word), len));
                ++m_words;
                ++m_rev.races;
            }
        request->go = go;
        finish(id, *request, outcome >= relay::OutOk && outcome <= relay::OutNotAllowed ? Result(outcome) : Result::NotAllowed);
        return true;
    }
    case relay::ChatAnswer:
    {
        const uint8_t outcome = r.u8();
        const int wait = r.u8();
        if (!request || request->kind != Kind::Chat)
            return true;
        m_chatFree = wait ? now + int64_t(wait) * 1000000 : 0;
        ++m_rev.status;
        finish(id, *request, outcome == relay::OutOk ? Result::Ok : outcome == relay::OutLimited ? Result::Limited : Result::NotAllowed);
        return true;
    }
    case relay::ChatRow:
        chatRow(f, n, now);
        return true;
    case relay::ChatSynced:
    {
        const uint32_t lobby = r.u32(), race = r.u32(), event = r.u32();
        m_eventOn = m_event && event && race == m_event;
        const uint32_t epoch[relay::ChatScopes] = { id, lobby, m_eventOn ? event : m_epoch[relay::ChatEvent] };
        bool again = false;
        for (int s = 0; s < relay::ChatScopes; ++s)
            if (epoch[s] != m_epoch[s])
            {
                if (s == relay::ChatEvent)
                    dropSent(m_chat[s]);
                m_epoch[s] = epoch[s];
                m_have[s] = 0;
                again = true;
            }
        m_synced = true;
        m_nextSync = again ? now : now + (m_event && !m_eventOn ? ResendUs : SyncUs);
        return true;
    }
    case relay::RaceList:
        raceList(f, n);
        return true;
    case relay::LobbyInfo:
    {
        const menuapi::Lobby l = lobbyRow(r);
        if (r.bad())
            return true;
        if (l.name != m_name || l.region != m_region || l.players != m_players || l.capacity != m_capacity)
            ++m_rev.status;
        m_name = l.name;
        m_region = l.region;
        m_players = l.players;
        m_capacity = l.capacity;
        return true;
    }
    case relay::LobbyMove:
    {
        r.u32();
        const char* t = r.text(&len);
        if (r.bad())
            return true;
        if (id == m_move.id)
            m_moveHeard = now;
        if (id == m_moveSeen)
            return true;
        m_moveSeen = m_move.id = id;
        m_move.key.assign(t, size_t(len));
        int nameLen = 0;
        r.text(&nameLen);
        m_move.why = r.u8();
        if (r.bad())
            m_move.why = relay::MoveFull;
        m_moveHeard = now;
        m_whyKey = m_move.key;
        m_whyOf = m_move.why;
        ++m_rev.status;
        return true;
    }
    case relay::RaceMembers:
    {
        const int rows = r.u8();
        std::vector<Member> got;
        Hosting h;
        for (int k = 0; k < rows; ++k)
        {
            Member m;
            m.id = r.u32();
            const uint8_t flags = r.u8();
            m.afar = (flags & relay::MemberAfar) != 0;
            m.away = (flags & relay::MemberAway) != 0;
            const char* t = r.text(&len);
            m.name.assign(t, size_t(len));
            got.push_back(m);
            if (flags & relay::MemberIn)
                h.in.push_back(m.id);
            if (flags & relay::MemberOffered)
                h.offered = m.id;
            h.nobody = h.nobody || (flags & relay::MemberNobody);
        }
        h.serial = r.u32();
        h.host = r.u32();
        h.at = now;
        if (r.bad())
            return true;
        const auto held = m_members.find(id);
        if (held != m_members.end() && int32_t(h.serial - held->second.hosting.serial) < 0 && now - held->second.at < MembersUs)
            return true;
        if (!m_members.count(id))
            m_memberOrder.push_back(id);
        m_members[id].who = got;
        m_members[id].hosting = h;
        m_members[id].at = now;
        if (m_memberOrder.size() > MembersKeep)
        {
            m_members.erase(m_memberOrder.front());
            m_memberOrder.pop_front();
        }
        return true;
    }
    default:
        return true;
    }
}

void MenuLink::tick(int64_t now, Send send, void* user)
{
    pf::LockGuard guard(m_lock);
    m_now = now;
    if (m_online)
        m_lastOnline = now;
    for (auto& e : m_requests)
    {
        Request& r = e.second;
        if (r.kind == Kind::Own || r.result != Result::Pending)
            continue;
        if (now >= r.until)
        {
            finish(e.first, r, Result::NoConnection);
            continue;
        }
        if (!m_online || !m_menu || now < r.next || r.frame.empty())
            continue;
        r.next = now + ResendUs;
        send(user, r.frame.data(), int(r.frame.size()));
        ++m_stats.sent;
    }
    if (!m_online || !m_menu)
        return;
    if (m_raceAck)
    {
        uint8_t b[relay::Header];
        send(user, b, relay::putControl(b, relay::RaceListAck, 0, m_raceAck));
        ++m_stats.sent;
        m_raceAck = 0;
    }
    sendInfo(now, send, user);
    sendLoaner(now, send, user);
    sendIdentity(now, send, user);
    if (now >= m_nextSync)
    {
        uint8_t b[relay::MaxFrame];
        relay::FrameWriter w(b, relay::ChatSync);
        w.u32(0);
        for (int s = 0; s < relay::ChatScopes; ++s)
        {
            if (s == relay::ChatEvent)
                w.u32(m_event);
            w.u32(m_epoch[s]);
            w.u32(m_have[s]);
        }
        send(user, b, w.size());
        ++m_stats.sent;
        m_nextSync = now + (m_synced ? SyncUs : ResendUs);
    }
}

void MenuLink::ping(int ms)
{
    pf::LockGuard guard(m_lock);
    if (ms != m_ping)
        ++m_rev.status;
    m_ping = ms;
}

menuapi::Revisions MenuLink::revisions()
{
    pf::LockGuard guard(m_lock);
    return m_rev;
}

void MenuLink::fill(menuapi::Status* s, int64_t now)
{
    pf::LockGuard guard(m_lock);
    s->online = m_online;
    s->lobby = m_name;
    s->region = m_region;
    s->moves = m_moves;
    s->moved = menuapi::MoveWhy(m_movedWhy);
    s->players = m_players;
    s->capacity = m_capacity;
    s->pingMs = m_ping;
    s->chatWaitSeconds = m_chatFree > now ? int((m_chatFree - now + 999999) / 1000000) : 0;
}

std::vector<MenuLink::RaceRow> MenuLink::races()
{
    pf::LockGuard guard(m_lock);
    return m_races;
}

std::vector<menuapi::Message> MenuLink::messages(menuapi::Scope scope)
{
    pf::LockGuard guard(m_lock);
    const std::deque<menuapi::Message>& log = m_chat[int(scope)];
    return std::vector<menuapi::Message>(log.begin(), log.end());
}

std::vector<menuapi::Lobby> MenuLink::lobbies()
{
    pf::LockGuard guard(m_lock);
    return m_lobbies;
}

bool MenuLink::takeMove(Place* out, int64_t now)
{
    pf::LockGuard guard(m_lock);
    if (m_move.id && now - m_moveHeard > MoveUs)
        m_move = Place();
    if (!m_move.id)
        return false;
    *out = m_move;
    m_move = Place();
    return true;
}

void MenuLink::expect(const std::string& key)
{
    pf::LockGuard guard(m_lock);
    m_expect = key;
}

std::string MenuLink::key()
{
    pf::LockGuard guard(m_lock);
    return m_key;
}

bool MenuLink::serverMenu()
{
    pf::LockGuard guard(m_lock);
    return m_menu;
}

bool MenuLink::lastMenu()
{
    pf::LockGuard guard(m_lock);
    return m_lastMenu;
}

int64_t MenuLink::lastOnline()
{
    pf::LockGuard guard(m_lock);
    return m_lastOnline;
}

void MenuLink::statusChanged()
{
    pf::LockGuard guard(m_lock);
    ++m_rev.status;
}

bool MenuLink::member(uint32_t id, Member* out, uint32_t lobby)
{
    pf::LockGuard guard(m_lock);
    for (auto i = m_memberOrder.rbegin(); i != m_memberOrder.rend(); ++i)
        for (const Member& m : m_members[*i].who)
            if (m.id == id && (!lobby || *i == lobby) && m_now - m_members[*i].at < MembersUs)
            {
                *out = m;
                return true;
            }
    return false;
}

bool MenuLink::hosting(uint32_t lobby, Hosting* out)
{
    pf::LockGuard guard(m_lock);
    const auto i = m_members.find(lobby);
    if (!m_hosts || i == m_members.end() || m_now - i->second.at >= MembersUs)
        return false;
    *out = i->second.hosting;
    return true;
}

// The server's word on a lobby; older versions are dropped.
void MenuLink::raceRules(const uint8_t* f, int n)
{
    const uint32_t version = relay::get32(f + 4), lobby = relay::get32(f + 8);
    LobbyRules got;
    got.lobby = lobby;
    const bool whole = rules::each(f + rules::HeadBytes, n - rules::HeadBytes, [&](uint8_t type, rules::Fields r) {
        if (type == rules::RecVerdict)
        {
            got.word = rules::verdictOf(r);
            got.ruled = true;
        }
        else if (type == rules::RecNumbers)
        {
            rules::numbersOf(r, &got.numbers);
            got.own = true;
        }
        else if (type == rules::RecCars)
            rules::factorsOf(r, got.numbers.car, &got.numbers.ncars);
        else if (type == rules::RecGrips)
            rules::factorsOf(r, got.numbers.grip, &got.numbers.ngrips);
    });
    if (!m_rules || !whole || !lobby || int32_t(version - m_ruleVersion) < 0)
        return;
    m_ruleAck = version;
    if (version == m_ruleVersion)
        return;
    m_ruleVersion = version;
    rr_safe(&got.numbers);
    got.serial = ++m_ruleSerial;
    for (auto i = m_lobbyRules.begin(); i != m_lobbyRules.end();)
        i = i->lobby == lobby ? m_lobbyRules.erase(i) : std::next(i);
    m_lobbyRules.push_back(got);
    if (m_lobbyRules.size() > LobbyRulesKeep)
        m_lobbyRules.pop_front();
    ++m_stats.ruleFrames;
    ++m_words;
    ++m_rev.races;
}

void MenuLink::tell(uint8_t type, uint8_t index, const std::vector<uint8_t>& body, bool once)
{
    pf::LockGuard guard(m_lock);
    Told& t = m_told[uint16_t(type << 8 | index)];
    if (t.version && t.body == body)
        return;
    t.body = body;
    t.once = once;
    t.version = ++m_toldVersion;
    m_nextTell = std::min(m_nextTell, m_lastTell + TellUs);
}

// What changed, again each second until confirmed.
void MenuLink::sendInfo(int64_t now, Send send, void* user)
{
    if (m_ruleAck)
    {
        uint8_t b[relay::Header];
        send(user, b, relay::putControl(b, relay::RaceRulesAck, 0, m_ruleAck));
        ++m_stats.sent;
        m_ruleAck = 0;
    }
    if (!m_rules || now < m_nextTell)
        return;
    m_nextTell = now + ResendUs;
    if (m_toldAck == m_toldVersion)
        return;
    std::vector<uint8_t> out;
    for (const auto& t : m_told)
        if (int32_t(t.second.version - m_toldAck) > 0)
            rules::put(out, uint8_t(t.first >> 8), t.second.body);
    uint8_t b[relay::MaxFrame];
    relay::FrameWriter w(b, relay::PlayerInfo);
    w.u32(0);
    w.u32(m_toldVersion);
    memcpy(b + rules::HeadBytes, out.data(), out.size());
    int n = rules::HeadBytes + int(out.size());
    while (n < relay::Header)
        b[n++] = 0;
    m_lastTell = now;
    send(user, b, n);
    ++m_stats.sent;
    ++m_stats.infoSent;
    m_stats.infoBytes += uint32_t(n);
}

void MenuLink::setLoanerCar(uint32_t lobby, const std::string& type, const std::vector<uint8_t>& record)
{
    pf::LockGuard guard(m_lock);
    if (lobby == m_lendLobby && type == m_lendType && record == m_lendRecord)
        return;
    m_lendLobby = lobby;
    m_lendType = type.substr(0, relay::LoanerTypeBytes - 1);
    m_lendRecord.assign(record.begin(), record.begin() + long(std::min(record.size(), size_t(relay::LoanerRecordMax))));
    m_lendCrc = rc_crc32(m_lendRecord.data(), uint32_t(m_lendRecord.size()));
    m_lendDue = true;
    m_lendNext = 0;
    m_lendTries = 0;
}

bool MenuLink::loanerCar(uint32_t lobby, std::string* type, std::vector<uint8_t>* record) const
{
    pf::LockGuard guard(m_loanLock);
    const auto i = m_loans.find(lobby);
    if (!lobby || i == m_loans.end())
        return false;
    *type = i->second.type;
    *record = i->second.record;
    return true;
}

// A host's car for us, or our car's ack.
void MenuLink::loanerFrame(const uint8_t* f, int n, int64_t now)
{
    if (f[0] == relay::LoanerCarAck)
    {
        if (relay::get32(f + 8) == m_lendLobby && relay::get32(f + 12) == (m_lendLobby ? m_lendCrc : 0))
            m_lendDue = false;
        return;
    }
    relay::LoanerMsg m;
    if (!relay::getLoaner(f, n, &m) || !m.lobby)
        return;
    {
        pf::LockGuard loans(m_loanLock);
        Loan& l = m_loans[m.lobby];
        l.type = m.type;
        l.record = m.record;
        l.at = now;
    }
    m_loanAcks.push_back({ m.lobby, rc_crc32(m.record.data(), uint32_t(m.record.size())) });
    ++m_words;
}

void MenuLink::sendLoaner(int64_t now, Send send, void* user)
{
    for (const auto& a : m_loanAcks)
    {
        uint8_t b[relay::Header];
        send(user, b, relay::putLoanerAck(b, 0, a.first, a.second));
        ++m_stats.sent;
    }
    m_loanAcks.clear();
    if (!m_rules || !m_lendDue || now < m_lendNext || m_lendTries >= LendTries)
        return;
    m_lendNext = now + ResendUs;
    ++m_lendTries;
    relay::LoanerMsg m;
    m.lobby = m_lendLobby;
    snprintf(m.type, sizeof(m.type), "%s", m_lendType.c_str());
    m.record = m_lendRecord;
    uint8_t b[relay::MaxFrame];
    if (const int size = relay::putLoaner(b, m))
    {
        send(user, b, size);
        ++m_stats.sent;
    }
}

namespace
{

std::string folded(const std::string& name)
{
    std::string out = name;
    for (char& c : out)
        c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return out;
}

}

void MenuLink::setCarIdentity(const std::vector<uint8_t>& record)
{
    pf::LockGuard guard(m_lock);
    if (record == m_idRecord && (m_idRev || record.empty()))
        return;
    m_idRecord.assign(record.begin(), record.begin() + long(std::min(record.size(), size_t(relay::IdentityPart * relay::IdentityParts))));
    ++m_idRev;
    m_idDue = true;
    m_idTries = 0;
    m_idNext = 0;
}

uint32_t MenuLink::carIdentity(const std::string& name, std::vector<uint8_t>* record)
{
    pf::LockGuard guard(m_lock);
    const auto i = m_idents.find(folded(name));
    if (i == m_idents.end() || !i->second.rev)
        return 0;
    *record = i->second.record;
    return i->second.rev;
}

// Another player's car part, or the server's ack of ours.
void MenuLink::identityFrame(const uint8_t* f, int n)
{
    if (f[0] == relay::CarIdentityAck)
    {
        if (n >= relay::Header && relay::get32(f + 8) == m_idRev)
            m_idDue = false;
        return;
    }
    relay::IdentityMsg m;
    if (!relay::getIdentity(f, n, &m) || !m.name[0] || !m.rev)
        return;
    Identity& id = m_idents[folded(m.name)];
    if (id.vip != m.addr)
        id = Identity();
    id.vip = m.addr;
    if (m.rev != id.rev)
    {
        if (m.rev != id.building)
        {
            id.building = m.rev;
            id.have = 0;
        }
        id.parts[m.part] = m.bytes;
        id.have |= uint8_t(1u << m.part);
        if (id.have == uint8_t((1u << m.parts) - 1))
        {
            std::vector<uint8_t> whole;
            for (int k = 0; k < m.parts; ++k)
                whole.insert(whole.end(), id.parts[k].begin(), id.parts[k].end());
            if (whole.size() != m.total)
                return;
            id.record.swap(whole);
            id.rev = m.rev;
            ++m_words;
        }
    }
    if (m.rev == id.rev)
        m_idAcks.push_back({ m.addr, m.rev });
}

void MenuLink::sendIdentity(int64_t now, Send send, void* user)
{
    for (const auto& a : m_idAcks)
    {
        uint8_t b[relay::Header];
        send(user, b, relay::putIdentityAck(b, 0, a.second, a.first));
        ++m_stats.sent;
    }
    m_idAcks.clear();
    if (!m_menu || !m_idDue || now < m_idNext || m_idTries >= LendTries)
        return;
    m_idNext = now + ResendUs;
    ++m_idTries;
    relay::IdentityMsg m;
    m.rev = m_idRev;
    m.total = uint16_t(m_idRecord.size());
    m.parts = uint8_t(m_idRecord.empty() ? 1 : (m_idRecord.size() + relay::IdentityPart - 1) / relay::IdentityPart);
    for (int k = 0; k < m.parts; ++k)
    {
        const size_t at = size_t(k) * relay::IdentityPart, end = std::min(m_idRecord.size(), at + relay::IdentityPart);
        m.part = uint8_t(k);
        m.bytes.assign(m_idRecord.begin() + long(std::min(at, m_idRecord.size())), m_idRecord.begin() + long(end));
        uint8_t b[relay::MaxFrame];
        if (const int size = relay::putIdentity(b, m))
        {
            send(user, b, size);
            ++m_stats.sent;
        }
    }
}

bool MenuLink::rules()
{
    pf::LockGuard guard(m_lock);
    return m_online && m_rules;
}

bool MenuLink::word(uint32_t lobby, RaceVerdict* out)
{
    pf::LockGuard guard(m_lock);
    if (!m_rules || !lobby)
        return false;
    for (const RaceRow& r : m_races)
        if (r.lobby == lobby && r.ruled)
        {
            *out = r.word;
            return true;
        }
    for (const LobbyRules& l : m_lobbyRules)
        if (l.lobby == lobby && l.ruled)
        {
            *out = l.word;
            return true;
        }
    return false;
}

uint32_t MenuLink::lobbyRules(uint32_t lobby, RaceNumbers* out, bool* own)
{
    pf::LockGuard guard(m_lock);
    for (const LobbyRules& l : m_lobbyRules)
        if (m_rules && lobby && l.lobby == lobby)
        {
            *out = l.numbers;
            *own = l.own;
            return l.serial;
        }
    return 0;
}

bool MenuLink::passesHosting()
{
    pf::LockGuard guard(m_lock);
    return m_online && m_hosts;
}

MenuLink::Stats MenuLink::stats()
{
    pf::LockGuard guard(m_lock);
    return m_stats;
}

}
