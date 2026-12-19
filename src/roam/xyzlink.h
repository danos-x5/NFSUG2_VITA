#ifndef ROAM_XYZLINK_H_
#define ROAM_XYZLINK_H_

// The link to nfsu2.xyz's switch: a WebSocket (wss://host/lan?queue) that gives this Vita a virtual address and
// carries free roam's and the game's LAN frames. As the browser page does it (web/src/net/index.ts, 9e02302).

#include "wsclient.h"
#include "xyzwire.h"

#include <platform/tls.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace roam { namespace xyz
{

struct LinkConfig
{
    std::string host = "nfsu2.xyz";
    uint16_t    port = 443;
    bool        secure = true;
    std::string path = "/lan";
    std::string name;
    std::string claim;              // the passphrase's token; never logged
    std::string userAgent = "NFSU2VITA";
    std::vector<std::string> block; // names the hub links none of (32 at most)
    uint32_t    connectTimeoutMs = 10000;
    uint32_t    silenceMs = 30000;  // nothing at all from the server this long: the link is dead
    bool        bundles = true;     // the hello asks for bundles; ours go as bundles once the welcome says it takes them
};

enum class Phase : uint8_t
{
    Off,            // not started, or closed
    Connecting,     // a connect, or waiting to try again
    Queued,         // the server is full: in line
    Online,         // welcomed: an address on the switch
    Removed,        // kicked, banned or renamed: no more tries
};

struct Hello
{
    std::string name, claim, vip, token, ticket;
    bool        lan = false, bundle = false;
    uint32_t    udp = 0;
    std::vector<std::string> block;
};
std::string helloJson(const Hello& h);

class Link
{
public:
    struct Sink
    {
        virtual ~Sink() {}
        virtual void online(uint32_t vip, uint32_t mask, bool sameAddress) = 0;
        virtual void offline() = 0;
        // A binary frame from the switch (Header bytes at least).
        virtual void frame(const uint8_t* f, size_t size) = 0;
        virtual void peerGone(uint32_t vip) = 0;
        // Any other text message (friend, races, ...).
        virtual void control(const json::Value& message, const std::string& raw) = 0;
    };

    struct Status
    {
        Phase       phase = Phase::Off;
        uint32_t    vip = 0, mask = 0;
        int         players = 0;            // on the switch, servers' hosts not counted
        int         rttMs = -1;
        int         queuePos = 0, queueOf = 0;
        uint16_t    closeCode = 0;          // the last close the server sent
        std::string removal;                // its kick, ban or rename message
        std::string drop;                   // why the last connection ended
        unsigned    failures = 0;           // connects in a row that failed
        unsigned    connections = 0;        // welcomes
    };

    // Messages and their payload bytes each way, and the frames they carried, since the start.
    struct Traffic
    {
        uint64_t msgsIn = 0, msgsOut = 0, bytesIn = 0, bytesOut = 0, framesIn = 0, framesOut = 0, bundlesIn = 0, bundlesOut = 0;
    };

    Link(const LinkConfig& config, Sink* sink);
    ~Link();

    // One turn: connects when due, reads, answers; waits at most waitMs.
    void turn(uint32_t waitMs);
    bool sendBinary(const uint8_t* frame, size_t size, unsigned frames = 1);
    // The switch's welcome said it takes our bundles.
    bool bundles() const { return m_bundles; }
    const Traffic& traffic() const { return m_traffic; }
    bool sendText(const std::string& json);
    // Messages between hold and flush: one stream write.
    void hold() { m_holding = true; }
    bool flush();
    // LAN play open and its UDP port bits (net_lan.c ports_note).
    void setLan(bool open, uint32_t udp);
    // Close 1000: the server frees the address at once.
    void close(const char* reason);
    // Connects and waits end early once *quit is set.
    void setAbort(const std::atomic<bool>* quit);
    // Any thread: wakes a connect from its DNS lookup.
    void interrupt() { m_stream.interrupt(); }
    const Status& status() const { return m_status; }

private:
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    void connect();
    void failed(const std::string& why);
    void lost(uint16_t code, const std::string& reason);
    void receive();
    void message(uint8_t opcode, const std::vector<uint8_t>& payload);
    void text(const char* p, size_t n);
    bool sendFrame(uint8_t opcode, const void* data, size_t size);
    void sendLast(uint8_t opcode, const void* data, size_t size);
    void ping();
    void unbundle(const std::vector<uint8_t>& b);
    bool stopped() const { return m_quit && m_quit->load(); }

    LinkConfig      m_config;
    Sink*           m_sink;
    pf::tls::Stream m_stream;
    ws::Reader      m_reader;
    Status          m_status;
    bool            m_opened = false;       // the WebSocket is up and the hello sent
    bool            m_lan = false, m_lanSent = false;
    uint32_t        m_udp = 0, m_udpSent = 0;
    std::string     m_token, m_ticket;
    std::map<uint32_t, bool> m_peers;       // vip: a server's own host
    uint64_t        m_nextTry = 0, m_backoff = 250, m_nextPing = 0;
    uint64_t        m_lastIn = 0, m_onlineAt = 0;
    const std::atomic<bool>* m_quit = nullptr;
    uint32_t        m_pingId = 0;
    struct { uint32_t id; uint64_t at; } m_pingAt[16] = {};
    std::vector<uint8_t> m_out;
    bool            m_bundles = false, m_holding = false;
    Traffic         m_traffic;
    uint8_t         m_masks[256];
    size_t          m_maskAt = sizeof(m_masks);
};

}}

#endif
