#ifndef ROAM_VLAN_H_
#define ROAM_VLAN_H_

// The game's LAN through nfsu2.xyz's switch: a socket backend under Winsock whose network is the players on the
// switch, with th0mk's nfsu2-web net_lan.c rules and frames (xyzwire.h: LAN UDP, TCP and ICMP between players).

#include <winapi/netbackend.h>

#include <cstdint>

namespace roam
{

class VirtualLan : public win32::net::Backend
{
public:
    // The way to the switch: whole frames (xyzwire.h). Called with the LAN's lock held: never call back into the
    // LAN from them.
    struct Link
    {
        virtual ~Link() {}
        virtual void datagram(const uint8_t* frame, int size) = 0;
        // A TCP frame; false: the link can't take it, reset.
        virtual bool stream(const uint8_t* frame, int size) = 0;
    };

    VirtualLan();
    ~VirtualLan();

    // Online as vip (10.77.x.y) with the switch's netmask.
    void attach(Link* link, uint32_t vip, uint32_t netmask = 0xFFFF8000u);
    void detach();
    bool attached() const;
    uint32_t vip() const;

    // Frames from the switch, on the network thread.
    void receive(const uint8_t* frame, int size);
    void receiveDatagram(const uint8_t* frame, int size);
    void receiveStream(const uint8_t* frame, int size);
    // Winsock started, and the UDP sockets' port bits (ports_note).
    bool lanOpen() const;
    uint32_t udpPorts() const;
    // A player left the room: its streams are reset.
    void playerGone(uint32_t vip);
    // Connect timeouts (the network thread).
    void tick(int64_t nowUs);

    // The runtime's own port (mprace.c's quit notice on 3659, which no game socket uses): datagrams to it are kept
    // for takeRuntime (the game thread); runtimeSend sends from it. Race peers: sources of the game's race datagrams
    // (UDP 3658) heard within withinMs.
    void setRuntimePort(uint16_t port);
    int runtimeSend(uint16_t port, uint32_t ip, const void* data, int size);
    int takeRuntime(uint8_t* data, int size, uint32_t* from);
    int racePeers(uint32_t* ips, int max, uint32_t withinMs) const;

    struct Stats
    {
        uint64_t udpOut = 0, udpIn = 0, udpLocal = 0, udpNoPort = 0, udpOutside = 0, udpQueueFull = 0;
        uint64_t streamsOut = 0, streamsIn = 0, refused = 0, unreachable = 0, resets = 0, bytesOut = 0, bytesIn = 0;
        uint64_t echoes = 0, strays = 0;
    };
    Stats stats() const;
    int sockets() const;

    int start() override;
    void stop() override;
    int open(int type, int protocol) override;
    int close(int id) override;
    int bind(int id, const win32::net::Address& address) override;
    int connect(int id, const win32::net::Address& address) override;
    int listen(int id, int backlog) override;
    int accept(int id, win32::net::Address* peer) override;
    int send(int id, const void* data, int size, const win32::net::Address* to) override;
    int recv(int id, void* data, int size, win32::net::Address* from, bool peek, bool* truncated) override;
    int shutdown(int id, int how) override;
    int setOption(int id, win32::net::Option option, int value) override;
    int getOption(int id, win32::net::Option option, int* value) override;
    int localName(int id, win32::net::Address* address) override;
    int peerName(int id, win32::net::Address* address) override;
    int pending(int id) override;
    int poll(win32::net::PollEntry* entries, int count, int timeoutUs) override;
    int hostName(char* name, int size) override;
    int localInterface(win32::net::Interface* out) override;

    struct State;

private:
    VirtualLan(const VirtualLan&) = delete;
    VirtualLan& operator=(const VirtualLan&) = delete;
    State* m_state;
};

}

#endif
