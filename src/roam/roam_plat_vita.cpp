// th0mk's roam_plat.h on the Vita. network=vita: free roam, chat and races are roam::VitaNet to our server, one session.
// network=revived: free roam is roam::Net over nfsu2.xyz's switch, and Vita races (chat, race lobbies, rules, the
// option C LAN) VitaNet beside it. The page's parts are none.
// parse_peers and guard are copied from nfsu2-web runtime/roam_bsd.c (9e02302, MIT, LICENSE.nfsu2-web).
#include "game.h"
#include "crib.h"
#include "menuapi_host.h"
#include "net.h"
#include "ruleswire.h"
#include "vitanet.h"
#include "xyzapi.h"
#include "xyzident.h"
#include "racelobby.h"
#include "worldcounts.h"
extern "C" {
#include "roam_plat.h"
}

#include "../ug2/guestmodule.h"
#include "../ug2/online_set.h"
#include "../ug2/online_identity.h"
#include "../ug2/carorder.h"
#include "../ug2/unlimiter.h"

#include <lib/file.h>
#include <lib/heap.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <platform/time.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#else
#include <cstdlib>
#endif

extern "C" void roam_game_event(int ev, int peer, const char* text);
extern "C" void roam_vita_log(const char* fmt, ...);
extern "C" long roam_vita_frame_no(void);
extern "C" int roam_vita_can_host(void);
extern "C" rc_session* roam_game_race_session(void);
extern "C" int roam_vita_races(void);
extern "C" int roam_vita_own(void);
extern "C" const char* language_name(void);

namespace
{

roam::Net* s_net;
roam_plat_stats s_stats;
int s_act;                          // the menu's race lobby action (ROAM_LB_*)
roam::MenuLink::RaceGo s_join;      // the menu's race, until roam_game.c takes it
std::string s_server;
roam::xyz::CountsServer s_counts;
roam::xyz::WorldCounts* s_worldCounts;
std::string s_roomName;             // the menu's world change, until roam_game.c takes it
uint32_t s_roomGen;
roam::VitaNet* s_vnet;              // Vita races: our server

void vitaEvent(void*, int, int, const char* text)
{
    pf::logInfo("vita races: %s", text);
}

// online_server_us: our server for Vita races.
const char* usServer()
{
    return NFSU_DEV_STRING("online_server_us", ug2::online::DefaultUsServer);
}

bool serverAddress(const char* text, win32::net::Address* out)
{
    unsigned a, b, c, d, port = roam::relay::DefaultPort;
    char extra;
    const int got = sscanf(text, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &port, &extra);
    if ((got != 4 && got != 5) || a > 255 || b > 255 || c > 255 || d > 255 || !port || port > 65535)
        return false;
    out->ip = a << 24 | b << 16 | c << 8 | d;
    out->port = uint16_t(port);
    return true;
}

// Our server's key for our name: made once, kept in the cfg.
bool vitaKey(uint8_t seed[32])
{
    if (ug2::identity::parseRaceKey(pf::Config::getString("online_races_key", ""), seed))
        return true;
    ug2::identity::systemRandom(seed, 32);
    pf::Config::set("online_races_key", ug2::identity::raceKeyText(seed).c_str());
    if (!pf::Config::save())
        pf::logError("vita races: the key for our server is not saved in the cfg: another is made next time");
    return true;
}

enum Network { NetworkVita, NetworkRevived, NetworkOff };

int network()
{
    [[maybe_unused]] static const char* const names[] = { "vita", "revived", "off" };
    return NFSU_DEV_CHOICE("network", names, 3, NetworkVita);
}

void event(void*, int ev, int peer, const char* text)
{
    roam_game_event(ev, peer, text);
}

// Our server: races alone beside nfsu2.xyz, or with s as its session free roam too.
bool startVita(rc_session* s)
{
    const bool own = roam_vita_own();
    win32::net::Address server;
    rc_session* race = own ? s : roam_game_race_session();
    if (!race || !serverAddress(usServer(), &server))
        return false;
    roam::VitaNetConfig c;
    c.server = server;
    snprintf(c.name, sizeof(c.name), "%s", s->conf.name);
    snprintf(c.nameBase, sizeof(c.nameBase), "%s", s->conf.name);
    c.autoName = true;
#ifdef NFSU_VERSION
    snprintf(c.version, sizeof(c.version), "%s", NFSU_VERSION);
#endif
    c.session = race;
    c.event = own ? &event : &vitaEvent;
    c.freeRoam = own;
    if (own)
        snprintf(c.room, sizeof(c.room), "%s", roam::menuapi::joinRoom("", roam_plat_now_us()).c_str());
    c.lan = roam::game::lan();
    c.caps = uint8_t(roam::relay::CapServerRace | roam::relay::CapMenu | roam::relay::CapHost | roam::relay::CapRules);
    c.menu = &roam::menuapi::link();
    c.onlineSet = uint8_t(ug2::online::compiled().set);
    c.signs = vitaKey(c.seed);
    roam::rules::Build b;
    b.features = roam::rules::FeatNumbers | roam::rules::FeatCars | roam::rules::FeatGrip | roam::rules::FeatText | roam::rules::FeatLoaner;
    b.set = c.onlineSet;
    b.language = language_name();
    b.version = c.version;
    c.menu->tell(roam::rules::RecBuild, 0, roam::rules::buildBody(b));
    s_vnet = new roam::VitaNet();
    const int r = s_vnet->start(c, win32::net::platformBackend());
    if (r)
    {
        pf::logError("vita races: no link to our server %s (%d)", usServer(), r);
        delete s_vnet;
        s_vnet = nullptr;
        return false;
    }
    if (own)
        pf::logInfo("roam: free roam and races on our server %s as %s", usServer(), c.name);
    else
        pf::logInfo("vita races: our server %s as %s, beside %s's free roam", usServer(), c.name, s_server.c_str());
    return true;
}

roam::State vitaState()
{
    if (!s_vnet)
        return roam::State::Off;
    switch (s_vnet->state())
    {
    case roam::VitaNet::State::Joining: return roam::State::Joining;
    case roam::VitaNet::State::Online: return roam::State::Online;
    case roam::VitaNet::State::Refused: return roam::State::Refused;
    case roam::VitaNet::State::Failed: return roam::State::Failed;
    default: return roam::State::Off;
    }
}

// Free roam's network.
roam::State netState()
{
    return roam_vita_own() ? vitaState() : s_net ? s_net->state() : roam::State::Off;
}

bool netRuns()
{
    return roam_vita_own() ? s_vnet != nullptr : s_net != nullptr;
}

bool vitaOnline()
{
    return s_vnet && s_vnet->state() == roam::VitaNet::State::Online;
}

// "host[:port]" (TLS) or "ws://host:port" (a local test switch).
bool serverOf(const char* text, roam::xyz::LinkConfig* c)
{
    std::string t = text;
    c->secure = true;
    c->port = 443;
    if (t.compare(0, 5, "ws://") == 0)
    {
        c->secure = false;
        c->port = 80;
        t = t.substr(5);
    }
    else if (t.compare(0, 6, "wss://") == 0)
        t = t.substr(6);
    const size_t slash = t.find('/');
    if (slash != std::string::npos)
        t.resize(slash);
    const size_t colon = t.find(':');
    if (colon != std::string::npos)
    {
        const int port = atoi(t.c_str() + colon + 1);
        if (port <= 0 || port > 65535)
            return false;
        c->port = uint16_t(port);
        t.resize(colon);
    }
    if (t.empty())
        return false;
    c->host = t;
    return true;
}

}

extern "C"
{

int roam_plat_test_mode(void)
{
    return 0;
}

int roam_plat_start(const roam_plat_cfg* cfg, rc_session* s)
{
    (void)cfg;
    if (s_net || s_vnet)
        return -1;
    const int network = ::network();
    if (network == NetworkVita)
    {
        s_server = "Vita server";
        if (!roam_vita_own())
        {
            pf::logError("roam: online_server_us \"%s\" is no server, or online_races is off: free roam stays offline", usServer());
            return -1;
        }
        return startVita(s) ? 0 : -1;
    }
    const char* server = NFSU_DEV_STRING("revived_server", "nfsu2.xyz");
    if (network != NetworkRevived)
    {
        pf::logInfo("roam: network is off: free roam stays offline");
        return -1;
    }
    roam::NetConfig c;
    if (!serverOf(server, &c.link))
    {
        pf::logError("roam: revived_server \"%s\" is not host, host:port or ws://host:port", server);
        return -1;
    }
    s_server = c.link.host;
    s_counts.host = c.link.host;
    s_counts.port = c.link.port;
    s_counts.secure = c.link.secure;
    c.link.name = s->conf.name;
    c.link.claim = roam::xyz::claimToken();
    c.link.block = roam::xyz::blocked();
    c.link.bundles = NFSU_DEV_BOOL("free_roam_bundles", true);
#ifdef NFSU_VERSION
    c.link.userAgent = "NFSU2VITA/" NFSU_VERSION;
#endif
    s_counts.userAgent = c.link.userAgent;
    c.external = s;
    c.event = &event;
    c.lan = roam_vita_races() ? nullptr : roam::game::lan();
    c.maxPlayers = NFSU_DEV_INT("free_roam_max_players", 8);
    s_net = new roam::Net();
    const int r = s_net->start(c);
    if (r)
    {
        pf::logError("roam: no network for free roam (%d)", r);
        delete s_net;
        s_net = nullptr;
        return -1;
    }
    if (roam_vita_races())
        startVita(s);
    else
        roam_vita_can_host();
    return 0;
}

int roam_vita_slot_added(uint32_t slot)
{
    static const uint32_t StockUnlockables = 0x837d30;
    if (slot >= uint32_t(ug2::unlimiter::UnlockableSlots) || !ug2::unlimiter::Unlockables[slot])
        return 0;
    uint32_t stock;
    memcpy(&stock, win32::g_guestBase + StockUnlockables + 4 * slot, sizeof(stock));
    return stock == 0;
}

int roam_vita_stand_in(uint32_t type)
{
    return ug2::carorder::standIn(type);
}

void roam_vita_tell_car_identity(const uint8_t* rec, int n)
{
    if (roam_vita_races())
        roam::menuapi::link().setCarIdentity(rec && n > 0 ? std::vector<uint8_t>(rec, rec + n) : std::vector<uint8_t>());
}

uint32_t roam_vita_car_identity(const char* name, uint8_t* rec, int cap, int* n)
{
    *n = 0;
    std::vector<uint8_t> r;
    const uint32_t rev = roam_vita_races() && name && *name ? roam::menuapi::link().carIdentity(name, &r) : 0;
    if (!rev || int(r.size()) > cap)
        return 0;
    memcpy(rec, r.data(), r.size());
    *n = int(r.size());
    return rev;
}

int roam_vita_races(void)
{
    static int on = -1;
    if (on < 0)
    {
        win32::net::Address a;
        on = NFSU_DEV_BOOL("online_races", true) && serverAddress(usServer(), &a);
        roam::menuapi::VitaRaces = on;
        pf::logInfo("vita races: %s", on ? "set up for when online runs (chat, race lobbies, rules on our server)"
                                         : "off");
    }
    return on;
}

// Free roam is on our server too, on the session its races are on.
int roam_vita_own(void)
{
    static int own = -1;
    if (own < 0)
        own = network() == NetworkVita && roam_vita_races();
        roam::menuapi::RoamLobbies = own != 0;  // our server's lobbies in the menu, not nfsu2.xyz's worlds
    return own;
}

// The server's refusal of our join (relay::Reason), 0 while none.
uint8_t roam_vita_refusal(void)
{
    if (roam_vita_own())
        return vitaState() == roam::State::Refused ? s_vnet->refusal() : 0;
    return s_net && s_net->state() == roam::State::Refused ? s_net->refusal() : 0;
}

void roam_vita_join_race(uint32_t host, uint32_t lobby, uint32_t race)
{
    s_join.host = host;
    s_join.lobby = lobby;
    s_join.race = race;
}

void roam_vita_lobby_act(int act)
{
    s_act = act;
}

int roam_vita_race_note(const char* text, int mode)
{
    char name[64];
    int number, of;
    const int code = race_note_code(text, name, sizeof(name), &number, &of);
    return code >= 0 && roam::menuapi::raceNote(roam::menuapi::RaceNote(code), name, number, of, mode, roam_plat_now_us());
}

int roam_vita_race_rating(uint32_t lobby, uint16_t* rating, uint16_t* bits)
{
    roam::MenuLink::RaceRow row;
    if (!roam::menuapi::raceRow(lobby, &row))
        return 0;
    *rating = row.rating;
    *bits = row.bits;
    return 1;
}

int roam_vita_race_said(const char* text, int mode)
{
    return roam::menuapi::raceNote(roam::menuapi::RaceNote::Said, text, 0, 0, mode, roam_plat_now_us());
}

// Kept until the link's words change.
int roam_vita_word(uint32_t lobby, RaceVerdict* out)
{
    static struct { uint32_t lobby; bool known; RaceVerdict word; } kept[24];
    static uint32_t revision, next;
    const uint32_t now = roam::menuapi::link().wordsRevision();
    if (now != revision)
        for (auto& k : kept)
            k.lobby = 0;
    revision = now;
    for (const auto& k : kept)
        if (k.lobby == lobby)
        {
            if (k.known)
                *out = k.word;
            return k.known;
        }
    auto& k = kept[next++ % 24];
    k.lobby = lobby;
    k.known = roam::menuapi::link().word(lobby, &k.word);
    if (k.known)
        *out = k.word;
    return k.known;
}

uint32_t roam_vita_words(void)
{
    return roam::menuapi::link().wordsRevision();
}

// Our server's numbers for a lobby; th0mk's built-in ones on nfsu2.xyz.
uint32_t roam_vita_rules(uint32_t lobby, RaceNumbers* out, int* own)
{
    *own = 0;
    if (!roam_vita_races())
        return 0;
    bool theirs = false;
    const uint32_t serial = roam::menuapi::link().lobbyRules(lobby, out, &theirs);
    *own = theirs;
    return serial;
}

// Our server's records (ruleswire.h), with Vita races on.
void roam_vita_tell_career(const RaceInfoCareer* c)
{
    if (roam_vita_races())
        roam::menuapi::link().tell(roam::rules::RecCareer, 0, roam::rules::careerBody(*c));
}

void roam_vita_tell_car(int slot, const RaceInfoCar* c)
{
    if (roam_vita_races())
        roam::menuapi::link().tell(roam::rules::RecCar, uint8_t(slot), roam::rules::carBody(slot, c ? *c : RaceInfoCar()));
}

void roam_vita_tell_lobby(const RaceInfoLobby* l)
{
    if (roam_vita_races())
        roam::menuapi::link().tell(roam::rules::RecLobby, 0, roam::rules::lobbyBody(l ? *l : RaceInfoLobby()));
}

void roam_vita_tell_result(const RaceInfoResult* r)
{
    if (roam_vita_races())
        roam::menuapi::link().tell(roam::rules::RecResult, 0, roam::rules::resultBody(*r), true);
}

void roam_vita_tell_loaner(uint32_t lobby, const char* type, const uint8_t* rec, int n)
{
    if (!roam_vita_races())
        return;
    roam::menuapi::link().setLoanerCar(lobby, type ? type : "", lobby && rec && n > 0 ? std::vector<uint8_t>(rec, rec + n)
                                                                                      : std::vector<uint8_t>());
}

int roam_vita_loaner(uint32_t lobby, char type[24], uint8_t* rec, int cap)
{
    std::string t;
    std::vector<uint8_t> r;
    if (!roam_vita_races() || !roam::menuapi::link().loanerCar(lobby, &t, &r) || r.empty() || int(r.size()) > cap)
        return 0;
    snprintf(type, 24, "%s", t.c_str());
    memcpy(rec, r.data(), r.size());
    return int(r.size());
}

int roam_vita_race_result(const RaceResultView* v)
{
    return roam::menuapi::raceResult(*v, roam_plat_now_us());
}

int roam_vita_member(uint32_t lobby, uint32_t id)
{
    roam::MenuLink::Member m;
    if (!roam::menuapi::link().member(id, &m, lobby))
        return 0;
    return RACE_LISTED | (m.afar ? RACE_AFAR : 0) | (m.away ? RACE_MENUS : 0);
}

// Host passing: our server's alone (LOBBY ops 6, 7), none on nfsu2.xyz.
int roam_vita_race_host(uint32_t lobby, RaceHost* out)
{
    roam::MenuLink::Hosting h;
    if (!roam_vita_races() || !roam::menuapi::link().hosting(lobby, &h))
        return 0;
    RaceHost& o = *out;
    o = RaceHost();
    o.serial = h.serial;
    o.host = h.host;
    o.offered = h.offered;
    o.nobody = h.nobody;
    o.at = h.at;
    for (uint32_t id : h.in)
        if (o.n < RC_LOBBY_MAX)
            o.ids[o.n++] = id;
    return 1;
}

int roam_vita_passes(void)
{
    return roam_vita_races() && roam::menuapi::link().passesHosting();
}

// server.dll's state, one operator new at its start (0x11651E0 bytes), with room for its CRT's heap header.
const uint32_t ServerStateBytes = 0x011651E0 + 32;
static int s_hostRoom;              // 0 not set aside yet, 1 set aside, -1 no room

// Vita races: our server's LAN lobby (option C), no server.dll. Else the fork's: files present, the state's memory reserved once.
int roam_vita_can_host(void)
{
    if (roam_vita_races())
        return vitaOnline() && (s_vnet->serverCaps() & roam::relay::CapServerRace) != 0;
    static const bool wanted = NFSU_DEV_BOOL("free_roam_hosting", false);
    if (!wanted || !ug2::guestmodule::available())
        return 0;
    static int cfg;                 // 0 not asked yet, 1 there, -1 not
    if (!cfg)
    {
        const win32::File f("server.cfg", win32::GENERIC_READ, 0, win32::OPEN_EXISTING);
        cfg = f.error() == 0 ? 1 : -1;
        pf::logInfo("server.cfg: %s", cfg > 0 ? "in the game folder" : "not in the game folder: no hosting of LAN games "
                    "(put the server.cfg of the PC game next to SPEED2.EXE)");
    }
    if (cfg < 0)
        return 0;
    if (!s_hostRoom)
    {
        s_hostRoom = win32::heap::reserve(ServerStateBytes) ? 1 : -1;
        pf::logInfo("server.dll: %u KB %s for its server state", ServerStateBytes / 1024,
                    s_hostRoom > 0 ? "set aside" : "not available (guest memory too fragmented): this game does not host");
    }
    return s_hostRoom > 0;
}

const char* roam_vita_no_host_why(void)
{
    if (roam_vita_races())
        return "Races need the connection to the Vita race server: try again in a moment";
    if (!NFSU_DEV_BOOL("free_roam_hosting", false))
        return "Hosting races is off in this build: join a race another player hosts";
    if (ug2::guestmodule::available() && s_hostRoom < 0)
        return "Hosting is unavailable until you restart the game (not enough free memory for the LAN server)";
    return "Hosting a race needs server.dll and server.cfg from the PC game (patch 1.2) next to SPEED2.EXE";
}

void roam_vita_host_room_release(void)
{
    if (s_hostRoom > 0 && win32::heap::unreserve())
    {
        s_hostRoom = 0;
        pf::logInfo("server.dll: its %u KB given back until free roam is loaded again", ServerStateBytes / 1024);
    }
}

int roam_vita_heap_cut(uint32_t block, uint32_t size, uint32_t whole)
{
    return win32::heap::size(block) == whole && win32::heap::shrink(block, size);
}

void roam_vita_trip_memory(int on)
{
    win32::heap::holdKept(on != 0);
}

int roam_vita_panel_up(void)
{
    return roam::menuapi::panelUp();
}

int roam_vita_asks(void)
{
    return roam::menuapi::watched(roam_plat_now_us());
}

const char* roam_vita_name(uint32_t id)
{
    static char names[4][RC_NAME_MAX + 1];
    static unsigned next;
    char* name = names[next++ & 3];
    roam::MenuLink::Member m;
    if (roam::menuapi::link().member(id, &m))
    {
        snprintf(name, sizeof(names[0]), "%s", m.name.c_str());
        return name;
    }
    for (const roam::MenuLink::RaceRow& r : roam::menuapi::link().races())
        if (r.host == id)
        {
            snprintf(name, sizeof(names[0]), "%s", r.hostName.c_str());
            return name;
        }
    return nullptr;
}

int roam_vita_net_state(void)
{
    static_assert(int(roam::State::Joining) == roam::crib::NetJoining && int(roam::State::Failed) == roam::crib::NetFailed,
                  "crib.h NetState");
    return int(netState());
}

int roam_vita_net_down(void)
{
    const roam::State st = netState();
    return st == roam::State::Off || st == roam::State::Refused || st == roam::State::Failed;
}

// Our server's LAN lobby with Vita races; th0mk's races: the host's game runs the LAN race.
uint8_t roam_vita_race_mode(uint32_t lobby)
{
    if (!roam_vita_races())
        return roam::relay::RaceHost;
    const uint8_t modes = s_vnet ? s_vnet->lobbyModes(lobby) : 0;
    return modes & roam::relay::CapServerRace ? roam::relay::RaceServer : roam::relay::RaceHost;
}

void roam_plat_stop(uint8_t bye_reason)
{
    (void)bye_reason;
    if (s_vnet)
    {
        s_vnet->stop();
        delete s_vnet;
        s_vnet = nullptr;
    }
    if (!s_net)
        return;
    s_net->stop();
    delete s_net;
    s_net = nullptr;
}

int roam_plat_start2(rc_session*, uint16_t) { return -1; }
void roam_plat_stop2(uint8_t) {}
int roam_plat_own(uint32_t, uint16_t) { return 0; }
int roam_plat_coop(const char*) { return 0; }
uint32_t roam_plat_name2(char out[33]) { out[0] = 0; return 0; }

// Both networks' locks, always in this order; neither thread takes the other's.
void roam_plat_lock(void)
{
    if (s_net)
        s_net->lock();
    if (s_vnet)
        s_vnet->lock();
}

void roam_plat_unlock(void)
{
    if (s_vnet)
        s_vnet->unlock();
    if (s_net)
        s_net->unlock();
}

int64_t roam_plat_now_us(void)
{
    return int64_t(pf::ticksUs());
}

uint32_t roam_plat_random(void)
{
    uint32_t v = 0;
    while (!v)
    {
#ifdef __vita__
        sceKernelGetRandomNumber(&v, sizeof(v));
#else
        arc4random_buf(&v, sizeof(v));
#endif
    }
    return v;
}

uint8_t roam_vita_server_caps(void)
{
    return s_vnet ? s_vnet->serverCaps() : 0;
}

int roam_plat_parse_peers(const char* list, int test_mode, uint16_t defport, uint32_t* ip, uint16_t* port, int max)
{
    int n = 0;
    if (!list)
        return 0;
    const char* p = list;
    while (*p && n < max)
    {
        while (*p == ' ' || *p == '\t' || *p == ',' || *p == ';')
            p++;
        if (!*p)
            break;
        char tok[64];
        int k = 0;
        while (*p && *p != ',' && *p != ';' && *p != ' ' && *p != '\t' && k < 63)
            tok[k++] = *p++;
        tok[k] = 0;
        unsigned a, b, c, d, pt = defport;
        char extra;
        const int got = sscanf(tok, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &pt, &extra);
        if ((got != 4 && got != 5) || a > 255 || b > 255 || c > 255 || d > 255 || pt == 0 || pt > 65535)
            continue;
        if (test_mode && a != 127)
            continue;
        ip[n] = a << 24 | b << 16 | c << 8 | d;
        port[n] = uint16_t(pt);
        n++;
    }
    return n;
}

int roam_bcast_targets(const roam_if*, int, uint32_t*, int) { return 0; }

int roam_plat_guard(int test_mode, uint32_t ip, int is_broadcast)
{
    if (!test_mode)
        return 1;
    return !is_broadcast && (ip >> 24) == 127;
}

void roam_plat_get_stats(roam_plat_stats* out)
{
    *out = s_stats;
}

void roam_plat_notice(const char* name, const char* what)
{
    pf::logInfo("roam: notice: %s%s", name ? name : "", what);
}

int roam_plat_hint(const char*) { return 0; }
// The race lobby's state: the online menu's race panel and lobby label show it, so with the menu on the game's line at
// the top centre (mp_line: waiting for players, n of m, joining, starting) is not drawn (user, 24 Dec).
int roam_plat_lobby(const char*)
{
    static const char* const Modes[] = { "off", "on", "fake" };
    static const int menu = NFSU_DEV_CHOICE("online_menu", Modes, 3, 1);
    return menu != 0;
}
// World 4's rule over the player's own, logged as it changes.
int roam_plat_solid(void)
{
    static int s_ghostOff = -1;
    const int off = roam::menuapi::ghostOff() ? 1 : 0;
    if (off != s_ghostOff && (off || s_ghostOff >= 0))
        roam_vita_log("[roam] f=%ld %s\n", roam_vita_frame_no(),
                      off ? "World 4: solid cars, Ghost mode stays off there" : "out of World 4: the player's own Ghost mode again");
    s_ghostOff = off;
    return roam::menuapi::solid();
}
int roam_plat_hide_events(void) { return roam::menuapi::hideEvents(); }
#ifdef DEV_TOOLS
extern "C" void roam_plat_test_hide_events(int hide) { roam::menuapi::setHideEvents(hide != 0); }
#endif

// carsfx.c: a game file by its Windows path, through the port's file layer.
extern "C" int roam_vita_game_path(const char* win, char* out, size_t outsz)
{
    const std::string path = win32::File::hostPath(win ? win : "");
    const int n = snprintf(out, outsz, "%s", path.c_str());
    return !path.empty() && n > 0 && size_t(n) < outsz;
}
int roam_plat_quickchat(void) { return 0; }
int roam_plat_say_pick(void) { return -1; }
int roam_plat_said(const char*) { return 0; }
int roam_plat_friend(const char*) { return 0; }
int roam_plat_battle(const char*) { return 0; }
int roam_plat_flying(const char*) { return 0; }
void roam_plat_say_marks(const uint32_t*, const float*, int) {}
uint32_t roam_plat_crews(uint32_t crews[RC_CREW_MAX], uint32_t rgb[RC_CREW_MAX]) { (void)crews; (void)rgb; return 0; }

// The menu's world change; free_roam_room's at the start.
uint32_t roam_plat_room(char name[64])
{
#ifdef DEV_TOOLS
    static const uint64_t worldUs = uint64_t(std::max(0, NFSU_DEV_INT("free_roam_test_world_s", 0))) * 1000000u;
    static uint64_t worldAt;
    if (worldUs && pf::ticksUs() - worldAt >= worldUs)
    {
        if (worldAt)
        {
            roam::xyz::changeRoom(s_roomName.empty() ? "World 1" : "");
            pf::logInfo("roam: test: world \"%s\"", s_roomName.c_str());
        }
        worldAt = pf::ticksUs();
    }
#endif
    if (roam_vita_own())                // the lobby our server put us in
        return s_vnet ? s_vnet->roomKey(name) : (name[0] = 0, 0u);
    snprintf(name, 64, "%s", s_roomName.c_str());
    return s_roomGen;
}

uint32_t roam_plat_name(char out[33])
{
    out[0] = 0;
    return 0;
}

int roam_plat_lobby_act(uint32_t* host, uint32_t* lobby, uint32_t* race)
{
    if (s_act)
    {
        const int act = s_act;
        s_act = ROAM_LB_NONE;
        *host = *lobby = *race = 0;
        return act;
    }
    if (!s_join.lobby)
        return ROAM_LB_NONE;
    *host = s_join.host;
    *lobby = s_join.lobby;
    *race = s_join.race;
    s_join = roam::MenuLink::RaceGo();
    return ROAM_LB_JOIN;
}

int roam_vita_policy(void)
{
    return 0;
}

const char* roam_ip_str(uint32_t ip, char* buf)
{
    snprintf(buf, 16, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff);
    return buf;
}

}

namespace roam { namespace xyz
{

Status status()
{
    Status st;
    st.server = s_server;
    if (roam_vita_own())
    {
        st.state = int(netState());
        st.phase = netState() == roam::State::Online ? Phase::Online : netState() == roam::State::Joining ? Phase::Connecting
                                                                                                           : Phase::Off;
        st.vip = s_vnet ? s_vnet->vip() : 0;
        return st;
    }
    if (!s_net)
        return st;
    const Link::Status l = s_net->linkStatus();
    st.phase = l.phase;
    st.state = int(s_net->state());
    st.vip = l.vip;
    st.players = l.players;
    st.rttMs = l.rttMs;
    st.queuePos = l.queuePos;
    st.queueOf = l.queueOf;
    st.closeCode = l.closeCode;
    st.removal = l.removal;
    st.failures = l.failures;
    st.connections = l.connections;
    return st;
}

uint32_t hubLobbies(std::vector<OpenRace>* out)
{
    out->clear();
    if (!s_net)
        return 0;
    s_net->lock();
    uint32_t gen = 0;
    if (const rc_session* s = s_net->session())
    {
        gen = s->lobbies_gen;
        for (int i = 0; i < s->lobbies_n && i < RC_LOBBIES_MAX; ++i)
        {
            const auto& e = s->lobbies_e[i];
            OpenRace r;
            r.fromHub = true;
            r.race = e.race;
            r.x = e.x;
            r.y = e.y;
            r.players = e.n;
            r.max = e.max;
            r.state = e.state;
            r.staged = (e.flags & RC_LOBBIES_STAGED) != 0;
            r.mate = (e.flags & RC_LOBBIES_MATE) != 0;
            r.hostStage = e.hstage;
            out->push_back(r);
        }
    }
    s_net->unlock();
    return gen;
}

bool askHubLobbies(int most)
{
    if (!s_net)
        return false;
    s_net->lock();
    rc_session* s = s_net->session();
    const bool asked = s && rc_ask_map(s, roam_plat_now_us(), most);
    s_net->unlock();
    return asked;
}

std::vector<OpenRace> adverts()
{
    std::vector<OpenRace> out;
    RoamAdvert a[24];
    const int n = roam_game_adverts(a, 24);
    for (int i = 0; i < n; ++i)
    {
        OpenRace r;
        r.lobby = a[i].lobby;
        r.host = a[i].host;
        r.race = a[i].race;
        r.x = a[i].x;
        r.y = a[i].y;
        r.players = a[i].n;
        r.max = a[i].max;
        r.state = a[i].state;
        r.priv = a[i].priv != 0;
        r.mate = a[i].mate != 0;
        r.career = a[i].career != 0;
        r.staged = a[i].staged != 0;
        r.past = a[i].past != 0;
        r.hostStage = a[i].hstage;
        r.heardUs = a[i].heardUs;
        out.push_back(r);
    }
    return out;
}

void sendControl(const std::string& json)
{
    if (s_net)
        s_net->sendControl(json);
}

std::vector<std::string> takeControl()
{
    return s_net ? s_net->takeControl() : std::vector<std::string>();
}

bool canHost()
{
    return roam_vita_can_host() != 0;
}

bool requestJoin(uint32_t race, float x, float y, uint32_t lobby)
{
    return netRuns() && (lobby ? roam_game_join_lobby(lobby) : roam_game_join(race, x, y));
}

JoinState joinState()
{
    static_assert(int(JoinState::Failed) == ROAM_JOIN_FAILED && int(JoinState::Travelling) == ROAM_JOIN_TRAVELLING, "xyzseen.h");
    const char* why;
    return netRuns() ? JoinState(roam_game_join_state(&why)) : JoinState::Idle;
}

const char* joinReason()
{
    const char* why = "";
    if (netRuns())
        roam_game_join_state(&why);
    return why;
}

void leaveLobby()
{
    if (netRuns())
        roam_game_join_leave();
}

uint32_t changeRoom(const std::string& name)
{
    s_roomName = name;
    s_roomGen = s_roomGen + 1 ? s_roomGen + 1 : 1;
    return s_roomGen;
}

uint32_t roomTaken()
{
    return roam_game_room_taken();
}

RoomHold roomHold()
{
    static_assert(int(RoomHold::Lobby) == ROAM_ROOM_LOBBY && int(RoomHold::Outrun) == ROAM_ROOM_OUTRUN, "xyzseen.h");
    return RoomHold(roam_game_room_hold());
}

bool askWorldCounts(const std::vector<uint32_t>& rooms)
{
    if (!s_net || s_net->linkStatus().phase != Phase::Online)
        return false;
    if (!s_worldCounts)
        s_worldCounts = new WorldCounts();
    return s_worldCounts->ask(s_counts, rooms);
}

uint32_t worldCounts(std::vector<uint32_t>* rooms, std::vector<int>* counts)
{
    if (!s_worldCounts)
    {
        rooms->clear();
        counts->clear();
        return 0;
    }
    return s_worldCounts->last(rooms, counts);
}

}}
