#ifndef ROAM_NET_H_
#define ROAM_NET_H_

// Free roam's network: the link to nfsu2.xyz's switch (xyzlink.h) and a thread that feeds the roam_core session, runs
// its timers and carries the game's virtual LAN. Nothing is allocated until start.

#include "roam_core.h"
#include "xyzlink.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifndef NFSU_ROAM_CORE
#define NFSU_ROAM_CORE 1
#endif
static_assert(NFSU_ROAM_CORE >= 1 && NFSU_ROAM_CORE <= 3, "free roam's thread runs on core 1, 2 or 3, never the game's 0");

namespace roam
{

class VirtualLan;

const int MaxCarsShown = 4;     // remote cars the game shows at once (Phase 3)

struct NetConfig
{
    xyz::LinkConfig link;
    rc_session* external = nullptr;                 // the game's session (roam_game.c); null: one of our own
    void (*event)(void* user, int ev, int peer, const char* text) = nullptr;
    VirtualLan* lan = nullptr;                      // the game's LAN over the switch; null: none
    int      maxPlayers = 8;                        // the group without the hub
    // Our own session (tests): its id (0 random), room, links wanted, whether it takes race lobbies.
    uint32_t selfId = 0;
    uint32_t room = 0;
    int      links = 7;
    bool     lobbies = false;
    int      failAfter = 3;                         // connects that fail before any welcome: Failed
};

enum class State
{
    Off,
    Joining,    // connecting, in line, or reconnecting
    Online,
    Refused,    // the operator removed this player (refusal())
    Failed,     // no link after failAfter tries
};

class Net
{
public:
    Net() = default;
    ~Net() { stop(); }

    // 0, or a negated wsa code.
    int start(const NetConfig& config);
    void stop();

    bool running() const { return m_run != nullptr; }
    State state() const;
    // relay.h Reason of a removal (Kicked, Banned, BadName); 0 none.
    uint8_t refusal() const;
    xyz::Link::Status linkStatus() const;
    // The virtual LAN is on the switch.
    bool lanUp() const;
    uint32_t vip() const;

    // A text message to the server, kept until online.
    void sendControl(const std::string& json);
    // The server's unhandled text messages, oldest first.
    std::vector<std::string> takeControl();

    // Between lock and unlock; null unless online.
    void lock();
    void unlock();
    rc_session* session();

    struct Run;

private:
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;
    Run* m_run = nullptr;
};

}

#endif
