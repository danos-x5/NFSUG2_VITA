// Endless Career; see bvf_endless.h.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_endless.h"
#include "bvf_store.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ug2 { namespace bvf { namespace endless {

namespace
{

template <typename T>
T get(const uint8_t* p, size_t offset)
{
    T value;
    memcpy(&value, p + offset, sizeof(T));
    return value;
}

template <typename T>
void put(uint8_t* p, size_t offset, T value)
{
    memcpy(p + offset, &value, sizeof(T));
}

enum Type { TCircuit, TSprint, TDrag, TDrift, TStreetX, TypeCount };
const char* const TypeNames[TypeCount] = { "circuit", "sprint", "drag", "drift", "street X" };
enum Group { GCircuit, GUrl, GSprint, GDrag, GDrift, GStreetX };

const int FirstCarrierStage = 2, MaxLaps = 10, MaxSkill = 9;

int typeOfFamily(int family)
{
    switch (family)
    {
    case tracks::Circuit:
    case tracks::Speedway: return TCircuit;
    case tracks::Sprint: return TSprint;
    case tracks::Drag: return TDrag;
    case tracks::DriftLot:
    case tracks::DriftHill: return TDrift;
    case tracks::StreetX: return TStreetX;
    default: return -1;
    }
}

int groupOfFamily(int family)
{
    switch (family)
    {
    case tracks::Circuit: return GCircuit;
    case tracks::Speedway: return GUrl;
    case tracks::Sprint: return GSprint;
    case tracks::Drag: return GDrag;
    case tracks::DriftLot:
    case tracks::DriftHill: return GDrift;
    default: return GStreetX;
    }
}

int clampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

std::string format(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char* f, ...)
{
    char line[512];
    va_list args;
    va_start(args, f);
    vsnprintf(line, sizeof(line), f, args);
    va_end(args);
    return line;
}

// The race fields a pick changes: cash, intro, outro, trigger name, legs, trigger, icon, opponents, leg count, hidden.
const struct { size_t at, size; } Changed[] = {
    { race::Intro, 6 }, { race::Legs, 16 }, { race::Trigger, 4 }, { race::Cash, 4 }, { race::Icon, 1 },
    { race::Opponents, 5 * race::OpponentSize }, { race::LegCount, 2 },
};

}

Endless::Endless(const Stage6& settings, std::vector<tracks::Variant> variants, Game game, uint32_t seed)
    : m_settings(settings), m_variants(std::move(variants)), m_game(std::move(game)), m_rng(seed ? seed : 1)
{
    for (int d = 0; d < Districts; ++d)
        for (int k = 0; k < m_settings.perDistrict[d]; ++k)
            m_slots.push_back(Slot{ d, Pick() });
    m_done.assign(m_variants.size(), false);
    m_wins.assign(m_variants.size(), 0);
    m_pickupDone.assign(256, false);
}

void Endless::log(const std::string& line) const
{
    if (m_game.log)
        m_game.log(line);
}

uint32_t Endless::random()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return m_rng;
}

int Endless::findVariant(int track, int reverse) const
{
    for (size_t v = 0; v < m_variants.size(); ++v)
        if (m_variants[v].track == track && m_variants[v].reverse == reverse)
            return static_cast<int>(v);
    return -1;
}

int Endless::typeOf(int behavior) const
{
    switch (behavior)
    {
    case 0: return TCircuit;
    case 1: return TSprint;
    case 2: return TStreetX;
    case 4: return TDrag;
    case 5: return TDrift;
    default: return -1;
    }
}

int Endless::kindOf(const uint8_t* r, uint8_t icon) const
{
    if (r[race::IsSuv])
        return KSuv;
    if (icon == 2)
        return KUrl;
    if (icon == 1)
        return KSponsor;
    switch (r[race::Behavior])
    {
    case 0: return KCircuit;
    case 1: return KSprint;
    case 2: return KStreetX;
    case 4: return KDrag;
    case 5: return KDrift;
    default: return -1;
    }
}

std::string Endless::raceName(int i) const
{
    const uint16_t at = get<uint16_t>(raceAt(i), race::Name);
    if (at >= m_stringsSize || !memchr(m_strings + at, 0, m_stringsSize - at))
        return "?";
    return m_strings + at;
}

bool Endless::setRaces(uint8_t* races, int count, const char* strings, int stringsSize)
{
    if (!races || count <= 0 || count > 4000 || !strings || stringsSize <= 0)
        return false;
    m_races = races;
    m_raceCount = count;
    m_strings = strings;
    m_stringsSize = stringsSize;
    m_carrier.assign(count, -1);
    m_original.assign(count, Original());
    int carriers[tracks::FamilyCount] = {};
    for (int i = 0; i < count; ++i)
    {
        const uint8_t* r = raceAt(i);
        const uint32_t trigger = get<uint32_t>(r, race::Trigger);
        const uint16_t triggerName = get<uint16_t>(r, race::TriggerName);
        if (trigger && triggerName && triggerName < stringsSize && memchr(strings + triggerName, 0, stringsSize - triggerName))
        {
            const char* name = strings + triggerName;
            bool known = false;
            for (const Marker& m : m_markers)
                known |= m.hash == trigger;
            // Prologue spots (CIRCUIT_*, EVENT_LOCATOR_*) show no map icon for a later race.
            if (!known && strncmp(name, "CIRCUIT_", 8) && strncmp(name, "EVENT_LOCATOR_", 14))
                m_markers.push_back(Marker{ trigger, triggerName });
        }
        const int kind = kindOf(r, r[race::Icon]), type = typeOf(r[race::Behavior]);
        if (kind < 0 || type < 0)
            continue;
        const bool final = get<uint32_t>(r, race::Key) == FinalRaceKey;
        if (r[race::Stage] == 5 && !final)
        {
            int& level = m_level[kind][r[race::Hidden] ? 1 : 0];
            level = std::max(level, get<int32_t>(r, race::Cash));
        }
        if (r[race::Stage] < FirstCarrierStage || final || get<uint32_t>(r, race::ForcedCar) || r[race::DriveToGps]
            || !r[race::LegCount])
            continue;
        int family = -1;
        for (const tracks::Variant& v : m_variants)
            if (v.track == get<uint16_t>(r, race::Legs))
                family = v.family;
        if (family < 0 || typeOfFamily(family) != type)
            continue;
        m_carrier[i] = family;
        ++carriers[family];
    }
    for (int k = 0; k < KindCount; ++k)
        if (!m_level[k][1])
            m_level[k][1] = m_level[k][0];
    std::string line = format("%d races, %u race spots; carriers:", count, unsigned(m_markers.size()));
    for (int f = 0; f < tracks::FamilyCount; ++f)
        line += format(" %s %d", tracks::FamilyNames[f], carriers[f]);
    log(line);
    return true;
}

void Endless::setPickups(uint8_t* pickups, int count)
{
    if (!pickups || count <= 0 || count > 256)
        return;
    m_pickups = pickups;
    m_pickupCount = count;
}

int Endless::status(const uint8_t* career, uint32_t key) const
{
    const int count = get<int32_t>(career, career::StatusCount);
    if (count < 0 || count > 384)
        return -1;
    for (int i = 0; i < count; ++i)
    {
        const uint8_t* e = career + career::Statuses + i * 8;
        if (get<uint32_t>(e, 0) == key)
            return e[6];
    }
    return -1;
}

// ---- Rotation -----------------------------------------------------------------------------------------------------

std::string Endless::rotationText() const
{
    std::string text = "# Bayview Forever Endless Career rotation, track ID + F/R. Deleting the file starts over.\n"
                       "# won <track> <wins>: the X icon shows until the first win\n"
                       "# done <track>: won in its district's current round\n"
                       "# pickup <index>: money pickup brought back in the current round\n";
    for (size_t v = 0; v < m_variants.size(); ++v)
        if (m_wins[v])
            text += format("won %d%c %u\n", m_variants[v].track, m_variants[v].reverse ? 'R' : 'F', m_wins[v]);
    for (size_t v = 0; v < m_variants.size(); ++v)
        if (m_done[v])
            text += format("done %d%c\n", m_variants[v].track, m_variants[v].reverse ? 'R' : 'F');
    for (size_t i = 0; i < m_pickupDone.size(); ++i)
        if (m_pickupDone[i])
            text += format("pickup %u\n", unsigned(i));
    return text;
}

void Endless::parseRotation(const std::string& text)
{
    m_done.assign(m_variants.size(), false);
    m_wins.assign(m_variants.size(), 0);
    m_pickupDone.assign(256, false);
    size_t at = 0;
    while (at < text.size())
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        int track = 0, count = 0, index = 0;
        char dir = 0;
        if (sscanf(line.c_str(), "done %d%c", &track, &dir) == 2)
        {
            const int v = findVariant(track, dir == 'R' ? 1 : 0);
            if (v >= 0)
            {
                m_done[v] = true;
                if (!m_wins[v])
                    m_wins[v] = 1;
            }
        }
        else if (sscanf(line.c_str(), "won %d%c %d", &track, &dir, &count) == 3)
        {
            const int v = findVariant(track, dir == 'R' ? 1 : 0);
            if (v >= 0 && count > 0)
                m_wins[v] = static_cast<uint16_t>(count > 60000 ? 60000 : count);
        }
        else if (sscanf(line.c_str(), "pickup %d", &index) == 1 && index >= 0 && index < 256)
            m_pickupDone[index] = true;
    }
}

void Endless::loadRotation(const std::string& profile)
{
    if (m_profileLoaded && profile == m_profile)
        return;
    m_profile = profile;
    m_profileLoaded = true;
    std::string text;
    const std::string name = store::safeName(profile);
    if (!m_root.empty() && !name.empty())
        store::readFile(m_root + "/endless-career/" + name + "/rotation.txt", &text);
    parseRotation(text);
    int won = 0, done = 0;
    for (size_t v = 0; v < m_variants.size(); ++v)
    {
        won += m_wins[v] > 0;
        done += m_done[v];
    }
    log(format("profile %s: %d tracks won, %d done in the current rounds", profile.c_str(), won, done));
}

void Endless::saveRotation() const
{
    const std::string name = store::safeName(m_profile);
    if (m_root.empty() || name.empty())
        return;
    const std::string path = m_root + "/endless-career/" + name + "/rotation.txt";
    if (!store::writeFile(path, rotationText()))
        log("could not write " + path);
}

// ---- Picks --------------------------------------------------------------------------------------------------------

const std::vector<Pick> Endless::picks() const
{
    std::vector<Pick> out;
    for (const Slot& s : m_slots)
        out.push_back(s.pick);
    return out;
}

std::vector<int> Endless::slotDistricts() const
{
    std::vector<int> out;
    for (const Slot& s : m_slots)
        out.push_back(s.district);
    return out;
}

bool Endless::raceInUse(int r) const
{
    for (const Slot& s : m_slots)
        if (s.pick.race == r)
            return true;
    return false;
}

bool Endless::variantInUse(int v) const
{
    for (const Slot& s : m_slots)
        if (s.pick.race >= 0 && s.pick.variant == v)
            return true;
    return false;
}

bool Endless::markerInUse(int m) const
{
    for (const Slot& s : m_slots)
        if (s.pick.race >= 0 && s.pick.marker == m)
            return true;
    return false;
}

int Endless::typeCount(int type, int district) const
{
    int n = 0;
    for (const Slot& s : m_slots)
        if (s.pick.race >= 0 && typeOfFamily(m_variants[s.pick.variant].family) == type
            && (district < 0 || s.district == district))
            ++n;
    return n;
}

bool Endless::carrierOk(int r, int family, bool suv) const
{
    if (m_carrier[r] != family || raceInUse(r))
        return false;
    const uint8_t* p = raceAt(r);
    return get<uint32_t>(p, race::Key) != m_lastWon && (suv || !p[race::IsSuv]);
}

bool Endless::candidate(int v, int district, bool suv) const
{
    if (m_variants[v].district != district || v == m_lastVariant || variantInUse(v))
        return false;
    for (int r = 0; r < m_raceCount; ++r)
        if (carrierOk(r, m_variants[v].family, suv))
            return true;
    return false;
}

int Endless::pickVariant(int district, bool suv)
{
    bool left = false, finished = false;
    for (size_t v = 0; v < m_variants.size(); ++v)
        if (m_variants[v].district == district)
            (m_done[v] ? finished : left) = true;
    if (!left && finished)
    {
        log(format("every %s track done: a new round there", tracks::DistrictNames[district]));
        for (size_t v = 0; v < m_variants.size(); ++v)
            if (m_variants[v].district == district)
                m_done[v] = false;
        saveRotation();
    }
    // Best first: a type the map lacks, a track not done this round, a type the district lacks.
    std::vector<int> best;
    int bestRank = 99;
    for (size_t v = 0; v < m_variants.size(); ++v)
    {
        if (!candidate(static_cast<int>(v), district, suv))
            continue;
        const int type = typeOfFamily(m_variants[v].family);
        const int rank = (typeCount(type, -1) ? 4 : 0) + (m_done[v] ? 2 : 0) + (typeCount(type, district) ? 1 : 0);
        if (rank < bestRank)
        {
            bestRank = rank;
            best.clear();
        }
        if (rank == bestRank)
            best.push_back(static_cast<int>(v));
    }
    return best.empty() ? -1 : best[random() % best.size()];
}

int Endless::pickCarrier(int family, bool suv)
{
    std::vector<int> options;
    for (int r = 0; r < m_raceCount; ++r)
        if (carrierOk(r, family, suv))
            options.push_back(r);
    return options.empty() ? -1 : options[random() % options.size()];
}

int Endless::nearestMarker(int v)
{
    int best = -1;
    float bestDistance = 0;
    for (size_t m = 0; m < m_markers.size(); ++m)
    {
        Marker& mk = m_markers[m];
        if (markerInUse(static_cast<int>(m)))
            continue;
        if (!mk.found && m_game.markerPosition)
            mk.found = m_game.markerPosition(mk.hash, &mk.x, &mk.y);
        if (!mk.found)
            continue;
        const float dx = mk.x - m_variants[v].x, dy = mk.y - m_variants[v].y, d = dx * dx + dy * dy;
        if (best < 0 || d < bestDistance)
        {
            best = static_cast<int>(m);
            bestDistance = d;
        }
    }
    return best;
}

int Endless::lapsFor(int v, int r) const
{
    const tracks::Variant& var = m_variants[v];
    const float scale = m_settings.lengthScale / 100.0f * (m_settings.groupScale[groupOfFamily(var.family)] / 100.0f);
    if (var.family == tracks::Circuit || var.family == tracks::Speedway)
    {
        const float speed = var.family == tracks::Circuit ? m_settings.circuitSpeed : m_settings.speedwaySpeed;
        return clampInt(static_cast<int>(m_settings.targetMinutes * 60 * scale * speed / var.length + 0.5f), 2, MaxLaps);
    }
    if (var.family == tracks::DriftLot)
        return clampInt(static_cast<int>(m_settings.driftTargetMinutes * 60 * scale * m_settings.driftSpeed / var.length
                                         + 0.5f), 1, MaxLaps);
    const uint8_t* legs = m_original[r].saved ? m_original[r].bytes + race::Legs : raceAt(r) + race::Legs;
    int laps = legs[3];
    if (laps > 1)
        laps = static_cast<int>(laps * scale + 0.5f);
    return clampInt(laps, 1, MaxLaps);
}

int32_t Endless::rewardFor(const uint8_t* r, int kind, int32_t own, bool hidden) const
{
    long long base = own;
    if (kind == KSponsor && !m_settings.rewardFixed[KSponsor])
    {
        // Paid like a normal race of its type: the sponsor payout itself is not a level.
        const int plain = kindOf(r, 0);
        if (plain >= 0 && plain != KSponsor)
        {
            kind = plain;
            own = 0;
            hidden = false;
        }
    }
    if (kind >= 0 && kind < KindCount)
    {
        if (hidden)
            own = 0;
        const int level = m_level[kind][0];
        base = m_settings.rewardFixed[kind] > 0 ? m_settings.rewardFixed[kind] : (own > level ? own : level);
    }
    long long total = 0;
    for (uint16_t w : m_wins)
        total += w;
    long long grow = total * m_settings.growPerWin;
    if (grow > m_settings.growMax)
        grow = m_settings.growMax;
    long long cash = base * m_settings.rewardPercent / 100 * (100 + grow) / 100;
    return static_cast<int32_t>(cash < 0 ? 0 : (cash > 10000000 ? 10000000 : cash));
}

void Endless::apply(const Pick& p)
{
    uint8_t* r = raceAt(p.race);
    Original& o = m_original[p.race];
    if (!o.saved)
    {
        memcpy(o.bytes, r, race::Size);
        o.saved = true;
    }
    const tracks::Variant& var = m_variants[p.variant];
    uint8_t legs[16] = {};
    memcpy(legs, &var.track, 2);
    legs[2] = var.reverse;
    legs[3] = static_cast<uint8_t>(p.laps);
    memcpy(r + race::Legs, legs, sizeof(legs));
    r[race::LegCount] = 1;
    put<uint32_t>(r, race::Trigger, m_markers[p.marker].hash);
    put<uint16_t>(r, race::TriggerName, m_markers[p.marker].name);
    const uint8_t icon = o.bytes[race::Icon];
    if (icon != 2)
        r[race::Icon] = m_settings.newTrackX ? (m_wins[p.variant] ? 3 : 1) : icon;
    put<int32_t>(r, race::Cash, rewardFor(r, kindOf(r, icon), get<int32_t>(o.bytes, race::Cash), o.bytes[race::Hidden] != 0));
    put<uint16_t>(r, race::Intro, 0);
    put<uint16_t>(r, race::Outro, 0);
    r[race::Hidden] = 0;
    const int offset = m_settings.skillOffset[groupOfFamily(var.family)];
    const int opponents = clampInt(static_cast<int8_t>(r[race::OpponentCount]), 0, 5);
    for (int n = 0; n < opponents; ++n)
    {
        uint8_t* op = r + race::Opponents + n * race::OpponentSize;
        op[2] = 0;
        op[3] = static_cast<uint8_t>(m_settings.carLevel);
        for (int d = 0; d < 3; ++d)
            op[8 + d] = static_cast<uint8_t>(clampInt(m_settings.skill[d] + offset, 0, MaxSkill));
    }
}

void Endless::restoreAll()
{
    int n = 0;
    for (int i = 0; i < m_raceCount; ++i)
    {
        Original& o = m_original[i];
        if (!o.saved)
            continue;
        for (const auto& c : Changed)
            memcpy(raceAt(i) + c.at, o.bytes + c.at, c.size);
        o.saved = false;
        ++n;
    }
    setPickupCash(false);
    if (n)
        log(format("%d races back as the game has them", n));
}

// ---- Money pickups ------------------------------------------------------------------------------------------------

void Endless::setPickupCash(bool endless)
{
    if (!m_pickups)
        return;
    if (endless && m_settings.pickups)
    {
        if (!m_pickupCashSet)
        {
            m_pickupCash.resize(m_pickupCount);
            for (int i = 0; i < m_pickupCount; ++i)
                m_pickupCash[i] = get<uint16_t>(m_pickups + i * PickupSize, 0);
        }
        for (int i = 0; i < m_pickupCount; ++i)
            put<uint16_t>(m_pickups + i * PickupSize, 0, static_cast<uint16_t>(m_settings.pickupCash));
        m_pickupCashSet = true;
    }
    else if (m_pickupCashSet)
    {
        for (int i = 0; i < m_pickupCount; ++i)
            put<uint16_t>(m_pickups + i * PickupSize, 0, m_pickupCash[i]);
        m_pickupCashSet = false;
    }
}

void Endless::returnPickup(uint8_t* career)
{
    if (!m_settings.pickups || !m_pickups)
        return;
    const auto available = [&](const uint8_t* p) {
        const int32_t value = get<int32_t>(p, 4);
        if (p[2] == 1)
            return get<int32_t>(career, career::Stage) > value;
        if (p[2] == 2)
            return status(career, static_cast<uint32_t>(value)) == 1;
        return true;
    };
    const auto collected = [&](const uint8_t* p) { return career[career::PickupFlags + p[3]] != 0; };
    const auto where = [&](const uint8_t* p, float* x, float* y) {
        return m_game.pickupPosition && m_game.pickupPosition(get<uint32_t>(p, 8), x, y);
    };
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<int> options;
        int taken = 0;
        for (int i = 0; i < m_pickupCount; ++i)
        {
            const uint8_t* p = m_pickups + i * PickupSize;
            if (!collected(p) || !available(p))
                continue;
            ++taken;
            float x, y;
            if (m_pickupDone[p[3]] || !where(p, &x, &y))
                continue;
            bool close = false;
            for (int j = 0; j < m_pickupCount && !close; ++j)
            {
                const uint8_t* q = m_pickups + j * PickupSize;
                float qx, qy;
                if (j == i || collected(q) || !available(q) || !where(q, &qx, &qy))
                    continue;
                close = (qx - x) * (qx - x) + (qy - y) * (qy - y) < m_settings.pickupSpacing * m_settings.pickupSpacing;
            }
            if (!close)
                options.push_back(i);
        }
        if (!options.empty())
        {
            const uint8_t* p = m_pickups + options[random() % options.size()] * PickupSize;
            career[career::PickupFlags + p[3]] = 0;
            m_pickupDone[p[3]] = true;
            if (m_game.rebuildLivePickups)
                m_game.rebuildLivePickups();
            log(format("money pickup %u is back ($%u)", p[3], get<uint16_t>(p, 0)));
            return;
        }
        if (!taken)
        {
            log("money pickups: none collected, none to bring back");
            return;
        }
        bool any = false;
        for (bool d : m_pickupDone)
            any |= d;
        if (pass || !any)
            break;
        log("money pickups: every one came back once, a new round");
        m_pickupDone.assign(256, false);
    }
    log("money pickups: every collected one is next to one that is out");
}

// ---- Steps --------------------------------------------------------------------------------------------------------

std::vector<int> Endless::afterRebuild(uint8_t* career, const std::string& profile, bool finished, bool suv, bool gated)
{
    std::vector<int> add;
    if (!m_races)
        return add;
    if (!finished || gated)
    {
        if (m_active)
            log(gated ? "online: Endless Career is off" : "career not finished in this profile: Endless Career is off");
        m_active = false;
        for (Slot& s : m_slots)
            s.pick = Pick();
        restoreAll();
        return add;
    }
    if (get<int32_t>(career, career::SpecialMode))
        return add;
    if (!m_active)
    {
        log("career finished: Endless Career is on");
        m_active = true;
        setPickupCash(true);
    }
    loadRotation(profile);
    bool first = true;
    for (Slot& s : m_slots)
    {
        Pick& p = s.pick;
        if (p.race >= 0 && !suv && raceAt(p.race)[race::IsSuv])
            p = Pick();
        if (p.race >= 0)
            continue;
        const int v = pickVariant(s.district, suv);
        if (v < 0)
            continue;
        const int m = nearestMarker(v);
        const int r = pickCarrier(m_variants[v].family, suv);
        if (m < 0 || r < 0)
            continue;
        p.race = r;
        p.variant = v;
        p.marker = m;
        p.laps = lapsFor(v, r);
        apply(p);
        if (first)
            log("new races (X: not won yet, O: repeat, U: URL):");
        first = false;
        const tracks::Variant& var = m_variants[v];
        const uint8_t icon = raceAt(r)[race::Icon];
        log(format("  %s %c %s %s %d%c x%d | %s at %s ($%d)", tracks::DistrictNames[s.district],
                   icon == 1 ? 'X' : (icon == 2 ? 'U' : 'O'), TypeNames[typeOfFamily(var.family)], var.name.c_str(),
                   var.track, var.reverse ? 'R' : 'F', p.laps, raceName(r).c_str(),
                   m_strings + m_markers[m].name, get<int32_t>(raceAt(r), race::Cash)));
    }
    for (const Slot& s : m_slots)
        if (s.pick.race >= 0)
            add.push_back(s.pick.race);
    return add;
}

bool Endless::beforeRaceWon(uint32_t key)
{
    m_won = Pick();
    m_wonDistrict = -1;
    if (!m_active || !m_races)
        return false;
    for (Slot& s : m_slots)
        if (s.pick.race >= 0 && get<uint32_t>(raceAt(s.pick.race), race::Key) == key)
        {
            m_won = s.pick;
            m_wonDistrict = s.district;
            s.pick = Pick();
        }
    m_lastWon = key;
    return m_won.race >= 0;
}

void Endless::afterRaceWon(uint8_t* career)
{
    if (m_won.race < 0)
        return;
    const tracks::Variant& var = m_variants[m_won.variant];
    log(format("won %s: %s %d%c x%d in %s", raceName(m_won.race).c_str(), var.name.c_str(), var.track,
               var.reverse ? 'R' : 'F', m_won.laps, tracks::DistrictNames[m_wonDistrict]));
    m_lastVariant = m_won.variant;
    m_done[m_won.variant] = true;
    if (m_wins[m_won.variant] < 60000)
        ++m_wins[m_won.variant];
    for (int k = 0; k < m_settings.pickupsPerWin; ++k)
        returnPickup(career);
    saveRotation();
    m_won = Pick();
}

bool Endless::sessionStarted(int raceIndex, uint8_t* session)
{
    if (!m_active)
        return false;
    for (const Slot& s : m_slots)
        if (s.pick.race >= 0 && s.pick.race == raceIndex)
        {
            session[4] = 0;     // replay
            session[2] = 1;     // pays
            return true;
        }
    return false;
}

}}}
