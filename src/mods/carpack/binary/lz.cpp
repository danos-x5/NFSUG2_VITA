// JDLZ and RAWW of the Binary port; HUFF in huff.cpp. The JDLZ encoder is ours, written against the decoder.
#include "lz.h"
#include <algorithm>

namespace ug2 { namespace bin {

bool unhuff(const uint8_t* data, size_t size, Bytes* out);

namespace {

uint32_t get32(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

bool unjdlz(const uint8_t* d, size_t size, Bytes* out)
{
    const uint32_t unpacked = get32(d + 8), total = get32(d + 12);
    if (total > size || total < 0x12)
        return false;
    out->assign(unpacked, 0);
    size_t n = 0, src = 0x12;
    long left = long(total) - 0x12;
    uint32_t f1 = d[0x10] | 0x100u, f2 = d[0x11] | 0x100u;
    while (left > 0)
    {
        if (f1 & 1)
        {
            if (src + 2 > total)
                return false;
            const uint32_t b0 = d[src], b1 = d[src + 1];
            uint32_t len, dist;
            if (f2 & 1)
            {
                len = (((b0 & 0xF0) << 4) | b1) + 3;
                dist = (b0 & 0xF) + 1;
            }
            else
            {
                dist = (((b0 & 0xE0) << 3) | b1) + 0x11;
                len = (b0 & 0x1F) + 3;
            }
            if (dist > n || len > unpacked - n)
                return false;
            uint8_t* o = out->data() + n;
            const uint8_t* from = o - dist;
            if (dist >= len)
                memcpy(o, from, len);
            else if (dist == 1)
                memset(o, *from, len);
            else
                for (uint32_t m = 0; m < len;)
                {
                    const uint32_t span = m + dist, c = std::min(span, len - m);
                    memcpy(o + m, o + m - span, c);
                    m += c;
                }
            n += len;
            f2 >>= 1;
            src += 2;
            left -= 2;
        }
        else
        {
            if (n < unpacked)
            {
                if (src >= total)
                    return false;
                (*out)[n++] = d[src++];
            }
            left -= 1;
        }
        f1 >>= 1;
        if (f1 == 1 && left > 0)
        {
            f1 = d[src++] | 0x100u;
            --left;
        }
        if (f2 == 1 && left > 0)
        {
            f2 = d[src++] | 0x100u;
            --left;
        }
    }
    return n == unpacked;
}

// JDLZ tokens: a match with a short distance (1-16) runs up to 4098 bytes, a long one (17-2064) up to 34.
const size_t MinLength = 3, ShortDistance = 16, ShortLength = 4098, LongDistance = 2064, LongLength = 34;
const int HashBits = 15, ChainDepth = 8;
const size_t InsertAll = 32;  // longer matches enter only their last ShortDistance positions

class Matcher
{
public:
    Matcher(const uint8_t* d, size_t n) : m_d(d), m_n(n), m_head(size_t(1) << HashBits, -1), m_prev(n, -1) {}

    // Leaves positions before p out of the chains.
    void skipTo(size_t p) { m_inserted = std::max(m_inserted, p); }

    // Longest match at i; len 0 when there is none of MinLength.
    void best(size_t i, size_t* len, size_t* dist)
    {
        while (m_inserted < i)
            insert(m_inserted++);
        *len = 0;
        *dist = 0;
        if (i + MinLength > m_n)
            return;
        const size_t whole = std::min(ShortLength, m_n - i);
        int depth = ChainDepth;
        for (int32_t c = m_head[hash(i)]; c >= 0 && depth-- > 0 && *len < whole; c = m_prev[c])
        {
            const size_t d = i - size_t(c);
            if (d > LongDistance)
                break;
            if (d > ShortDistance && *len >= LongLength)
                break;
            take(extend(i, d, d <= ShortDistance ? ShortLength : LongLength), d, len, dist);
        }
        if (*len < MinLength)
            *len = 0;
    }

private:
    uint32_t hash(size_t i) const
    {
        const uint32_t v = uint32_t(m_d[i]) << 16 | uint32_t(m_d[i + 1]) << 8 | m_d[i + 2];
        return (v * 2654435761u) >> (32 - HashBits);
    }
    void insert(size_t i)
    {
        if (i + MinLength > m_n)
            return;
        const uint32_t h = hash(i);
        m_prev[i] = m_head[h];
        m_head[h] = int32_t(i);
    }
    size_t extend(size_t i, size_t d, size_t cap) const
    {
        cap = std::min(cap, m_n - i);
        size_t l = 0;
        while (l + 8 <= cap)
        {
            uint64_t a, b;
            memcpy(&a, m_d + i + l, 8);
            memcpy(&b, m_d + i + l - d, 8);
            if (a != b)
                return l + size_t(__builtin_ctzll(a ^ b) >> 3);
            l += 8;
        }
        while (l < cap && m_d[i + l] == m_d[i + l - d])
            ++l;
        return l;
    }
    static void take(size_t l, size_t d, size_t* len, size_t* dist)
    {
        if (l > *len)
        {
            *len = l;
            *dist = d;
        }
    }
    const uint8_t* m_d;
    size_t m_n, m_inserted = 0;
    std::vector<int32_t> m_head, m_prev;
};

// Token writer: a flag byte follows the token that used its last bit, even the stream's last token.
class Tokens
{
public:
    explicit Tokens(Bytes& out) : m_out(out) {}
    void literal(uint8_t b)
    {
        m_out.push_back(b);
        ++m_used1;
        reload();
    }
    void match(size_t len, size_t dist)
    {
        m_out[m_flag1] |= uint8_t(1u << m_used1++);
        if (dist <= ShortDistance)
        {
            m_out[m_flag2] |= uint8_t(1u << m_used2);
            m_out.push_back(uint8_t(((len - 3) >> 8) << 4 | (dist - 1)));
            m_out.push_back(uint8_t(len - 3));
        }
        else
        {
            m_out.push_back(uint8_t(((dist - 17) >> 8) << 5 | (len - 3)));
            m_out.push_back(uint8_t(dist - 17));
        }
        ++m_used2;
        reload();
    }

private:
    // The game reads each new flag byte at once.
    void reload()
    {
        if (m_used1 == 8)
        {
            m_flag1 = m_out.size();
            m_out.push_back(0);
            m_used1 = 0;
        }
        if (m_used2 == 8)
        {
            m_flag2 = m_out.size();
            m_out.push_back(0);
            m_used2 = 0;
        }
    }
    Bytes& m_out;
    size_t m_flag1 = 0x10, m_flag2 = 0x11;
    int m_used1 = 0, m_used2 = 0;
};

}

bool packed(const uint8_t* data, size_t size)
{
    if (size < 0x10)
        return false;
    const uint32_t m = get32(data);
    return m == Raww || m == Jdlz || m == Huff || m == Comp;
}

bool unpack(const uint8_t* data, size_t size, Bytes* out)
{
    if (size < 0x10)
        return false;
    const uint32_t m = get32(data), unpacked = get32(data + 8);
    if (m == Raww)
    {
        if (unpacked > size - 0x10)
            return false;
        out->assign(data + 0x10, data + 0x10 + unpacked);
        return true;
    }
    if (m == Jdlz)
        return unjdlz(data, size, out);
    if (m == Huff)
        return unhuff(data, size, out);
    return false;
}

Bytes raww(const uint8_t* data, size_t size)
{
    Writer w;
    w.u32(Raww);
    w.u8(1);
    w.u8(0x10);
    w.u16(0);
    w.u32(uint32_t(size));
    w.u32(uint32_t(size + 0x10));
    w.bytes(data, size);
    return std::move(w.out());
}

} }

namespace ug2 { namespace bin {

Bytes jdlz(const uint8_t* data, size_t size)
{
    Bytes out(0x12, 0);
    const uint32_t head[2] = { Jdlz, 0x1002 }, unpacked = uint32_t(size);
    memcpy(&out[0], head, 8);
    memcpy(&out[8], &unpacked, 4);
    out.reserve(size / 4 + 0x20);
    Matcher m(data, size);
    Tokens t(out);
    size_t i = 0;
    while (i < size)
    {
        size_t len, dist;
        m.best(i, &len, &dist);
        if (len && len < LongLength && i + 1 < size)
        {
            size_t next, nextDist;
            m.best(i + 1, &next, &nextDist);
            if (next > len)
            {
                t.literal(data[i++]);
                continue;
            }
        }
        if (!len)
        {
            t.literal(data[i++]);
            continue;
        }
        t.match(len, dist);
        if (len > InsertAll)
            m.skipTo(i + len - ShortDistance);
        i += len;
    }
    const uint32_t total = uint32_t(out.size());
    memcpy(&out[12], &total, 4);
    return out;
}

} }
