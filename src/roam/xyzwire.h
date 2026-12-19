#ifndef ROAM_XYZWIRE_H_
#define ROAM_XYZWIRE_H_

// nfsu2.xyz's switch frames (th0mk's nfsu2-web net_proto.h, 9e02302): a 16-byte big-endian header, then the payload;
// the LAN kinds' payload starts with an 8-byte LAN header. Docs: docs/xyz-backend.md.

#include <cstdint>
#include <cstring>

namespace roam { namespace xyz
{

const uint32_t HubIp       = 0x0A4D00FDu;   // 10.77.0.253, the free-roam hub
const uint16_t HubPort     = 47210;
const uint32_t OnlineHost  = 0x0A4D0001u;   // 10.77.0.1, the server's EA lobby stand-in
const uint32_t Broadcast   = 0xFFFFFFFFu;
const uint32_t DefaultMask = 0xFFFF8000u;   // 10.77.0.0/17, when the welcome names none
const int      Header      = 16;
const int      LanHeader   = 8;
const int      MaxPayload  = 1472;          // NET_MAX_PAYLOAD
const int      MaxFrame    = Header + MaxPayload;
const int      LanData     = MaxPayload - LanHeader;
const int      ServerMaxFrame = 8192;       // the switch drops larger frames

enum Kind : uint8_t
{
    Udp     = 1,    // free roam's datagrams (roam_core)
    LanUdp  = 3,
    LanTcp  = 4,
    LanIcmp = 5,
    Bundle  = 32,   // several frames: [1] flags, then entries of n, 0, length (u16), n destinations (u32), the frame
};
const uint8_t  BundleStamped = 0x01;        // a bundle's [1]: the switch's 8-byte stamp follows its header
const size_t   BundleMax = 32u << 10;       // NET_BUNDLE_MAX: a bundle's bytes at most
const int      BundleDests = 64;            // MULTI_MAX: destinations of one entry at most

enum UdpOp : uint8_t { UdpData = 0, UdpUnreach = 1 };
enum TcpOp : uint8_t { Syn = 1, SynAck = 2, Rst = 3, Data = 4, Fin = 5, Gone = 6 };

// WebSocket close codes the server uses.
enum Close : uint16_t
{
    CloseNormal = 1000,
    CloseFull   = 1013,     // full and no ?queue
    CloseKicked = 4001,
    CloseBanned = 4003,
    CloseRename = 4004,     // the operator took the name away
};

struct Head
{
    uint8_t  kind = 0;
    uint32_t src = 0, dst = 0;      // src: the server writes the sender's
    uint16_t srcPort = 0, dstPort = 0;
};

struct Lan
{
    uint8_t  op = 0;
    uint8_t  ttl = 64;
    uint32_t conn = 0;              // TCP: the connector's id, little-endian on the wire
};

inline void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
inline void put32(uint8_t* p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }
inline uint32_t get16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline uint32_t get32(const uint8_t* p) { return get16(p) << 16 | get16(p + 2); }

inline void putHead(uint8_t* out, const Head& h)
{
    out[0] = h.kind;
    out[1] = out[2] = out[3] = 0;
    put32(out + 4, h.src);
    put32(out + 8, h.dst);
    put16(out + 12, h.srcPort);
    put16(out + 14, h.dstPort);
}

inline bool getHead(const uint8_t* p, int n, Head* h)
{
    if (n < Header || n > MaxFrame)
        return false;
    h->kind = p[0];
    h->src = get32(p + 4);
    h->dst = get32(p + 8);
    h->srcPort = uint16_t(get16(p + 12));
    h->dstPort = uint16_t(get16(p + 14));
    return true;
}

inline void putLan(uint8_t* out, const Lan& l)
{
    out[0] = l.op;
    out[1] = l.ttl;
    out[2] = out[3] = 0;
    out[4] = uint8_t(l.conn);
    out[5] = uint8_t(l.conn >> 8);
    out[6] = uint8_t(l.conn >> 16);
    out[7] = uint8_t(l.conn >> 24);
}

inline void getLan(const uint8_t* p, Lan* l)
{
    l->op = p[0];
    l->ttl = p[1];
    l->conn = uint32_t(p[4]) | uint32_t(p[5]) << 8 | uint32_t(p[6]) << 16 | uint32_t(p[7]) << 24;
}

// A whole LAN frame into out (MaxFrame bytes): its size.
inline int lanFrame(uint8_t* out, uint8_t kind, uint32_t dst, uint16_t srcPort, uint16_t dstPort, const Lan& l,
                    const void* data, int size)
{
    Head h;
    h.kind = kind;
    h.dst = dst;
    h.srcPort = srcPort;
    h.dstPort = dstPort;
    putHead(out, h);
    putLan(out + Header, l);
    if (size > 0)
        memcpy(out + Header + LanHeader, data, size_t(size));
    return Header + LanHeader + (size > 0 ? size : 0);
}

}}

#endif
