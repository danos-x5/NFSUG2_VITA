// Stage 6 unique parts; see bvf_uniques.h.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_uniques.h"

#include <cstdio>

namespace ug2 { namespace bvf { namespace uniques {

// The game's 5 visual challenges in stage order; part slots as the pick screen asks the part database.
const VisualKind Visuals[VisualKinds] = {
    { 11, 9, "hood" }, { 13, -1, "rims" }, { 12, 0xc, "spoiler" }, { 62, -1, "vinyl" }, { 22, 6, "widebody kit" },
};

int category(int id)
{
    static const int map[11] = { -1, 3, 7, 5, 2, 1, 0, 8, 6, 4, 9 };
    return id >= 1 && id <= 10 ? map[id] : -1;
}

int visualKindOf(uint8_t partByte)
{
    for (int k = 0; k < VisualKinds; ++k)
        if (Visuals[k].id == partByte)
            return k;
    return -1;
}

namespace
{

int clampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

}

std::string State::text(const std::function<std::string(uint32_t)>& carName) const
{
    std::string out = "; Bayview Forever unique parts for \"" + profile + "\". Edit only while the game is closed.\n"
                      "; car <model hash> <outrun wins> <performance waiting> <visual waiting> <earned> <next visual:"
                      " 0 hood 1 rims 2 spoiler 3 vinyl 4 widebody>\n";
    char line[160];
    for (const Car& c : cars)
    {
        snprintf(line, sizeof(line), "car %08X %d %d %d %d %d ; %s\n", c.model, c.outruns, c.waitingPerformance,
                 c.waitingVisual, c.earned, c.nextVisual, carName ? carName(c.model).c_str() : "");
        out += line;
    }
    return out;
}

void State::parse(const std::string& text, int every)
{
    cars.clear();
    size_t at = 0;
    while (at < text.size())
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        unsigned model = 0;
        int o = 0, wp = 0, wv = 0, e = 0, nv = 0;
        const int got = sscanf(line.c_str(), "car %x %d %d %d %d %d", &model, &o, &wp, &wv, &e, &nv);
        if (got < 3 || cars.size() >= 64)
            continue;
        if (got < 6)
        {
            wv = 0;
            e = every > 0 ? o / every : 0;
            nv = 0;
        }
        Car c;
        c.model = model;
        c.outruns = clampInt(o, 0, 1000000);
        c.waitingPerformance = clampInt(wp, 0, Categories);
        c.waitingVisual = clampInt(wv, 0, MaxVisualWaiting);
        c.earned = clampInt(e, 0, 1000000);
        c.nextVisual = clampInt(nv, 0, VisualKinds - 1);
        cars.push_back(c);
    }
}

int State::index(uint32_t model, bool add)
{
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].model == model)
            return static_cast<int>(i);
    if (!add || !model || cars.size() >= 64)
        return -1;
    Car c;
    c.model = model;
    cars.push_back(c);
    return static_cast<int>(cars.size() - 1);
}

int State::outrunWon(uint32_t model, int every, int missing, bool visual)
{
    const int i = index(model, true);
    if (i < 0)
        return 0;
    Car& c = cars[i];
    ++c.outruns;
    if (every <= 0 || c.outruns % every)
        return 0;
    const bool performanceOk = c.waitingPerformance < missing;
    const bool visualOk = c.waitingVisual < MaxVisualWaiting && visual;
    const bool performanceTurn = c.earned % 2 == 0;
    int kind;
    if (performanceTurn)
        kind = performanceOk ? TypePerformance : (visualOk ? TypeVisual : 0);
    else
        kind = visualOk ? TypeVisual : (performanceOk ? TypePerformance : 0);
    if (!kind)
        return 0;
    ++c.earned;
    ++(kind == TypePerformance ? c.waitingPerformance : c.waitingVisual);
    return kind;
}

bool State::used(uint32_t model, int type, int visualKind)
{
    const int i = index(model, false);
    if (i < 0)
        return false;
    int& waiting = type == TypePerformance ? cars[i].waitingPerformance : cars[i].waitingVisual;
    if (waiting <= 0)
        return false;
    --waiting;
    if (type == TypeVisual && visualKind >= 0)
        cars[i].nextVisual = (visualKind + 1) % VisualKinds;
    return true;
}

int pickPerformance(const std::vector<const uint8_t*>& parts, const bool has[Categories])
{
    int best = -1, bestMissing = 0;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        int missing = 0;
        for (int k = 0; k < 3; ++k)
        {
            const int cat = category(parts[i][k]);
            missing += cat >= 0 && cat < Categories && !has[cat];
        }
        if (missing > bestMissing)
        {
            best = static_cast<int>(i);
            bestMissing = missing;
        }
    }
    return best;
}

}}}
