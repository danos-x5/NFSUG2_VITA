#ifndef ROAM_RACEFEED_H_
#define ROAM_RACEFEED_H_

// The online menu's races on nfsu2.xyz: the hub's open lobbies, each with its host's advert once one is heard, and the
// adverts the hub did not list. Pure; menuapi.cpp and the host tests.

#include "xyzapi.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace roam { namespace racefeed
{

const float SameStartM = 10;        // m: a hub entry and an advert this near are one lobby

struct Row
{
    uint32_t      id = 0;           // the menu's: the race's, and which of its lobbies; never 0
    xyz::OpenRace race;             // the advert's where one was heard, with the hub's mate
    bool          hub = false, advert = false;
};

// The race and its lobby's place among that race's lobbies.
inline uint32_t rowId(uint32_t race, int nth)
{
    uint32_t h = race * 0x9e3779b1u ^ uint32_t(nth) * 0x85ebca77u;
    h ^= h >> 15;
    return h ? h : 1;
}

// Hub entries matched to adverts, then the unmatched adverts.
inline std::vector<Row> merge(const std::vector<xyz::OpenRace>& hub, const std::vector<xyz::OpenRace>& adverts)
{
    std::vector<Row> out;
    std::vector<bool> taken(adverts.size(), false);
    const auto near = [](const xyz::OpenRace& a, const xyz::OpenRace& b) {
        return a.race == b.race && std::fabs(a.x - b.x) <= SameStartM && std::fabs(a.y - b.y) <= SameStartM;
    };
    for (const xyz::OpenRace& h : hub)
    {
        Row r;
        r.race = h;
        r.hub = true;
        out.push_back(r);
    }
    for (const bool same : { true, false })
        for (Row& r : out)
            for (size_t k = 0; k < adverts.size() && !r.advert; ++k)
                if (!taken[k] && near(r.race, adverts[k]) && (!same || adverts[k].players == r.race.players))
                {
                    taken[k] = true;
                    const bool mate = r.race.mate;
                    r.race = adverts[k];
                    r.race.mate = mate || adverts[k].mate;
                    r.advert = true;
                }
    for (size_t k = 0; k < adverts.size(); ++k)
        if (!taken[k])
        {
            Row r;
            r.race = adverts[k];
            r.advert = true;
            out.push_back(r);
        }
    for (size_t i = 0; i < out.size(); ++i)
    {
        int nth = 0;
        for (size_t k = 0; k < i; ++k)
            nth += out[k].race.race == out[i].race.race;
        out[i].id = rowId(out[i].race.race, nth);
    }
    return out;
}

}}

#endif
