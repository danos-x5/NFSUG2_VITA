#ifndef ROAM_RELAY_H_
#define ROAM_RELAY_H_

// Framing between a Vita and the free-roam server: nfsu2-web's switch header over UDP, the join handshake, and the
// virtual LAN of the game's own LAN races (his frame kinds 3, 4, 5). Numbers are big-endian, as on th0mk's switch.

#include <cstdint>
#include <algorithm>
#include <cstring>
#include <vector>

namespace roam { namespace relay
{

const uint8_t  Version     = 1;
const uint16_t DefaultPort = 47210;
const uint32_t HubIp       = 0x0A4D00FDu;   // 10.77.0.253, the switch's hub address
const uint16_t HubPort     = 47210;
const uint32_t VipNet      = 0x0A4D0000u;   // 10.77.0.0/16
const uint32_t Broadcast   = 0xFFFFFFFFu;
const int      Header      = 16;
const int      MaxPayload  = 1200;          // RC_MAX_DGRAM
const int      MaxFrame    = Header + MaxPayload;
const int      JoinBytes   = 128;           // never smaller than any answer: no amplification
const int      RoomMax     = 8;             // a core's mesh without the hub (WELCOME roomMax)
const int      LobbyMax    = 16;            // a server before lobby sizes; WELCOME says a lobby's places
const int      LinksMax    = 7;             // the nearest others a game is linked with
const int      SparesMax   = 3;             // and the next ones, whose links carry no snapshots (CapSpare)
const int      NameMax     = 24;
const int      RoomNameMax = 63;
const int      VersionMax  = 15;

// SPEED2.EXE 1.2: the first 8 bytes of its SHA-256 (tools/recompiler/games/ug2.py EXE_SHA256).
const uint8_t GameId[8] = { 0xf9, 0xdd, 0x86, 0xc0, 0x54, 0x87, 0x8c, 0xe6 };

enum Kind : uint8_t
{
    Udp     = 1,        // a datagram between virtual addresses
    LanUdp  = 3,        // the game's LAN datagram (UDP header as Udp)
    Stream  = 4,        // a LAN stream frame, over the TCP link only (StreamHeader)
    Icmp    = 5,        // port unreachable (IcmpHeader)
    Join    = 0x40,
    Welcome = 0x41,
    Refuse  = 0x42,
    Leave   = 0x43,
    Keepalive  = 0x44,  // UDP, the token at [4..7]: the server answers one, so NAT mappings stay
    StreamBind = 0x45,  // the TCP link's first frame: token [4..7], vip [8..11]
    StreamBound = 0x46, // its answer: vip [4..7]
    Gone       = 0x47,  // TCP, server to player: the room's player [4..7] left; its streams are reset
    LobbyModes = 0x48,  // UDP, server to a lobby's host: lobby [8..11], the race modes all its players take [12]
    ServerPing = 0x49,  // UDP, the launcher's Online tab: a nonce at [4..7], no join needed
    ServerPong = 0x4A,  // its answer: the nonce at [4..7], the server's online set at [8] (0: none)
    // The online menu (CapMenu on both sides; docs/online-menu-server.md). Up: the token at [4..7].
    LobbyList = 0x4B, LobbyRows = 0x4C, LobbyFind = 0x4D, LobbyCreate = 0x4E, LobbyReserve = 0x4F, LobbyAnswer = 0x50,
    LobbyMove = 0x51, RaceList = 0x52, RaceListAck = 0x53, RaceJoin = 0x54, RaceAnswer = 0x55, ChatSend = 0x56,
    ChatAnswer = 0x57, ChatRow = 0x58, ChatSync = 0x59, ChatSynced = 0x5A, LobbyInfo = 0x5B, RaceMembers = 0x5C,
    // Online names (CapNames; docs/online-names.md).
    Challenge  = 0x5D,  // the answer to a JOIN with CapNames, or to a NameClaim
    Prove      = 0x5E,  // the challenge signed, with the request it answers
    NameClaim  = 0x5F,  // the launcher: a name for its key, no join
    NameAnswer = 0x60,  // the answer to a proved NameClaim: the nonce [4..7], NameResult [8]
    UdpMany    = 0x61,  // a snapshot for several players, up (CapMany): Udp's header, their count [1], their vips' low halves
    // The server's race rules (CapRules; ruleswire.h, docs/online-rules.md). Up: the token at [4..7].
    PlayerInfo = 0x62, PlayerInfoAck = 0x63, RaceRules = 0x64, RaceRulesAck = 0x65,
    // A race's loaner: its host's car record, up from the host, down to a guest with no car of its own (FeatLoaner).
    LoanerCar = 0x66, LoanerCarAck = 0x67,
    // A Vita player's real car (CapMenu): up from it, down to every other Vita player with its name and vip; acked.
    CarIdentity = 0x68, CarIdentityAck = 0x69,
};

// What a Vita takes (JOIN [2]) and the server offers (WELCOME [2]). 0: a build before them (free roam only).
enum Caps : uint8_t
{
    CapHostRace   = 0x01,   // a build before option C: races its host's server.dll ran; never offered now
    CapServerRace = 0x02,   // races whose LAN lobby is the server's (option C): no player's game runs server.dll
    CapMenu       = 0x04,   // the online menu: lobbies, chat, races across lobbies, distance hints
    CapNames      = 0x08,   // online names: the join is proved with the name's key
    CapMany       = 0x10,   // the server's alone: it takes UdpMany
    CapHost       = 0x20,   // a race's hosting passes on: the server offers it, the game takes it
    CapSpare      = 0x40,   // links without snapshots, so that a car loads ahead: the server makes them, the game takes them
    CapRules      = 0x80,   // the server decides who races what (ruleswire.h); later abilities go in its records
};
const uint8_t RaceCaps = CapHostRace | CapServerRace;

// A race lobby's mode, in its START's arg (roam_core rc_lobby): th0mk's games ignore START's arg.
enum RaceMode : uint8_t
{
    RaceHost   = 0,         // a build before option C; no trip
    RaceServer = 1,         // the lobby at the hub address (option C)
};

// Stream ops (StreamHeader op).
enum StreamOp : uint8_t
{
    Syn = 1, SynAck = 2, Data = 3, Fin = 4, Rst = 5, Ping = 6,
};

const int StreamHeaderBytes = 20;
const int StreamChunk       = 1400;     // data bytes a frame carries at most
const int StreamFrameMax    = StreamHeaderBytes + StreamChunk;
const int LanUdpMax         = MaxPayload;
const uint32_t LanNetmask   = 0xFFFF0000u;   // 10.77.0.0/16
const uint32_t LanBroadcast = VipNet | ~LanNetmask;

enum Reason : uint8_t
{
    BadVersion = 1,     // relay, protocol or core version
    BadGame    = 2,     // another executable
    Full       = 3,     // the room or the server
    Banned     = 4,
    Busy       = 5,     // too many joins from this address
    BadName    = 6,
    Kicked     = 7,     // by the operator
    OldVersion = 8,     // the port's version is older than the server's oldest online version
    OnlineSet  = 9,     // another online set (src/ug2/online_set.txt)
    NameTaken  = 10,    // the name is another key's
    Replaced   = 11,    // the same key joined elsewhere
};

enum Policy : uint8_t
{
    TrafficMinimum = 1, // the client keeps free-roam traffic at its minimum
};

struct JoinMsg
{
    uint32_t nonce = 0;
    uint16_t proto = 0, core = 0;               // RC_PROTO_VER, RC_CORE_VER
    uint8_t  game[8] = {};
    char     version[VersionMax + 1] = {};      // the port's version
    uint8_t  traffic = 0;                       // the game's traffic level
    uint8_t  reserved = 0;                      // 0; kept for a car-mods flag
    uint8_t  caps = 0;                          // Caps
    uint8_t  onlineSet = 0;                     // the build's online set; 0: a build before them
    char     name[NameMax + 1] = {};
    char     room[RoomNameMax + 1] = {};        // "" public
};

struct WelcomeMsg
{
    uint32_t nonce = 0, token = 0, vip = 0, room = 0, hubIp = 0;
    uint16_t hubPort = 0;
    uint8_t  roomMax = 0, policy = 0;
    uint8_t  caps = 0;                          // Caps the server offers
    uint8_t  lobbyMax = 0;                      // places in a lobby; 0: a server before them
    char     roomKey[RoomNameMax + 1] = {};     // the text the room hash is of (rc_room_hash)
};
const int WelcomeBytes = 92;

struct RefuseMsg
{
    uint32_t nonce = 0;
    uint8_t  reason = 0;
};
const int RefuseBytes = 12;

// Kind Udp. addr: the sender's token going up, the source's virtual address coming down.
struct UdpHeader
{
    uint32_t addr = 0, dst = 0;
    uint16_t srcPort = 0, dstPort = 0;
};

inline void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
inline void put32(uint8_t* p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }
inline uint32_t get16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline uint32_t get32(const uint8_t* p) { return get16(p) << 16 | get16(p + 2); }

inline void putText(uint8_t* p, const char* s, int cap)
{
    memset(p, 0, size_t(cap));
    for (int i = 0; i < cap - 1 && s[i]; ++i)
        p[i] = uint8_t(s[i]);
}

inline void getText(const uint8_t* p, int cap, char* out)
{
    int n = 0;
    while (n < cap - 1 && p[n])
        ++n;
    memcpy(out, p, size_t(n));
    out[n] = 0;
}

inline bool vipOk(uint32_t ip) { return (ip & 0xFFFF0000u) == VipNet && ip != HubIp && (ip & 0xFF) != 0 && (ip & 0xFF) != 255; }

inline int putJoin(uint8_t* out, const JoinMsg& m)
{
    memset(out, 0, JoinBytes);
    out[0] = Join;
    out[1] = Version;
    out[2] = m.caps;
    out[3] = m.onlineSet;
    put32(out + 4, m.nonce);
    put16(out + 8, m.proto);
    put16(out + 10, m.core);
    memcpy(out + 12, m.game, 8);
    putText(out + 20, m.version, 16);
    out[36] = m.traffic;
    out[37] = m.reserved;
    putText(out + 38, m.name, 25);
    putText(out + 64, m.room, 64);
    return JoinBytes;
}

// False unless the bytes are a join.
inline bool getJoin(const uint8_t* p, int n, JoinMsg* m, uint8_t* version)
{
    if (n != JoinBytes || p[0] != Join)
        return false;
    *version = p[1];
    m->caps = p[2];
    m->onlineSet = p[3];
    m->nonce = get32(p + 4);
    m->proto = uint16_t(get16(p + 8));
    m->core = uint16_t(get16(p + 10));
    memcpy(m->game, p + 12, 8);
    getText(p + 20, 16, m->version);
    m->traffic = p[36];
    m->reserved = p[37];
    getText(p + 38, 25, m->name);
    getText(p + 64, 64, m->room);
    return true;
}

inline int putWelcome(uint8_t* out, const WelcomeMsg& m)
{
    memset(out, 0, WelcomeBytes);
    out[0] = Welcome;
    out[1] = Version;
    out[2] = m.caps;
    out[3] = m.lobbyMax;
    put32(out + 4, m.nonce);
    put32(out + 8, m.token);
    put32(out + 12, m.vip);
    put32(out + 16, m.room);
    put32(out + 20, m.hubIp);
    put16(out + 24, m.hubPort);
    out[26] = m.roomMax;
    out[27] = m.policy;
    putText(out + 28, m.roomKey, 64);
    return WelcomeBytes;
}

inline bool getWelcome(const uint8_t* p, int n, WelcomeMsg* m)
{
    if (n < WelcomeBytes || p[0] != Welcome || p[1] != Version)
        return false;
    m->caps = p[2];
    m->lobbyMax = p[3];
    m->nonce = get32(p + 4);
    m->token = get32(p + 8);
    m->vip = get32(p + 12);
    m->room = get32(p + 16);
    m->hubIp = get32(p + 20);
    m->hubPort = uint16_t(get16(p + 24));
    m->roomMax = p[26];
    m->policy = p[27];
    getText(p + 28, 64, m->roomKey);
    return true;
}

inline int putRefuse(uint8_t* out, const RefuseMsg& m)
{
    memset(out, 0, RefuseBytes);
    out[0] = Refuse;
    out[1] = Version;
    put32(out + 4, m.nonce);
    out[8] = m.reason;
    return RefuseBytes;
}

inline bool getRefuse(const uint8_t* p, int n, RefuseMsg* m)
{
    if (n < RefuseBytes || p[0] != Refuse)
        return false;
    m->nonce = get32(p + 4);
    m->reason = p[8];
    return true;
}

inline int putPing(uint8_t* out, uint8_t kind, uint32_t nonce, uint8_t onlineSet)
{
    memset(out, 0, Header);
    out[0] = kind;
    out[1] = Version;
    put32(out + 4, nonce);
    out[8] = onlineSet;
    return Header;
}

inline int putLeave(uint8_t* out, uint32_t token)
{
    memset(out, 0, Header);
    out[0] = Leave;
    out[1] = Version;
    put32(out + 4, token);
    return Header;
}

inline void putUdp(uint8_t* out, const UdpHeader& h)
{
    out[0] = Udp;
    out[1] = out[2] = out[3] = 0;
    put32(out + 4, h.addr);
    put32(out + 8, h.dst);
    put16(out + 12, h.srcPort);
    put16(out + 14, h.dstPort);
}

inline bool getUdp(const uint8_t* p, int n, UdpHeader* h, uint8_t kind = Udp)
{
    if (n < Header || n > MaxFrame || p[0] != kind)
        return false;
    h->addr = get32(p + 4);
    h->dst = get32(p + 8);
    h->srcPort = uint16_t(get16(p + 12));
    h->dstPort = uint16_t(get16(p + 14));
    return true;
}

const int ManyMax = 24;         // players of one UdpMany

// The whole frame's size, 0 when it can't carry them; h.dst is not sent.
inline int putUdpMany(uint8_t* out, const UdpHeader& h, const uint32_t* vips, int count, const uint8_t* payload, int size)
{
    const int at = Header + 2 * count;
    if (count < 1 || count > ManyMax || size < 1 || size > MaxPayload || at + size > MaxFrame)
        return 0;
    putUdp(out, h);
    out[0] = UdpMany;
    out[1] = uint8_t(count);
    put32(out + 8, 0);
    for (int i = 0; i < count; ++i)
        put16(out + Header + 2 * i, uint16_t(vips[i] & ~LanNetmask));
    memcpy(out + at, payload, size_t(size));
    return at + size;
}

// The payload's place, 0 for a malformed frame.
inline int getUdpMany(const uint8_t* p, int n, UdpHeader* h, uint32_t* vips, int* count)
{
    if (!getUdp(p, n, h, UdpMany))
        return 0;
    *count = p[1];
    const int at = Header + 2 * *count;
    if (*count < 1 || *count > ManyMax || n <= at || n - at > MaxPayload)
        return 0;
    for (int i = 0; i < *count; ++i)
        vips[i] = VipNet | uint32_t(get16(p + Header + 2 * i));
    return at;
}

inline void putLanUdp(uint8_t* out, const UdpHeader& h)
{
    putUdp(out, h);
    out[0] = LanUdp;
}

// Kind Icmp: port unreachable. addr: the token going up, the unreachable address coming down; dst: the datagram's
// sender; srcPort: the port nobody took; dstPort: the sender's port.
inline void putIcmp(uint8_t* out, const UdpHeader& h)
{
    putUdp(out, h);
    out[0] = Icmp;
    out[1] = 3;
}

struct StreamHeader
{
    uint8_t  op = 0;
    uint32_t src = 0, dst = 0;      // src: 0 going up (the link is the player's), the sender's vip coming down
    uint16_t srcPort = 0, dstPort = 0;
    uint32_t cid = 0;               // the connector's id for the connection
};

inline void putStream(uint8_t* out, const StreamHeader& h)
{
    out[0] = Stream;
    out[1] = h.op;
    out[2] = out[3] = 0;
    put32(out + 4, h.src);
    put32(out + 8, h.dst);
    put16(out + 12, h.srcPort);
    put16(out + 14, h.dstPort);
    put32(out + 16, h.cid);
}

inline bool getStream(const uint8_t* p, int n, StreamHeader* h)
{
    if (n < StreamHeaderBytes || n > StreamFrameMax || p[0] != Stream || p[1] < Syn || p[1] > Ping)
        return false;
    h->op = p[1];
    h->src = get32(p + 4);
    h->dst = get32(p + 8);
    h->srcPort = uint16_t(get16(p + 12));
    h->dstPort = uint16_t(get16(p + 14));
    h->cid = get32(p + 16);
    return true;
}

const int ChallengeBytes   = 16;
const int ChallengeFrame   = 32;
const int KeyBytes         = 32;
const int SignatureBytes   = 64;
const int NameClaimBytes   = 64;
const int ProveHeader      = 124;               // then the request: a JOIN or a NameClaim
const int ProveMax         = ProveHeader + JoinBytes;
const char ProofContext[]  = "NFSU2 Vita online name 1";
const int ProofTextMax     = int(sizeof(ProofContext)) + 4 + ChallengeBytes + JoinBytes;

enum NameResult : uint8_t
{
    NameOk = 1, NameIsTaken = 2, NameNotAllowed = 3, NameLimited = 4,
};

struct ChallengeMsg
{
    uint32_t nonce = 0, stamp = 0;
    uint8_t  challenge[ChallengeBytes] = {};
};

inline int putChallenge(uint8_t* out, const ChallengeMsg& m)
{
    memset(out, 0, ChallengeFrame);
    out[0] = Challenge;
    out[1] = Version;
    put32(out + 4, m.nonce);
    put32(out + 8, m.stamp);
    memcpy(out + 12, m.challenge, ChallengeBytes);
    return ChallengeFrame;
}

inline bool getChallenge(const uint8_t* p, int n, ChallengeMsg* m)
{
    if (n != ChallengeFrame || p[0] != Challenge || p[1] != Version)
        return false;
    m->nonce = get32(p + 4);
    m->stamp = get32(p + 8);
    memcpy(m->challenge, p + 12, ChallengeBytes);
    return true;
}

struct ProveMsg
{
    ChallengeMsg   c;
    uint8_t        key[KeyBytes] = {};
    uint8_t        signature[SignatureBytes] = {};
    const uint8_t* request = nullptr;
    int            size = 0;
};

// The bytes the signature is of; out holds ProofTextMax.
inline int proofText(uint8_t* out, const ChallengeMsg& c, const uint8_t* request, int size)
{
    int n = int(sizeof(ProofContext));
    memcpy(out, ProofContext, size_t(n));
    put32(out + n, c.stamp);
    memcpy(out + n + 4, c.challenge, ChallengeBytes);
    n += 4 + ChallengeBytes;
    memcpy(out + n, request, size_t(size));
    return n + size;
}

// The request is at most JoinBytes.
inline int putProve(uint8_t* out, const ProveMsg& m)
{
    memset(out, 0, ProveHeader);
    out[0] = Prove;
    out[1] = Version;
    put32(out + 4, m.c.nonce);
    put32(out + 8, m.c.stamp);
    memcpy(out + 12, m.c.challenge, ChallengeBytes);
    memcpy(out + 28, m.key, KeyBytes);
    memcpy(out + 60, m.signature, SignatureBytes);
    memcpy(out + ProveHeader, m.request, size_t(m.size));
    return ProveHeader + m.size;
}

inline bool getProve(const uint8_t* p, int n, ProveMsg* m)
{
    const int size = n - ProveHeader;
    if (size < NameClaimBytes || p[0] != Prove || p[1] != Version)
        return false;
    const uint8_t kind = p[ProveHeader];
    if (!(kind == Join && size == JoinBytes) && !(kind == NameClaim && size == NameClaimBytes))
        return false;
    m->c.nonce = get32(p + 4);
    m->c.stamp = get32(p + 8);
    memcpy(m->c.challenge, p + 12, ChallengeBytes);
    memcpy(m->key, p + 28, KeyBytes);
    memcpy(m->signature, p + 60, SignatureBytes);
    m->request = p + ProveHeader;
    m->size = size;
    return get32(m->request + 4) == m->c.nonce;
}

inline int putNameClaim(uint8_t* out, uint32_t nonce, const char* name)
{
    memset(out, 0, NameClaimBytes);
    out[0] = NameClaim;
    out[1] = Version;
    put32(out + 4, nonce);
    putText(out + 8, name, NameMax + 1);
    return NameClaimBytes;
}

inline int putNameAnswer(uint8_t* out, uint32_t nonce, uint8_t result)
{
    memset(out, 0, Header);
    out[0] = NameAnswer;
    out[1] = Version;
    put32(out + 4, nonce);
    out[8] = result;
    return Header;
}

// A control frame of Header bytes: kind, then a and b at [4..7] and [8..11].
inline int putControl(uint8_t* out, uint8_t kind, uint32_t a, uint32_t b = 0, uint8_t c = 0)
{
    memset(out, 0, Header);
    out[0] = kind;
    out[1] = Version;
    put32(out + 4, a);
    put32(out + 8, b);
    out[12] = c;
    return Header;
}

// A JOIN's room text from a CapMenu game to a CapMenu server: a reserved place (8 hex digits), or the room it was in
// (its key), never made anew.
const char JoinReserved = 1;
const char JoinRejoin   = 2;

// A request's result, as menuapi::Result numbers them.
enum Outcome : uint8_t
{
    OutOk = 1, OutFull = 2, OutGone = 3, OutTaken = 4, OutBadName = 5, OutLimited = 6, OutNotAllowed = 7,
};

// Why the server moves a player (LobbyMove's last byte; a server before it sent none: Full).
enum MoveWhy : uint8_t
{
    MoveFull = 0, MoveMerge = 1, MoveShrink = 2,
};

enum LobbyFlag : uint8_t
{
    LobbyPublic = 1, LobbyCurrent = 2,
};

// A RaceMembers row: joined through the menu; out of free roam; the host; the hosting is offered to it; the host
// took it in; the host, and nobody can take over.
enum MemberFlag : uint8_t
{
    MemberAfar = 1, MemberAway = 2, MemberHost = 4, MemberOffered = 8, MemberIn = 16, MemberNobody = 32,
};

const int LobbyNameChars = 24;
const int LobbyNameBytes = 96;
// The regions a lobby can have, sent as their index; menuapi.h lists the same.
const char* const Regions[] = { "US" };
const int RegionCount = int(sizeof(Regions) / sizeof(Regions[0]));
const uint8_t RegionDefault = 0xFF;     // LobbyCreate: the server's own

// -1 when it is none of the set.
inline int regionIndex(const char* name)
{
    for (int i = 0; i < RegionCount; ++i)
        if (!strcmp(Regions[i], name))
            return i;
    return -1;
}

inline const char* regionName(int index) { return index >= 0 && index < RegionCount ? Regions[index] : ""; }

const int ChatChars      = 120;
const int ChatBytes      = 360;
const int ChatScopes     = 3;               // 0 lobby, 1 global, 2 event (ChatEvent)
const int ChatEvent      = 2;               // a race lobby's players; its ChatSend ends with the lobby's id
const int ChatKept       = 30;              // messages per scope

// Builds a menu frame: the kind, then fields from [4]. A frame that does not fit has size 0.
class FrameWriter
{
public:
    FrameWriter(uint8_t* out, uint8_t kind) : m_p(out), m_n(4)
    {
        out[0] = kind;
        out[1] = Version;
        out[2] = out[3] = 0;
    }
    void u8(uint32_t v) { if (room(1)) m_p[m_n++] = uint8_t(v); }
    void u16(uint32_t v) { if (room(2)) { put16(m_p + m_n, v); m_n += 2; } }
    void u32(uint32_t v) { if (room(4)) { put32(m_p + m_n, v); m_n += 4; } }
    void text(const char* s, int n, bool wide = false)
    {
        if (wide) u16(uint32_t(n)); else u8(uint32_t(n));
        if (room(n)) { memcpy(m_p + m_n, s, size_t(n)); m_n += n; }
    }
    // At least Header bytes: shorter frames are strays.
    int size()
    {
        if (m_bad)
            return 0;
        while (m_n < Header)
            m_p[m_n++] = 0;
        return m_n;
    }
    int used() const { return m_n; }
    bool bad() const { return m_bad; }

private:
    bool room(int n)
    {
        m_bad = m_bad || n < 0 || m_n + n > MaxFrame;
        return !m_bad;
    }
    uint8_t* m_p;
    int      m_n;
    bool     m_bad = false;
};

// Reads a menu frame's fields from [4]; past the end they are 0 and bad() is set.
class FrameReader
{
public:
    FrameReader(const uint8_t* p, int n) : m_p(p), m_len(n) {}
    uint8_t  u8() { return have(1) ? m_p[m_n++] : 0; }
    uint16_t u16()
    {
        if (!have(2))
            return 0;
        m_n += 2;
        return uint16_t(get16(m_p + m_n - 2));
    }
    uint32_t u32()
    {
        if (!have(4))
            return 0;
        m_n += 4;
        return get32(m_p + m_n - 4);
    }
    // The bytes in the frame and their count.
    const char* text(int* n, bool wide = false)
    {
        *n = wide ? u16() : u8();
        if (!have(*n))
        {
            *n = 0;
            return "";
        }
        m_n += *n;
        return reinterpret_cast<const char*>(m_p + m_n - *n);
    }
    bool bad() const { return m_bad; }

private:
    bool have(int n)
    {
        m_bad = m_bad || m_n + n > m_len;
        return !m_bad;
    }
    const uint8_t* m_p;
    int            m_len, m_n = 4;
    bool           m_bad = false;
};

const int LoanerTypeBytes = 24;
const int LoanerRecordMax = 900;
const int LoanerHead      = 38;     // then the record

struct LoanerMsg
{
    uint32_t addr = 0;              // the token going up, 0 coming down
    uint32_t lobby = 0;
    char     type[LoanerTypeBytes] = {};
    std::vector<uint8_t> record;
};

// Its size, 0 when the record is too long.
inline int putLoaner(uint8_t* out, const LoanerMsg& m)
{
    if (m.record.size() > size_t(LoanerRecordMax))
        return 0;
    memset(out, 0, LoanerHead);
    out[0] = LoanerCar;
    out[1] = Version;
    put32(out + 4, m.addr);
    put32(out + 8, m.lobby);
    for (int i = 0; i < LoanerTypeBytes - 1 && m.type[i]; ++i)
        out[12 + i] = uint8_t(m.type[i]);
    put16(out + 36, uint32_t(m.record.size()));
    if (!m.record.empty())
        memcpy(out + LoanerHead, m.record.data(), m.record.size());
    return std::max(LoanerHead + int(m.record.size()), Header);
}

inline bool getLoaner(const uint8_t* p, int n, LoanerMsg* m)
{
    if (n < LoanerHead || n > MaxFrame || p[0] != LoanerCar)
        return false;
    const int size = int(get16(p + 36));
    if (size > LoanerRecordMax || LoanerHead + size > n)
        return false;
    m->addr = get32(p + 4);
    m->lobby = get32(p + 8);
    getText(p + 12, LoanerTypeBytes, m->type);
    m->record.assign(p + LoanerHead, p + LoanerHead + size);
    return true;
}

// The record taken: its lobby and CRC-32 (rc_crc32).
inline int putLoanerAck(uint8_t* out, uint32_t addr, uint32_t lobby, uint32_t crc)
{
    memset(out, 0, Header);
    out[0] = LoanerCarAck;
    out[1] = Version;
    put32(out + 4, addr);
    put32(out + 8, lobby);
    put32(out + 12, crc);
    return Header;
}

const int IdentityMax     = 2048;   // RC_CFG_MAX
const int IdentityPart    = 1100;   // record bytes a frame carries at most
const int IdentityParts   = 2;
const int IdentityHead    = 17;     // then the name, then the part

// A part of a car record: going up the token at [4..7] and no name; coming down the sender's vip and name.
struct IdentityMsg
{
    uint32_t addr = 0, rev = 0;
    uint8_t  part = 0, parts = 1;
    uint16_t total = 0;             // the whole record's bytes; 0 none (the car needs no other)
    char     name[NameMax + 1] = {};
    std::vector<uint8_t> bytes;
};

// Its size, 0 when it does not fit.
inline int putIdentity(uint8_t* out, const IdentityMsg& m)
{
    const int nl = int(strnlen(m.name, NameMax));
    if (m.parts < 1 || m.parts > IdentityParts || m.part >= m.parts || m.total > IdentityMax || m.bytes.size() > size_t(IdentityPart))
        return 0;
    memset(out, 0, IdentityHead);
    out[0] = CarIdentity;
    out[1] = Version;
    out[2] = m.part;
    out[3] = m.parts;
    put32(out + 4, m.addr);
    put32(out + 8, m.rev);
    put16(out + 12, m.total);
    put16(out + 14, uint32_t(m.bytes.size()));
    out[16] = uint8_t(nl);
    memcpy(out + IdentityHead, m.name, size_t(nl));
    if (!m.bytes.empty())
        memcpy(out + IdentityHead + nl, m.bytes.data(), m.bytes.size());
    return IdentityHead + nl + int(m.bytes.size());
}

inline bool getIdentity(const uint8_t* p, int n, IdentityMsg* m)
{
    if (n < IdentityHead || n > MaxFrame || p[0] != CarIdentity)
        return false;
    const int nl = p[16], size = int(get16(p + 14));
    m->part = p[2];
    m->parts = p[3];
    m->addr = get32(p + 4);
    m->rev = get32(p + 8);
    m->total = uint16_t(get16(p + 12));
    if (nl > NameMax || size > IdentityPart || IdentityHead + nl + size != n || m->parts < 1 || m->parts > IdentityParts ||
        m->part >= m->parts || m->total > IdentityMax || size > m->total)
        return false;
    memset(m->name, 0, sizeof(m->name));
    memcpy(m->name, p + IdentityHead, size_t(nl));
    m->bytes.assign(p + IdentityHead + nl, p + IdentityHead + nl + size);
    return true;
}

// The whole record taken: going up the token, the sender's vip and its revision; coming down our revision.
inline int putIdentityAck(uint8_t* out, uint32_t addr, uint32_t rev, uint32_t sender)
{
    memset(out, 0, Header);
    out[0] = CarIdentityAck;
    out[1] = Version;
    put32(out + 4, addr);
    put32(out + 8, rev);
    put32(out + 12, sender);
    return Header;
}

// A frame of the menu's link (MenuLink::receive takes it).
inline bool menuFrame(uint8_t kind)
{
    return (kind >= LobbyList && kind <= RaceMembers) || (kind >= PlayerInfo && kind <= CarIdentityAck);
}

// The TCP link carries frames with a two-byte length before each.
const int LinkFrameMax = StreamFrameMax;

}}

#endif
