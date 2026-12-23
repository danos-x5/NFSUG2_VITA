#ifndef ROAM_MENUAPI_H_
#define ROAM_MENUAPI_H_

// The online menu's view of the network: what it shows and asks for. Game thread only; nothing here blocks.

#include <cstdint>
#include <string>
#include <vector>

namespace roam { namespace menuapi {

// Vita races (online_races): chat, race lobbies and the car switcher on our server; the platform sets it.
inline bool VitaRaces = false;
// Player chat: Vita players' on our server; none on nfsu2.xyz alone (typed text reaches friends only).
#ifdef NFSU_PLAYER_CHAT
const bool PlayerChat = NFSU_PLAYER_CHAT != 0;
#else
inline const bool& PlayerChat = VitaRaces;
#endif
// Free roam lobbies and moves: our server's (network=vita, the platform sets it); dormant on nfsu2.xyz (its worlds).
#ifndef NFSU_ROAM_LOBBIES
#define NFSU_ROAM_LOBBIES 0
#endif
inline bool RoamLobbies = NFSU_ROAM_LOBBIES != 0;
// The car switcher and its messages: with Vita races.
#ifdef NFSU_CAR_SWITCH
const bool CarSwitch = NFSU_CAR_SWITCH != 0;
#else
inline const bool& CarSwitch = VitaRaces;
#endif
// Dormant (user, 24 Dec): Settings' Ghost or Solid for other players' cars; free_roam_cars decides.
#ifndef NFSU_GHOST_CHOICE
#define NFSU_GHOST_CHOICE 0
#endif
const bool GhostChoice = NFSU_GHOST_CHOICE != 0;
// Dormant: the chats All and Global.
#ifndef NFSU_ALL_CHATS
#define NFSU_ALL_CHATS 0
#endif
const bool AllChats = NFSU_ALL_CHATS != 0;
// Dormant: lobbies of the players' own, made or found by name.
#ifndef NFSU_OWN_LOBBIES
#define NFSU_OWN_LOBBIES 0
#endif
const bool OwnLobbies = NFSU_OWN_LOBBIES != 0;

enum class Scope : uint8_t { Lobby, Global, Event };    // Event: raceLobby()'s players, while Waiting or Starting
enum class RaceKind : uint8_t { Circuit, Sprint, StreetX, Drag, Drift, Url };
enum class Result : uint8_t { Pending, Ok, Full, Gone, Taken, BadName, Limited, NotAllowed, NoConnection, Busy, Started, Refused, Failed };

// Why the server moved us: our lobby was full, small, or made smaller.
enum class MoveWhy : uint8_t { Full, Merge, Shrink };

struct Status
{
    bool        online = false;
    bool        freeRoam = false;       // driving in online free roam: the menu may show
    bool        racing = false;         // in a race or on its trip: no chat shows
    bool        canSwitch = false;      // no race lobby, card or trip
    bool        canHost = false;        // this game may host a race
    std::string lobby;
    std::string region;
    uint32_t    moves = 0;              // times we were put in another lobby, named by lobby
    MoveWhy     moved = MoveWhy::Full;  // the last of them
    int         players = 0, capacity = 0, shownCars = 0;
    int         pingMs = -1;            // -1 unknown
    int         chatWaitSeconds = 0;    // until the next message is allowed
    int         ghostOffWorld = 0;      // World n we drive in, where Ghost mode stays off; 0 none
};

// The best of our cars for a race: Weak much weaker than its host's, Strong none of them may join (Race::cap: nor we).
enum class CarFit : uint8_t { Fits, Weak, Strong };

// Why it can not be joined; Said: the server's words.
enum class Why : uint8_t { None, Power, Stage, StageAny, Kind, NotAllowed, Said, Full };

// A race for the player, best match first; ones with Strong can not be joined.
struct Race
{
    uint32_t    lobbyId = 0;
    uint32_t    raceHash = 0;
    RaceKind    kind = RaceKind::Circuit;
    uint32_t    reward = 0;             // the bank reward of the event
    int         stage = 0;              // the career stage, 1 to 5; 0 none
    std::string host, lobby;
    int         players = 0, max = 0;
    bool        ownLobby = false;
    CarFit      fit = CarFit::Fits;
    int         rating = 0, mine = 0;   // its host's car's, and ours (Strong: our least); 0 unknown
    int         cap = 0;                // Strong: its host's career race, for this stage and below; 0: the cars
    Why         why = Why::None;        // Strong; Stage, StageAny: cap
    std::string said;                   // Why::Said
    bool        notify = true;          // the icon and the Enter box may show it
    uint32_t    priority = 0;           // among those, the least first
    bool        loaner = false;         // joined in the host's car: none of ours may race it
};

struct Lobby
{
    std::string name, region;
    int         players = 0, capacity = 0;
    bool        isPublic = true, current = false;
};

enum class Delivery : uint8_t { Sending, Sent, Refused };

struct Message
{
    uint32_t    id = 0;                 // ours, stable while kept
    Scope       scope = Scope::Lobby;
    std::string name, text;             // UTF-8
    bool        mine = false;
    Delivery    delivery = Delivery::Sent;
    int64_t     atUs = 0;               // when we got it, pf time
};

enum class RaceState : uint8_t { None, Asking, Waiting, Starting, Choosing };  // Choosing: our car, before our race opens

// Who can join, for its host; None: not its choice.
enum class Who : uint8_t { None, Similar, Everyone };

// Whether a win counts in the career, or why not; No: no reason known.
enum class Counts : uint8_t { Unknown, Yes, Won, Later, Sponsor, Contract, MoreWins, Suv, Story, No };

struct RaceFacts
{
    Counts      counts = Counts::Unknown;
    int         fee = 0;                // quitting the race once it runs; 0 none or unknown
    bool        even = false;           // the engines are evened out
    bool        outpaced = false;       // a career lobby: our car is usually slower than the others
    bool operator==(const RaceFacts& o) const
    {
        return counts == o.counts && fee == o.fee && even == o.even && outpaced == o.outpaced;
    }
};

// The race lobby the player is in; lobbyId 0: none.
struct RaceLobby
{
    uint32_t    lobbyId = 0;
    uint32_t    raceHash = 0;
    RaceKind    kind = RaceKind::Circuit;
    RaceState   state = RaceState::None;
    int         players = 0, max = 0;
    std::string host;
    bool        mine = false;           // the player hosts it
    bool        canStart = false;       // startRace(solo) works now
    bool        solo = false;           // the host is alone: it starts the career's own race
    std::string car;                    // the race's car, the driven one at first; "" nothing to show
    int         cars = 0;               // how many of ours can race here
    int         rating = 0, of = 0;     // the car's, and its host's car's where that is not it; 0 unknown
    bool        weak = false;           // the car is much weaker than the host's
    int         strong = 0;             // the driven car's rating, too powerful here; 0: it is not
    Who         who = Who::None;
    int         whoStage = 0;           // who: in place of similar cars, this stage and below
    int         startsIn = 0;           // Starting: seconds left, 1 the last
    int         awayIn = 0;             // ours, and we seem away: seconds until another player hosts it; 0: no
    uint32_t    reward = 0;             // the bank reward; 0 unknown
    int         stage = 0;              // the career stage, 1 to 5; 0 none
    int         laps = 0, heats = 1;    // as the LAN race takes them, of each heat; 0: none
    std::string track;                  // the first heat's name in the game's language; "" unknown
    std::string loaner;                 // the host's car lent to us; "" none
    RaceFacts   facts;
    bool operator==(const RaceLobby& o) const
    {
        return facts == o.facts && lobbyId == o.lobbyId && raceHash == o.raceHash && kind == o.kind && state == o.state && players == o.players
            && max == o.max && host == o.host && mine == o.mine && canStart == o.canStart && solo == o.solo && car == o.car && cars == o.cars && rating == o.rating && of == o.of && weak == o.weak && strong == o.strong && who == o.who && whoStage == o.whoStage && startsIn == o.startsIn && awayIn == o.awayIn && reward == o.reward && stage == o.stage && laps == o.laps
            && heats == o.heats && track == o.track && loaner == o.loaner;
    }
};

// Why a start was called off, or a race lobby was left or refused.
enum class RaceNote : uint8_t
{
    LeftAlone, CalledOff, HostAway, HostGone, Full, Out, NotTaken, Left, Nobody, Away, TooOld,
    NotStarted, OwnFirst, NoCar, Replaced, NewHost, YouHost, Power, Stage,
    StageAny, Kind, NotAllowed, Said, Started, Friends, Loaner, NoLoaner, Count
};

struct RaceNotice
{
    uint32_t    id = 0;                 // goes up with each
    RaceNote    note = RaceNote::Count;
    std::string name;                   // CalledOff, HostAway: the host; Replaced, NewHost: the new one; Said: the text; Loaner, NoLoaner: the car
    bool        ofRace = false;         // kind is its race's
    RaceKind    kind = RaceKind::Circuit;
    int         number = 0;             // Nobody: minutes; Power: our car's rating; Stage, StageAny: the race's
    int         of = 0;                 // Power: the host's
};

// How a race ended: Cut without a result, Off before it came.
enum class RaceEnd : uint8_t { None, Place, Unfinished, Cut, Quit, Off };
enum class RaceOff : uint8_t { None, Host, Others, Lost, Server, Nobody };
enum class RaceCareer : uint8_t { None, Took, Waits, Refused, OnlyWin };

// What the last race came to; id 0: none yet.
struct RaceResult
{
    uint32_t    id = 0;                 // goes up with each
    RaceKind    kind = RaceKind::Circuit;
    RaceEnd     end = RaceEnd::None;
    RaceOff     off = RaceOff::None;
    int         place = 0;              // Place: 1 up
    int         points = 0;             // of a race of heats; 0 none
    bool        alone = false;          // all others quit
    int         prize = 0, fee = 0;     // paid into and out of the bank
    RaceCareer  career = RaceCareer::None;
    int         engine = 0;             // per cent our engine was evened out by
    std::vector<int> heats;             // our place in each raced, 0 not finished
    std::string winner;                 // another player; "" unknown
    std::string who;                    // RaceOff::Host: the host
};

// A player of a lobby on the race panel.
struct PanelPlayer
{
    std::string name;                   // "" unclaimed
    std::string car;                    // "" not known
    bool        host = false;
    bool        back = false;           // on its way back to free roam
    bool        star = false;           // a win counts in its career
    bool operator==(const PanelPlayer& o) const { return name == o.name && car == o.car && host == o.host && back == o.back && star == o.star; }
};

// The rules line's parts; no advert of ours says them yet.
enum PanelRule : uint8_t { RuleGhost = 1, RuleWalls = 2, RuleAi = 4, RuleTraffic = 8 };

// A lobby at the start the car is at.
struct PanelLobby
{
    uint32_t    lobbyId = 0, raceHash = 0;
    RaceKind    kind = RaceKind::Circuit;
    int         players = 0, max = 0;
    int         stage = 0, laps = 0, heats = 1;     // 0: none
    std::string track;                  // the first heat's; "" unknown
    bool        counts = false;         // a win counts in our career
    uint8_t     rules = 0;              // PanelRule bits
    float       vs = 0;                 // the fastest other car over ours, as the race evens them; 0 unknown
    std::vector<PanelPlayer> people;    // the host first
    float       x = 0, y = 0;           // its start
    bool operator==(const PanelLobby& o) const
    {
        return x == o.x && y == o.y && lobbyId == o.lobbyId && raceHash == o.raceHash && kind == o.kind && players == o.players && max == o.max && stage == o.stage
            && laps == o.laps && heats == o.heats && track == o.track && counts == o.counts && rules == o.rules
            && int(vs * 100 + 0.5f) == int(o.vs * 100 + 0.5f) && people == o.people;
    }
};

// The race panel: the lobbies at the start, career ones first; none: no panel.
struct RacePanel
{
    std::vector<PanelLobby> lobbies;
    size_t      page = 0;               // the one shown
    bool operator==(const RacePanel& o) const { return page == o.page && lobbies == o.lobbies; }
};

// Goes up with every change of that part; the menu redraws on it.
struct Revisions
{
    uint32_t status = 0, races = 0, lobbies = 0, chat = 0;
    uint32_t panel = 0;                 // racePanel()
    uint32_t raceLobby = 0;             // raceLobby(), raceNotices(), raceResult() and raceFee()
    uint32_t worlds = 0;                // worlds() and worldMove()
};

// A free roam world: the main one, World 1 to 4, or the player's own by name.
struct World
{
    std::string name;                   // "" the main world
    int         number = 0;             // 1 to 4: World n
    int         players = -1;           // in free roam there; -1 unknown
    bool        current = false;
    bool        noGhost = false;        // th0mk: Ghost mode off for everyone there
};

// What holds a world change: it waits until that is over.
enum class WorldWait : uint8_t { None, Race, Outrun, Lobby };

// The last world change asked for; id 0 none.
struct WorldMove
{
    uint32_t    id = 0;
    std::string name;
    WorldWait   wait = WorldWait::None;
    bool        done = false;           // the game is in it
};

Revisions revisions();
Status status();
std::vector<Race> races();
void dismissRace(uint32_t lobbyId);             // its event page's No
std::vector<Message> messages(Scope scope);     // oldest first
std::vector<Lobby> lobbies();                   // public ones, as last answered

RaceLobby raceLobby();
std::vector<RaceNotice> raceNotices();          // the last ones, the oldest first
RaceResult raceResult();
int raceFee();                                  // on a race's pause menu: what quitting costs now; 0 none

// The host starts its race early (solo: as RaceLobby::solo, the career's) or closes it; a guest leaves. False: not possible now.
bool startRace(bool solo);
bool leaveRace();
bool nextCar();                                 // the next of our cars for this race, while it waits or we choose
bool openRace();                                // Choosing: with that car
bool nextWho();                                 // the host: who can join

// Requests answer through result(); a ticket is never 0.
typedef uint32_t Ticket;
Ticket refreshLobbies();
Ticket findLobby(const std::string& name);      // exact name, private ones too
bool foundLobby(Ticket ticket, Lobby* out);
Ticket switchLobby(const std::string& name);
Ticket createLobby(const std::string& name, bool isPublic, const std::string& region);
Ticket joinRace(uint32_t lobbyId);              // the event page's Yes
Ticket sendChat(Scope scope, const std::string& text);
Result result(Ticket ticket);
// Result::Refused: the host's reason; empty when none.
std::string reason(Ticket ticket);
// While the menu shows: asks the hub for lobbies.
void askRaces();

RacePanel racePanel();
bool nextPanelLobby();                          // false: one lobby or none
Ticket joinPanelLobby(uint32_t lobbyId);        // at the start, that lobby
bool hostHere(bool friendsOnly);                // a new lobby here; false: not possible now
void panelShown(bool shown);                    // the menu draws it: the game's prompt goes

const int LobbyNameMax = 24;                    // characters
const int ChatMax = 120;                        // characters
const int ChatMaxBytes = 360;

// The regions a lobby can have.
const char* const Regions[] = { "US" };
const int RegionCount = 1;

// Main, World 1-4, then the player's own current world.
std::vector<World> worlds();
// Asks nfsu2.xyz how many play in each world.
void askWorlds();
// Changes world by typed name; saved to free_roam_room.
Result changeWorld(const std::string& typed);
WorldMove worldMove();
const int WorldNameMax = 32;                    // characters
const int WorldNameBytes = 63;

// Ghost or solid cars, at once.
void setSolid(bool solid);
// No dots on the world map, from its next opening.
void setHideEvents(bool hide);

}}

#endif
