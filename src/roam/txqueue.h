#ifndef ROAM_TXQUEUE_H_
#define ROAM_TXQUEUE_H_

// Frames waiting for the switch link, each after its two-byte length. Bounded: old car states go first, LAN frames
// last. Not locked: the caller holds its own mutex.

#include "roam_core.h"
#include "xyzwire.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace roam
{

class TxQueue
{
public:
    static constexpr size_t StreamMax = 4u << 20;       // LAN streams (and LAN datagrams) up to this
    static constexpr size_t DatagramMax = 256u << 10;   // anything else up to this

    struct Drops
    {
        uint64_t snaps = 0, others = 0, lan = 0;
    };

    // False: no room (a refused stream resets).
    bool push(const uint8_t* frame, size_t size, bool stream)
    {
        const size_t need = size + 2;
        const bool lan = isLan(frame[0]);
        if (stream || m_bytes.size() + need > DatagramMax)
        {
            if (!stream && !lan)
                makeRoom(need);
            const size_t cap = stream || lan ? StreamMax : DatagramMax;
            if (m_bytes.size() + need > cap)
            {
                if (!stream)
                    ++(lan ? m_drops.lan : isSnap(frame, size) ? m_drops.snaps : m_drops.others);
                return false;
            }
        }
        m_bytes.push_back(uint8_t(size >> 8));
        m_bytes.push_back(uint8_t(size));
        m_bytes.insert(m_bytes.end(), frame, frame + size);
        return true;
    }

    void swap(std::vector<uint8_t>& out) { out.swap(m_bytes); }
    void clear() { m_bytes.clear(); }
    size_t bytes() const { return m_bytes.size(); }
    const Drops& drops() const { return m_drops; }

    static bool isLan(uint8_t kind) { return kind == xyz::LanUdp || kind == xyz::LanTcp || kind == xyz::LanIcmp; }

    static bool isSnap(const uint8_t* f, size_t n)
    {
        const uint8_t* p = f + xyz::Header;
        return f[0] == xyz::Udp && n >= size_t(xyz::Header) + 6 && p[0] == RC_MAGIC0 && p[1] == RC_MAGIC1 &&
               p[2] == RC_MAGIC2 && p[3] == RC_MAGIC3 && p[5] == RC_MSG_SNAP;
    }

private:
    // Down to 3/4: oldest car states, then other free-roam frames.
    void makeRoom(size_t need)
    {
        const size_t target = DatagramMax * 3 / 4;
        for (int pass = 0; pass < 2 && m_bytes.size() + need > target; ++pass)
        {
            size_t excess = m_bytes.size() + need - target, w = 0;
            for (size_t at = 0; at + 2 <= m_bytes.size();)
            {
                const size_t n = size_t(m_bytes[at]) << 8 | m_bytes[at + 1];
                const uint8_t* f = m_bytes.data() + at + 2;
                const bool snap = isSnap(f, n);
                if (excess && (pass == 0 ? snap : f[0] == xyz::Udp))
                {
                    excess = excess > n + 2 ? excess - n - 2 : 0;
                    ++(snap ? m_drops.snaps : m_drops.others);
                }
                else
                {
                    if (w != at)
                        memmove(m_bytes.data() + w, m_bytes.data() + at, n + 2);
                    w += n + 2;
                }
                at += n + 2;
            }
            m_bytes.resize(w);
        }
    }

    std::vector<uint8_t> m_bytes;
    Drops m_drops;
};

}

#endif
