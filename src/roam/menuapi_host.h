#ifndef ROAM_MENUAPI_HOST_H_
#define ROAM_MENUAPI_HOST_H_

// menuapi's other side: what it needs of the game, and what the game and the network take from it.

#include "menulink.h"
#include "raceinfo.h"
#include "racepanel.h"

namespace roam { namespace menuapi
{

enum GameState : uint32_t
{
    GameFreeRoam = 1,       // driving in free roam, this trip online
    GameRacing   = 2,       // in a race or on its trip
    GameIdle     = 4,       // no race lobby, card or trip
    GameCanJoin  = 8,       // a race lobby may be joined
};

enum class NetState { Off, Joining, Online, Refused, Failed };

enum class RaceAct { Start, Leave, Solo, Car, Open, Who, Here };

struct Host
{
    uint32_t (*state)();                                    // GameState
    NetState (*net)();
    bool (*refusedFull)();                                  // the refusal was a full or gone lobby
    void (*restart)();                                      // stops the network and starts it again
    int (*shownCars)();
    // False: none for this player. counts: a win does.
    bool (*race)(const MenuLink::RaceRow& row, Race* out, bool* counts, bool* side);
    void (*joinRace)(uint32_t host, uint32_t lobby, uint32_t race);     // a JOIN from afar, once
    bool (*raceLobby)(RaceLobby* out);                                  // false: in none
    void (*raceAct)(RaceAct act);                                       // in the game's next frame
    int (*raceFee)();
    bool (*travel)(float x, float y);                                   // the player's car to there, at once
    bool (*place)(float* x, float* y);                                  // where the player's car is
    const char* (*name)(uint32_t id);                                   // a linked player's; null not known
    bool (*racePanel)(RacePanelView* out);                              // false: no lobby at the start
};

void attach(const Host* host);
MenuLink& link();
// Each frame, the game thread: switches and race joins under way.
void frame(int64_t now);
// The JOIN's room text at a network start: a reserved place, the lobby left a moment ago, or the configured one.
std::string joinRoom(const char* configured, int64_t now);
// mode: the network race's, -1 none. False: no menu reads it.
bool raceNote(RaceNote note, const char* name, int number, int of, int mode, int64_t now);
// False: no menu reads it.
bool raceResult(const RaceResultView& v, int64_t now);
RaceFacts raceFacts(const RaceFactsView& v);
// Our dormant server's listed race, or the one joined.
bool raceRow(uint32_t lobby, MenuLink::RaceRow* out);
// Joining from the menu: this near the start (MP_JOIN_M).
const float JoinM = 15;
// A menu reads.
bool watched(int64_t now);
// The kind of a network race's mode.
RaceKind raceKind(int mode);
// Solid cars now (roam_plat_solid); always 1 in World 4.
int solid();
// free_roam_cars: 0 ghost, 1 solid, 2 ghost_all.
int carsSetting();
// In World 4, where Ghost mode stays off.
bool ghostOff();
// The menu's setting; false without a menu.
bool hideEvents();
// The menu draws the race panel.
bool panelUp();
#ifdef DEV_TOOLS
// A free_roam_test command of the menu's: 1 done, 0 wait, -1 not one of them.
int testCommand(const std::string& command);
#endif

}}

#endif
