#ifndef UG2_BVF_ENDLESS_H_
#define UG2_BVF_ENDLESS_H_

// Endless Career: after the career, races on every track and direction keep coming back, a district at a time. Works
// on host pointers to the game's race table, money pickups and career; the link (bvf_link.cpp) supplies the game calls.

#include "bvf_settings.h"
#include "bvf_tracks.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace bvf { namespace endless {

// GRace record (0x88 bytes).
namespace race {
const size_t Size = 0x88, Name = 0x00, Intro = 0x02, Outro = 0x04, TriggerName = 0x06, Key = 0x08, IsSuv = 0x0d,
             Behavior = 0x0f, Legs = 0x18, Trigger = 0x28, ForcedCar = 0x2c, Cash = 0x30, Icon = 0x34,
             DriveToGps = 0x35, Stage = 0x37, Opponents = 0x40, OpponentSize = 0x0c, OpponentCount = 0x7c,
             LegCount = 0x7e, Hidden = 0x7f;
}
// g_Career (0x85AD40) offsets.
namespace career {
const size_t SpecialMode = 0x0c08, Stage = 0x7af8, StatusCount = 0x7afc, Statuses = 0x7b00, Stage5Data = 0x78ec,
             PickupFlags = 0x8768, Session = 0x0d24;
}
const uint32_t FinalRaceKey = 0x04cce3e1;   // S5_CIRCUIT_36, the last race of the career
const size_t PickupSize = 12;

enum Kind { KCircuit, KSprint, KDrag, KDrift, KStreetX, KUrl, KSponsor, KSuv, KindCount };

// What the link does for the core.
struct Game
{
    // World position of a race marker (WorldTrigger_FindByHash), false when the world has none.
    std::function<bool(uint32_t hash, float* x, float* y)> markerPosition;
    // World position of a money pickup's trigger, false when unknown.
    std::function<bool(uint32_t hash, float* x, float* y)> pickupPosition;
    // Career_BuildLiveMoneyPickups.
    std::function<void()> rebuildLivePickups;
    std::function<void(const std::string&)> log;
};

struct Pick
{
    int race = -1, variant = -1, marker = -1, laps = 0;
};

class Endless
{
public:
    Endless(const Stage6& settings, std::vector<tracks::Variant> variants, Game game, uint32_t seed);

    // The race table and its strings (host pointers into guest memory); false if unusable.
    bool setRaces(uint8_t* races, int count, const char* strings, int stringsSize);
    void setPickups(uint8_t* pickups, int count);
    bool ready() const { return m_races != nullptr; }

    // The profile's rotation file: <root>/endless-career/<safe name>/rotation.txt.
    void setRoot(const std::string& root) { m_root = root; }

    // After Career_RebuildActiveEvents. career: host g_Career; finished: Career_IsFinished; gated: online, so stock.
    // Returns the races to add to the active list (their indices).
    std::vector<int> afterRebuild(uint8_t* career, const std::string& profile, bool finished, bool suvCar, bool gated);
    // Career_OnRaceWon, before (returns whether it is one of ours) and after the game paid.
    bool beforeRaceWon(uint32_t key);
    void afterRaceWon(uint8_t* career);
    // RaceSession_Init for race index: our races are fresh races, not replays.
    bool sessionStarted(int raceIndex, uint8_t* session);
    bool active() const { return m_active; }

    // Test and log access.
    const std::vector<tracks::Variant>& variants() const { return m_variants; }
    const std::vector<Pick> picks() const;
    std::vector<int> slotDistricts() const;
    int wins(int variant) const { return m_wins[variant]; }
    bool done(int variant) const { return m_done[variant]; }
    int carrierFamily(int race) const { return m_carrier[race]; }
    int level(int kind, bool hidden) const { return m_level[kind][hidden ? 1 : 0]; }
    int lapsFor(int variant, int race) const;
    int32_t rewardFor(const uint8_t* race, int kind, int32_t own, bool hidden) const;
    int kindOf(const uint8_t* race, uint8_t icon) const;
    void restoreAll();
    int findVariant(int track, int reverse) const;

    // Rotation file text, PC format.
    std::string rotationText() const;
    void parseRotation(const std::string& text);

private:
    struct Marker
    {
        uint32_t hash;
        uint16_t name;
        bool resolved = false, found = false;
        float x = 0, y = 0;
    };
    struct Original
    {
        bool saved = false;
        uint8_t bytes[race::Size];
    };
    struct Slot
    {
        int district;
        Pick pick;
    };

    uint8_t* raceAt(int i) const { return m_races + i * race::Size; }
    std::string raceName(int i) const;
    void log(const std::string& line) const;
    int typeOf(int behavior) const;
    int status(const uint8_t* career, uint32_t key) const;
    void loadRotation(const std::string& profile);
    void saveRotation() const;
    bool variantInUse(int v) const;
    bool raceInUse(int r) const;
    bool markerInUse(int m) const;
    int typeCount(int type, int district) const;
    bool carrierOk(int r, int family, bool suv) const;
    bool candidate(int v, int district, bool suv) const;
    int pickVariant(int district, bool suv);
    int pickCarrier(int family, bool suv);
    int nearestMarker(int v);
    void apply(const Pick& p);
    void setPickupCash(bool endless);
    void returnPickup(uint8_t* career);
    uint32_t random();

    Stage6 m_settings;
    std::vector<tracks::Variant> m_variants;
    Game m_game;
    uint32_t m_rng;
    std::string m_root;

    uint8_t* m_races = nullptr;
    int m_raceCount = 0;
    const char* m_strings = nullptr;
    int m_stringsSize = 0;
    std::vector<int> m_carrier;                 // family, -1 for none
    std::vector<Original> m_original;
    int m_level[KindCount][2] = {};
    std::vector<Marker> m_markers;

    uint8_t* m_pickups = nullptr;
    int m_pickupCount = 0;
    std::vector<uint16_t> m_pickupCash;
    bool m_pickupCashSet = false;

    std::vector<Slot> m_slots;
    bool m_active = false;
    uint32_t m_lastWon = 0;
    int m_lastVariant = -1;
    Pick m_won;
    int m_wonDistrict = -1;

    std::string m_profile;
    bool m_profileLoaded = false;
    std::vector<bool> m_done;
    std::vector<uint16_t> m_wins;
    std::vector<bool> m_pickupDone;
};

}}}

#endif /* !UG2_BVF_ENDLESS_H_ */
