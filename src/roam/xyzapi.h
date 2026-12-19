#ifndef ROAM_XYZAPI_H_
#define ROAM_XYZAPI_H_

// What the online menu and overlay read of nfsu2.xyz: the link, the open race lobbies (the hub's list and peers'
// adverts), the server's other messages. Implemented in roam_plat_vita.cpp; docs/xyz-backend.md "API for the UI".

#include "xyzlink.h"
#include "xyzseen.h"

#include <cstdint>
#include <string>
#include <vector>

namespace roam { namespace xyz
{

struct Status
{
    Phase       phase = Phase::Off;
    int         state = 0;              // crib.h NetState
    std::string server;                 // revived_server's host
    uint32_t    vip = 0;
    int         players = 0;            // on the switch
    int         rttMs = -1;
    int         queuePos = 0, queueOf = 0;
    uint16_t    closeCode = 0;
    std::string removal;                // the operator's message with a kick, ban or rename
    unsigned    failures = 0, connections = 0;
};

// Any thread.
Status status();

struct OpenRace
{
    bool     fromHub = false;           // the hub's list (no lobby or host id), else a peer's advert
    uint32_t lobby = 0, host = 0;       // adverts only
    uint32_t race = 0;                  // the race record's name hash
    float    x = 0, y = 0;              // its start, m
    int      players = 0, max = 0;
    int      state = 0;                 // RC_LS_OPEN, _STARTING, _RACING
    bool     staged = false;            // keeps out players past its host's stage (hostStage)
    bool     mate = false;              // its host is our friend or crew-mate (the hub's: staged ones only)
    bool     priv = false, past = false;    // adverts: friends and crew only; its host is past the race's stage
    bool     career = false;            // adverts: its race counts in its host's career (staged, whatever it says)
    int      hostStage = 0;
    int64_t  heardUs = 0;               // adverts: when, roam_plat_now_us
};

// Game thread: the hub's lobbies; returns their answer's number.
uint32_t hubLobbies(std::vector<OpenRace>* out);
// Asks the hub again (the world map's question).
bool askHubLobbies(int most);
// Game thread: lobbies their hosts advertised, newest first.
std::vector<OpenRace> adverts();

// The server's text channel, out and in (oldest first).
void sendControl(const std::string& json);
std::vector<std::string> takeControl();

// This Vita may host a race. First cut: never.
bool canHost();

// Joining another player's race lobby at its start (game thread). The caller first moves the car to the spot.
enum class JoinState
{
    Idle,
    Travelling,         // asked, the car not yet within 15 m of the spot
    WaitingForHost,     // at the spot: waiting for the hub to link us with its host and for its advert
    Joining,            // our JOIN sent, no answer yet
    InLobby,            // in it, waiting or counting down: raceLobby() has it
    OnTrip,             // on the race trip
    Refused,            // the host or our own rules said no: joinReason()
    Failed              // it could not be done: joinReason()
};

// Joins the lobby of race (name hash) at x, y; lobby: that one alone.
bool requestJoin(uint32_t race, float x, float y, uint32_t lobby = 0);
JoinState joinState();
// Why Refused or Failed; docs/xyz-backend.md lists the codes.
const char* joinReason();   // Refused: full stage started friends left gone. Failed: busy cannot far nohost noanswer away trip
// Leaves our lobby, or calls off a requestJoin.
void leaveLobby();

// The world (room) while the game runs, game thread: roam_game.c takes a change when nothing holds it.
enum class RoomHold { Free, Race, Outrun, Lobby };
// The change's number, from 1.
uint32_t changeRoom(const std::string& name);
uint32_t roomTaken();
RoomHold roomHold();
// Asks world player counts; false offline or while one runs.
bool askWorldCounts(const std::vector<uint32_t>& rooms);
// Last answer's number (0 none); -1 counts not given.
uint32_t worldCounts(std::vector<uint32_t>* rooms, std::vector<int>* counts);

}}

#endif
