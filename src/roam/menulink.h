#ifndef ROAM_MENULINK_H_
#define ROAM_MENULINK_H_

// The online menu's side of the relay: requests, chat, lists, kept over reconnects. The network thread feeds it, the
// game thread asks it.

#include "menuapi.h"
#include "relay.h"
#include "racerules.h"

#include <platform/sync.h>

#include <atomic>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace roam
{

class MenuLink
{
public:
    typedef void (*Send)(void* user, uint8_t* frame, int size);     // puts the token at [4..7]

    // An advertised race of any lobby, as the server lists it.
    struct RaceRow
    {
        uint32_t    lobby = 0, race = 0, host = 0;
        int16_t     x = 0, y = 0;
        uint16_t    bits = 0;           // the advert's t_ms: counts, stage
        uint16_t    rating = 0;         // the race's (carrule.h CAR_WIRE_*); 0 not known
        uint8_t     players = 0, max = 0;
        bool        own = false;        // of our lobby
        bool        ownPrivate = false; // and it is private
        std::string hostName, room;
        bool        ruled = false;      // the server's word on it for us
        RaceVerdict word = {};
    };
    struct Member
    {
        uint32_t    id = 0;             // core id
        bool        afar = false;       // joined through the menu
        bool        away = false;       // out of free roam
        std::string name;
    };
    // Who hosts a race lobby, as the server last said.
    struct Hosting
    {
        uint32_t    serial = 0;         // goes up with each new host
        uint32_t    host = 0, offered = 0;  // core ids
        bool        nobody = false;     // nobody can take over from the host
        std::vector<uint32_t> in;       // its players, the host first
        int64_t     at = 0;
    };
    // A reserved place in another lobby.
    struct Place
    {
        uint32_t    id = 0;
        std::string key;
        uint8_t     why = 0;                // a server's move: relay::MoveWhy
    };
    struct RaceGo
    {
        uint32_t    lobby = 0, host = 0, race = 0;
    };
    struct Stats
    {
        uint32_t    chatRows = 0, chatRepeats = 0, raceLists = 0, sent = 0, received = 0;
        uint32_t    infoSent = 0, infoBytes = 0, ruleFrames = 0;
    };

    explicit MenuLink(uint32_t seed);

    // The network thread.
    void welcome(const relay::WelcomeMsg& w, bool caps, int64_t now);
    void offline();
    // True: a menu frame, taken.
    bool receive(const uint8_t* frame, int size, int64_t now);
    void tick(int64_t now, Send send, void* user);
    void ping(int ms);

    // The game thread.
    menuapi::Revisions revisions();
    void fill(menuapi::Status* s, int64_t now);
    std::vector<RaceRow> races();
    std::vector<menuapi::Message> messages(menuapi::Scope scope);
    std::vector<menuapi::Lobby> lobbies();
    menuapi::Ticket ticket();                   // one of our own, Pending
    void setResult(menuapi::Ticket t, menuapi::Result r);
    menuapi::Result result(menuapi::Ticket t);
    menuapi::Ticket list(int64_t now);
    menuapi::Ticket find(const std::string& name, int64_t now);
    bool found(menuapi::Ticket t, menuapi::Lobby* out);
    menuapi::Ticket reserve(const std::string& name, int64_t now);
    menuapi::Ticket create(const std::string& name, bool isPublic, const std::string& region, int64_t now);
    bool reserved(menuapi::Ticket t, Place* out);
    menuapi::Ticket joinRace(uint32_t lobby, int64_t now);
    bool raceGo(menuapi::Ticket t, RaceGo* out);
    menuapi::Ticket chat(menuapi::Scope scope, const std::string& text, int64_t now);
    // The race lobby whose event chat is ours; 0: none, and its messages go.
    void eventLobby(uint32_t lobby, int64_t now);
    // A server's move, once, while it still repeats it.
    bool takeMove(Place* out, int64_t now);
    // The lobby the next welcome should be of; another one counts as a move.
    void expect(const std::string& key);
    std::string key();
    bool serverMenu();
    // The last welcome's server has the menu.
    bool lastMenu();
    int64_t lastOnline();
    void statusChanged();
    bool member(uint32_t id, Member* out, uint32_t lobby = 0);
    // False: the server has not said lately, or passes no hosting on.
    bool hosting(uint32_t lobby, Hosting* out);
    bool passesHosting();
    // A record of ours (ruleswire.h), sent when it changes.
    void tell(uint8_t type, uint8_t index, const std::vector<uint8_t>& body, bool once = false);
    // The server decides.
    bool rules();
    // Its last word on a lobby; false: none.
    bool word(uint32_t lobby, RaceVerdict* out);
    // A lobby's numbers and their serial; 0: not said.
    uint32_t lobbyRules(uint32_t lobby, RaceNumbers* out, bool* own);
    // Changes whenever either may have.
    uint32_t wordsRevision() const { return m_words.load(); }
    // Hosting: our car for loaners, sent until taken.
    void setLoanerCar(uint32_t lobby, const std::string& type, const std::vector<uint8_t>& record);
    // A guest: its host's car for that lobby.
    bool loanerCar(uint32_t lobby, std::string* type, std::vector<uint8_t>* record) const;
    // Our real car for the other Vita players, sent until taken; empty: none (a stock car).
    void setCarIdentity(const std::vector<uint8_t>& record);
    // A Vita player's real car by name, its revision; 0 none.
    uint32_t carIdentity(const std::string& name, std::vector<uint8_t>* record);
    Stats stats();

private:
    enum class Kind : uint8_t { Own, List, Find, Reserve, Create, Race, Chat };
    struct Request
    {
        Kind               kind = Kind::Own;
        menuapi::Result    result = menuapi::Result::Pending;
        int64_t            next = 0, until = 0;
        std::vector<uint8_t> frame;
        int                page = 0, pages = 1;
        std::vector<menuapi::Lobby> rows;
        Place              place;
        RaceGo             go;
        menuapi::Scope     scope = menuapi::Scope::Lobby;
    };

    menuapi::Ticket add(Kind kind, int64_t now, int64_t wait, Request** out);
    void seal(Request& r, relay::FrameWriter& w, const uint8_t* bytes);
    void finish(menuapi::Ticket t, Request& r, menuapi::Result result);
    void listPage(menuapi::Ticket t, Request& r);
    void chatDelivery(menuapi::Ticket t, menuapi::Delivery d);
    void chatRow(const uint8_t* f, int n, int64_t now);
    void raceList(const uint8_t* f, int n);
    void raceRules(const uint8_t* f, int n);
    void sendInfo(int64_t now, Send send, void* user);
    void sendLoaner(int64_t now, Send send, void* user);
    void loanerFrame(const uint8_t* f, int n, int64_t now);
    void identityFrame(const uint8_t* f, int n);
    void sendIdentity(int64_t now, Send send, void* user);
    void keep(std::deque<menuapi::Message>& log);
    void dropSent(std::deque<menuapi::Message>& log);

    pf::Mutex          m_lock;
    uint32_t           m_next;
    std::map<menuapi::Ticket, Request> m_requests;
    menuapi::Revisions m_rev;
    bool               m_online = false, m_menu = false, m_lastMenu = false, m_synced = false, m_hosts = false;
    std::string        m_key, m_expect, m_name, m_region;
    int                m_players = 0, m_capacity = 0, m_ping = -1;
    uint32_t           m_moves = 0;
    int64_t            m_lastOnline = 0, m_chatFree = 0, m_nextSync = 0;
    std::vector<menuapi::Lobby> m_lobbies;
    std::vector<RaceRow> m_races;
    uint32_t           m_raceVersion = 0;
    uint32_t           m_raceAck = 0;
    std::map<int, std::vector<RaceRow>> m_racePart;
    std::deque<menuapi::Message> m_chat[relay::ChatScopes];
    uint32_t           m_epoch[relay::ChatScopes] = {}, m_have[relay::ChatScopes] = {};
    uint32_t           m_event = 0;         // the race lobby of the event chat
    bool               m_eventOn = false;   // the server has us in it
    Place              m_move;
    uint32_t           m_moveSeen = 0;
    int64_t            m_moveHeard = 0;
    std::string        m_whyKey;            // the last move's lobby, and why
    uint8_t            m_whyOf = 0, m_movedWhy = 0;
    struct Members
    {
        int64_t             at = 0;
        std::vector<Member> who;
        Hosting             hosting;
    };
    std::map<uint32_t, Members> m_members;     // by race lobby
    int64_t            m_now = 0;
    std::deque<uint32_t> m_memberOrder;
    struct Told
    {
        std::vector<uint8_t> body;
        uint32_t             version = 0;
        bool                 once = false;
    };
    std::map<uint16_t, Told> m_told;            // by type and index
    uint32_t           m_toldVersion = 0, m_toldAck = 0;
    int64_t            m_nextTell = 0, m_lastTell = 0;
    struct LobbyRules
    {
        uint32_t    lobby = 0, serial = 0;
        bool        ruled = false, own = false;
        RaceVerdict word = {};
        RaceNumbers numbers = {};
    };
    std::deque<LobbyRules> m_lobbyRules;        // the last ones
    uint32_t           m_ruleSerial = 0, m_ruleVersion = 0, m_ruleAck = 0;
    bool               m_rules = false;
    std::atomic<uint32_t> m_words{1};
    Stats              m_stats;
    struct Loan
    {
        std::string          type;
        std::vector<uint8_t> record;
        int64_t              at = 0;
    };
    mutable pf::Mutex  m_loanLock;
    std::map<uint32_t, Loan> m_loans;           // received, by race lobby
    std::vector<std::pair<uint32_t, uint32_t>> m_loanAcks;  // lobby, CRC
    uint32_t           m_lendLobby = 0, m_lendCrc = 0;
    std::string        m_lendType;
    std::vector<uint8_t> m_lendRecord;
    bool               m_lendDue = false;
    int                m_lendTries = 0;            // unanswered: a server before loaners
    int64_t            m_lendNext = 0;
    struct Identity
    {
        uint32_t             vip = 0, rev = 0, building = 0;
        uint8_t              have = 0;      // parts of building received
        std::vector<uint8_t> record, parts[relay::IdentityParts];
    };
    std::map<std::string, Identity> m_idents;   // by folded name
    std::vector<std::pair<uint32_t, uint32_t>> m_idAcks;   // vip, revision
    std::vector<uint8_t> m_idRecord;
    uint32_t           m_idRev = 0;
    bool               m_idDue = false;
    int                m_idTries = 0;
    int64_t            m_idNext = 0;
};

}

#endif
