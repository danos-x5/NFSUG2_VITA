// Car lists in unlock order; see carorder.h.

#include "carorder.h"

#include <algorithm>
#include <utility>

namespace ug2 { namespace carorder {

namespace
{

typedef std::pair<uint32_t, uint32_t> Events;

Events eventsOf(const std::vector<Unlock>& unlocks, uint32_t car)
{
    for (const Unlock& u : unlocks)
        if (u.car == car)
            return Events(u.events[0], u.events[1]);
    return Events(0, 0);
}

uint32_t regionEvent(const Events& e, int region)
{
    return region ? e.second : e.first;
}

}

std::vector<int> partners(const std::vector<CarType>& types, const std::vector<Unlock>& unlocks, int region)
{
    std::vector<int> out(types.size(), -1);
    for (size_t a = 0; a < types.size(); ++a)
    {
        if (!types[a].added)
            continue;
        const Events mine = eventsOf(unlocks, types[a].hash);
        int same = -1, exact = -1;
        for (size_t s = 0; s < types.size(); ++s)
        {
            if (types[s].added || !types[s].racer)
                continue;
            const Events theirs = eventsOf(unlocks, types[s].hash);
            if (regionEvent(theirs, region) != regionEvent(mine, region))
                continue;
            same = int(s);
            if (theirs == mine)
                exact = int(s);
        }
        out[a] = exact >= 0 ? exact : same;
    }
    return out;
}

std::vector<int> ranks(const std::vector<CarType>& types, const std::vector<Unlock>& unlocks, int region)
{
    const std::vector<int> partner = partners(types, unlocks, region);
    std::vector<int> out(types.size(), 0);
    int next = 0;
    for (size_t s = 0; s < types.size(); ++s)
    {
        if (types[s].added)
            continue;
        out[s] = next++;
        for (size_t a = 0; a < types.size(); ++a)
            if (partner[a] == int(s))
                out[a] = next++;
    }
    for (size_t a = 0; a < types.size(); ++a)
        if (types[a].added && partner[a] < 0)
            out[a] = next++;
    return out;
}

std::vector<size_t> order(const std::vector<Entry>& entries)
{
    std::vector<size_t> out(entries.size()), stock;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        out[i] = i;
        if (entries[i].stock)
            stock.push_back(i);
    }
    std::vector<size_t> sorted = stock;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [&entries](size_t a, size_t b) { return entries[a].rank < entries[b].rank; });
    for (size_t k = 0; k < stock.size(); ++k)
        out[stock[k]] = sorted[k];
    return out;
}

}}
