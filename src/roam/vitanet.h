#ifndef ROAM_VITANET_H_
#define ROAM_VITANET_H_

// The UDP link to our server: identity, chat, race lobbies and their rules, and the option C race's LAN over the
// server's relay. With VitaNetConfig::freeRoam free roam too, all on the game's one session (network=vita); else Vita
// races alone, beside nfsu2.xyz's free roam.

#include "roam_core.h"
#include "relay.h"
#include <winapi/netbackend.h>

#include <cstddef>
#include <cstdint>

namespace roam
{

class VirtualLan;
class MenuLink;

struct VitaNetConfig
{
    win32::net::Address server;
    char     name[relay::NameMax + 1] = {};
    char     version[relay::VersionMax + 1] = {};
    bool     loopbackOnly = false;                  // tests: the server must be on 127/8
    rc_session* session = nullptr;                  // the race session (roam_game_race_session); null: one of our own
    uint32_t selfId = 0;                            // our own session's id (0: random)
    void (*event)(void* user, int ev, int peer, const char* text) = nullptr;
    VirtualLan* lan = nullptr;                      // the race's LAN through the server; null: none
    uint8_t  caps = 0;                              // relay::Caps of the join
    uint8_t  onlineSet = 0;
    bool     freeRoam = false;                      // session is the game's free-roam one: ticked while offline too
    char     room[relay::RoomNameMax + 1] = {};     // the lobby joined (relay::JoinMsg::room); "" a public one
    bool     signs = false;                         // the join is proved with seed's key
    uint8_t  seed[32] = {};
    bool     autoName = false;                      // a taken name is followed by others of nameBase
    char     nameBase[relay::NameMax + 1] = {};
    MenuLink* menu = nullptr;
};

class VitaNet
{
public:
    enum class State { Off, Joining, Online, Refused, Failed };

    VitaNet() = default;
    ~VitaNet() { stop(); }

    // 0, or a negated wsa code.
    int start(const VitaNetConfig& config, win32::net::Backend& backend);
    void stop();

    bool running() const { return m_run != nullptr; }
    State state() const;
    uint8_t refusal() const;
    uint8_t serverCaps() const;
    // The race modes the server offers our lobby (LobbyModes; 0: none heard).
    uint8_t lobbyModes(uint32_t lobby) const;
    bool lanUp() const;
    uint32_t vip() const;
    // The name the server took; another automatic one after NameTaken.
    void name(char out[relay::NameMax + 1]) const;
    // The lobby's key text, whose rc_room_hash is the session's room; returns a count of the welcomes (0: none yet).
    uint32_t roomKey(char out[relay::RoomNameMax + 1]) const;
    // LAN frames dropped: too large for the relay, or of kinds it has none of.
    uint64_t lanDropped() const;

    // Between lock and unlock; null unless online.
    void lock();
    void unlock();
    rc_session* session();

    struct Run;

private:
    VitaNet(const VitaNet&) = delete;
    VitaNet& operator=(const VitaNet&) = delete;
    Run* m_run = nullptr;
};

}

#endif
