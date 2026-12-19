#ifndef ROAM_RULESWIRE_H_
#define ROAM_RULESWIRE_H_

// The records of PlayerInfo, RaceRules and the race list's verdicts: a type, a length, fields; both sides pass over types
// they do not know, and a field past a record's end is 0 (docs/online-rules.md).

#include "chattext.h"
#include "racerules.h"
#include "relay.h"

#include <cstring>
#include <string>
#include <vector>

namespace roam { namespace rules
{

enum Record : uint8_t
{
    // Up.
    RecBuild = 1, RecCareer = 2, RecCar = 3, RecLobby = 4, RecListed = 5, RecResult = 6, RecDismissed = 7,
    // Down.
    RecVerdict = 32, RecNumbers = 33, RecCars = 34, RecGrips = 35,
};

// What a build takes of the server (RecBuild).
enum Feature : uint32_t
{
    FeatNumbers = 1, FeatCars = 2, FeatGrip = 4, FeatText = 8,
    FeatLoaner = 16,    // RV_LOANER and the host's car (LoanerCar)
};
const uint32_t FeatRace = FeatNumbers | FeatCars | FeatGrip;   // the same in every game of a race

const int HeadBytes  = 12;                              // PlayerInfo, RaceRules: kind, token, version (and the lobby)
const int RecordsMax = relay::MaxFrame - HeadBytes - 4;
const int ListedMax  = 48;

struct Build
{
    uint32_t    features = 0;
    uint8_t     set = 0;
    std::string language, version;
};
struct Listed
{
    uint32_t lobby = 0;
    uint8_t  flags = 0;                 // 1 a win counts, 2 the game knows the race
};

// A record's fields.
class Body
{
public:
    void u8(uint32_t v) { m_b.push_back(uint8_t(v)); }
    void u16(uint32_t v) { u8(v >> 8); u8(v); }
    void u32(uint32_t v) { u16(v >> 16); u16(v); }
    void f32(float v)
    {
        uint32_t u;
        memcpy(&u, &v, 4);
        u32(u);
    }
    void text(const std::string& s, size_t most)
    {
        const size_t n = s.size() < most ? s.size() : most;
        u8(uint32_t(n));
        m_b.insert(m_b.end(), s.begin(), s.begin() + long(n));
    }
    const std::vector<uint8_t>& bytes() const { return m_b; }

private:
    std::vector<uint8_t> m_b;
};

class Fields
{
public:
    Fields(const uint8_t* p, int n) : m_p(p), m_n(n) {}
    uint8_t u8() { return m_at < m_n ? m_p[m_at++] : (m_at = m_n, uint8_t(0)); }
    uint16_t u16()
    {
        const uint32_t a = u8();
        return uint16_t(a << 8 | u8());
    }
    uint32_t u32()
    {
        const uint32_t a = u16();
        return a << 16 | u16();
    }
    float f32()
    {
        const uint32_t u = u32();
        float v;
        memcpy(&v, &u, 4);
        return v;
    }
    std::string text(size_t most)
    {
        const int n = u8(), have = m_n - m_at < n ? m_n - m_at : n;
        const std::string s(reinterpret_cast<const char*>(m_p + m_at), size_t(have));
        m_at += have;
        return s.substr(0, most);
    }
    bool more() const { return m_at < m_n; }

private:
    const uint8_t* m_p;
    int            m_n, m_at = 0;
};

// False: it does not fit.
inline bool put(std::vector<uint8_t>& out, uint8_t type, const std::vector<uint8_t>& body)
{
    if (body.size() > 255 || out.size() + 2 + body.size() > size_t(RecordsMax))
        return false;
    out.push_back(type);
    out.push_back(uint8_t(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return true;
}

// Each record, up to a type 0; false: cut short.
template <class F> bool each(const uint8_t* p, int n, F f)
{
    int at = 0;
    for (; at < n && p[at]; at += 2 + p[at + 1])
        if (at + 2 > n || at + 2 + p[at + 1] > n)
            return false;
    const int end = at;
    for (at = 0; at < end; at += 2 + p[at + 1])
        f(p[at], Fields(p + at + 2, p[at + 1]));
    return true;
}

// A car type's name; anything else is dropped.
inline void typeName(const std::string& s, char out[RR_NAME])
{
    size_t n = 0;
    for (char c : s)
        if (n + 1 < RR_NAME && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '*'))
            out[n++] = c;
    memset(out + n, 0, size_t(RR_NAME) - n);
}

inline int upTo(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }

inline std::vector<uint8_t> buildBody(const Build& b)
{
    Body w;
    w.u32(b.features);
    w.u8(b.set);
    w.text(b.language, 16);
    w.text(b.version, 16);
    return w.bytes();
}

inline Build buildOf(Fields f)
{
    Build b;
    b.features = f.u32();
    b.set = f.u8();
    b.language = f.text(16);
    b.version = f.text(16);
    return b;
}

inline std::vector<uint8_t> careerBody(const RaceInfoCareer& c)
{
    Body w;
    w.u8(uint32_t(upTo(c.stage, 255)));
    w.u8(uint32_t(c.flags));
    w.u8(uint32_t(upTo(c.cars, RR_CARS)));
    w.u32(c.driven);
    return w.bytes();
}

inline RaceInfoCareer careerOf(Fields f)
{
    RaceInfoCareer c;
    c.stage = f.u8();
    c.flags = f.u8();
    c.cars = upTo(f.u8(), RR_CARS);
    c.driven = f.u32();
    return c;
}

// Empty but for the slot: no car there.
inline std::vector<uint8_t> carBody(int slot, const RaceInfoCar& c)
{
    Body w;
    w.u8(uint32_t(slot));
    if (!c.handle)
        return w.bytes();
    w.u32(c.handle);
    w.text(c.type, RR_NAME - 1);
    w.u16(uint32_t(upTo(c.rating, 0xFFFF)));
    w.u8(uint32_t(c.cls));
    w.u8(uint32_t(c.flags));
    w.u16(uint32_t(upTo(c.kg, 0xFFFF)));
    w.u16(uint32_t(upTo(c.kw, 0xFFFF)));
    w.u16(uint32_t(upTo(c.kmh, 0xFFFF)));
    w.u16(uint32_t(upTo(c.nitrous, 0xFFFF)));
    w.u8(RR_LEVELS);
    for (uint8_t level : c.level)
        w.u8(level);
    return w.bytes();
}

inline bool carOf(Fields f, int* slot, RaceInfoCar* c)
{
    memset(c, 0, sizeof(*c));
    c->cls = -1;
    *slot = f.u8();
    if (*slot >= RR_CARS)
        return false;
    c->handle = f.u32();
    if (!c->handle)
        return true;
    typeName(f.text(RR_NAME - 1), c->type);
    c->rating = f.u16();
    const int cls = int8_t(f.u8());
    c->cls = cls < -1 || cls > 3 ? -1 : cls;
    c->flags = f.u8();
    c->kg = f.u16();
    c->kw = f.u16();
    c->kmh = f.u16();
    c->nitrous = f.u16();
    const int levels = f.u8();
    for (int k = 0; k < levels && k < RR_LEVELS; ++k)
        c->level[k] = f.u8();
    return true;
}

// Empty: in none.
inline std::vector<uint8_t> lobbyBody(const RaceInfoLobby& l)
{
    Body w;
    if (!l.lobby)
        return w.bytes();
    w.u32(l.lobby);
    w.u32(l.race);
    w.u8(uint32_t(l.state));
    w.u8(uint32_t(l.mode));
    w.u8(uint32_t(upTo(l.stage, 255)));
    w.u8(uint32_t(upTo(l.laps, 255)));
    w.u8(uint32_t(upTo(l.heats, 255)));
    w.u8(uint32_t(l.flags));
    w.u8(uint32_t(l.slot));
    w.u32(l.handle);
    return w.bytes();
}

inline RaceInfoLobby lobbyOf(Fields f)
{
    RaceInfoLobby l;
    l.lobby = f.u32();
    l.race = f.u32();
    l.state = f.u8();
    l.mode = int8_t(f.u8());
    l.stage = f.u8();
    l.laps = f.u8();
    l.heats = f.u8();
    l.flags = f.u8();
    l.slot = f.u8();
    l.handle = f.u32();
    if (l.state > RI_TRIP)
        l.state = RI_NONE;
    if (rr_type(l.mode) < 0)
        l.mode = -1;
    if (l.slot >= RR_CARS)
        l.slot = -1;
    return l;
}

inline std::vector<uint8_t> listedBody(int part, const std::vector<Listed>& rows, size_t from, size_t to)
{
    Body w;
    w.u8(uint32_t(part));
    for (size_t k = from; k < to && k < rows.size(); ++k)
    {
        w.u32(rows[k].lobby);
        w.u8(rows[k].flags);
    }
    return w.bytes();
}

// A race whose event page was answered No.
inline std::vector<uint8_t> dismissedBody(uint32_t lobby)
{
    Body w;
    w.u32(lobby);
    return w.bytes();
}

inline std::vector<uint8_t> resultBody(const RaceInfoResult& r)
{
    Body w;
    w.u32(r.lobby);
    w.u32(r.race);
    w.u32(r.rules);
    w.u8(uint32_t(r.mode));
    w.u8(uint32_t(upTo(r.place, 255)));
    w.u16(uint32_t(upTo(r.rating, 0xFFFF)));
    w.f32(r.factor);
    w.f32(r.grip);
    w.u16(uint32_t(upTo(r.fps10, 0xFFFF)));
    w.u16(uint32_t(upTo(r.low10, 0xFFFF)));
    return w.bytes();
}

inline RaceInfoResult resultOf(Fields f)
{
    RaceInfoResult r;
    r.lobby = f.u32();
    r.race = f.u32();
    r.rules = f.u32();
    r.mode = int8_t(f.u8());
    r.place = f.u8();
    r.rating = f.u16();
    r.factor = rr_clamp(f.f32(), 0.f, 100.f, 0.f);
    r.grip = rr_clamp(f.f32(), 0.f, 100.f, 0.f);
    r.fps10 = f.u16();
    r.low10 = f.u16();
    return r;
}

inline std::vector<uint8_t> verdictBody(const RaceVerdict& v)
{
    Body w;
    w.u8(uint32_t(v.result));
    w.u8(uint32_t(v.flags));
    w.u8(uint32_t(v.mask));
    w.u8(uint32_t(v.weak));
    w.u8(uint32_t(v.def));
    w.u16(uint32_t(upTo(v.mine, 0xFFFF)));
    w.u16(uint32_t(upTo(v.of, 0xFFFF)));
    w.u8(uint32_t(upTo(v.stage, 255)));
    w.u32(v.key[0]);
    w.u32(v.key[1]);
    w.u32(v.notice[0]);
    w.u32(v.notice[1]);
    w.text(v.text, RV_TEXT - 1);
    return w.bytes();
}

inline RaceVerdict verdictOf(Fields f)
{
    RaceVerdict v;
    memset(&v, 0, sizeof(v));
    v.result = f.u8();
    if (v.result > RV_LOANER)
        v.result = RV_OTHER;
    v.flags = f.u8();
    v.mask = f.u8() & ((1 << RR_CARS) - 1);
    v.weak = f.u8() & ((1 << RR_CARS) - 1);
    v.def = int8_t(f.u8());
    if (v.def < -1 || v.def >= RR_CARS)
        v.def = -1;
    v.mine = f.u16();
    v.of = f.u16();
    v.stage = f.u8();
    v.key[0] = f.u32();
    v.key[1] = f.u32();
    v.notice[0] = f.u32();
    v.notice[1] = f.u32();
    const std::string text = chattext::clean(f.text(RV_TEXT - 1), RV_CHARS, RV_TEXT - 1);
    memcpy(v.text, text.data(), text.size());
    return v;
}

inline void factorBody(Body* w, const RaceFactor* f, int n, int* at)
{
    for (; *at < n && w->bytes().size() + 1 + strlen(f[*at].type) + 5 <= 255; ++*at)
    {
        w->text(f[*at].type, RR_NAME - 1);
        w->u8(f[*at].modes);
        w->f32(f[*at].value);
    }
}

inline void factorsOf(Fields f, RaceFactor* out, int* n)
{
    while (f.more() && *n < RR_FACTORS)
    {
        RaceFactor& r = out[*n];
        typeName(f.text(RR_NAME - 1), r.type);
        r.modes = f.u8();
        r.value = f.f32();
        if (r.type[0] && r.modes)
            ++*n;
    }
}

// False: they do not fit a frame with a verdict.
inline bool putNumbers(std::vector<uint8_t>& out, const RaceNumbers& n)
{
    Body w;
    w.u32(n.id);
    w.f32(n.up);
    w.f32(n.down);
    w.f32(n.share);
    w.f32(n.close);
    w.f32(n.close_drag);
    w.u8(n.modes);
    if (!put(out, RecNumbers, w.bytes()))
        return false;
    for (int k = 0; k < 2; ++k)
        for (int at = 0, count = k ? n.ngrips : n.ncars; at < count;)
        {
            Body b;
            factorBody(&b, k ? n.grip : n.car, count, &at);
            if (!put(out, k ? RecGrips : RecCars, b.bytes()))
                return false;
        }
    return true;
}

inline void numbersOf(Fields f, RaceNumbers* n)
{
    n->id = f.u32();
    n->up = f.f32();
    n->down = f.f32();
    n->share = f.f32();
    n->close = f.f32();
    n->close_drag = f.f32();
    n->modes = f.u8();
}

}}

#endif
