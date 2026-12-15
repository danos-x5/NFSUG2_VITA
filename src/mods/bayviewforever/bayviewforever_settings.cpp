// Bayview Forever's settings, shared by the game and the launcher. Its game code: src/ug2/bvf*.cpp,
// src/ug2/native/bvf*.cpp, MOD_SWITCHES.

#include "bayviewforever.h"
#include "../setting.h"
#include <cstring>

namespace ug2 { namespace modreq {

namespace
{

// A key the game reads as shipped when the file leaves it out (user, 15 Dec 2026), as a new file has it. The port's
// [Vita] Enabled alone is off by default and when missing: nothing runs without it.
class Option : public Setting
{
public:
    Option(const char* name, const char* section, const char* key, Kind kind, const char* codeDefault,
           const char* shipped, const char* vanilla, double min = 0, double max = 1, double step = 1,
           std::vector<const char*> labels = {})
        : Setting(bvf::Name, name, bvf::IniPath, section, key, kind, codeDefault, shipped, vanilla, min, max, step,
                  labels)
    {
        if (strcmp(section, bvf::Vita))
            absent = fresh = shipped;
    }
};

const Kind B = Kind::Bool, I = Kind::Int, F = Kind::Float, E = Kind::Enum;

}

// Bayview Forever 0.2.9: code defaults from each feature's LoadSettings (main.cpp's kFeatures for [Features]), shipped
// values from its BayviewForever.ini, vanilla where a value leaves the game as it is (empty: none does). The debug,
// log and test keys are left out (user, 15 Dec 2026)
#define OPTION(id, ...) MOD_SETTING(Option, id, __VA_ARGS__)

using namespace bvf;

// Bayview Forever 0.2.9: the port's own switch of the whole mod (opt-in), kept in the mod's file; the PC ignores it
OPTION(BvfEnabled, "Bayview Forever", Vita, "Enabled", B, "0", "0", "0")
OPTION(BvfVirtualGarage, "Virtual Garage", Features, "VirtualGarage", B, "1", "1", "0")
OPTION(BvfEndlessCareer, "Endless Career", Features, "EndlessCareer", B, "1", "1", "0")
OPTION(BvfCovers, "Stage 6 Covers", Features, "Covers", B, "1", "1", "0")
OPTION(BvfRaceAi, "Racer AI Fixes", Features, "RaceAI", B, "1", "1", "0")
OPTION(BvfUniqueParts, "Stage 6 Unique Parts", Features, "UniqueParts", B, "1", "1", "0")
OPTION(BvfRespawnAtGarage, "Respawn at Garage", Features, "RespawnAtGarage", B, "0", "0", "0")

OPTION(BvfVgPrices, "Garage: Car Prices", VgPrices, "Enabled", B, "1", "1", "1")
OPTION(BvfVgStarter, "Garage: Starter Car Price", VgPrices, "Starter", I, "10000", "10000", "", 0, 9999999, 1000)
OPTION(BvfVgStage2, "Garage: Stage 2 Car Price", VgPrices, "Stage2", I, "20000", "20000", "", 0, 9999999, 1000)
OPTION(BvfVgStage3, "Garage: Stage 3 Car Price", VgPrices, "Stage3", I, "35000", "35000", "", 0, 9999999, 1000)
OPTION(BvfVgStage4, "Garage: Stage 4 Car Price", VgPrices, "Stage4", I, "50000", "50000", "", 0, 9999999, 1000)
OPTION(BvfVgStage5, "Garage: Stage 5 Car Price", VgPrices, "Stage5", I, "75000", "75000", "", 0, 9999999, 1000)
OPTION(BvfVgRachelCars, "Garage: Rachel's 350Z and RX-8", VgRachel, "Cars", B, "1", "1", "0")
OPTION(BvfVgRachelEvo, "Garage: Rachel's Evo", VgRachel, "Evo", B, "1", "1", "0")

OPTION(BvfEcJacksonHeights, "Endless: Jackson Heights Races", EcRegions, "JacksonHeights", I, "2", "2", "", 0, 4)
OPTION(BvfEcBeaconHill, "Endless: Beacon Hill Races", EcRegions, "BeaconHill", I, "2", "2", "", 0, 4)
OPTION(BvfEcCityCore, "Endless: City Core Races", EcRegions, "CityCore", I, "2", "2", "", 0, 4)
OPTION(BvfEcCoalHarbor, "Endless: Coal Harbor Races", EcRegions, "CoalHarbor", I, "2", "2", "", 0, 4)
OPTION(BvfEcAirport, "Endless: Airport Races", EcRegions, "Airport", I, "2", "2", "", 0, 4)
OPTION(BvfEcLengthScale, "Endless: Race Length %", EcLaps, "LengthScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcCircuitScale, "Endless: Circuit Length %", EcLaps, "CircuitScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcUrlScale, "Endless: URL Length %", EcLaps, "URLScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcStreetXScale, "Endless: Street X Length %", EcLaps, "StreetXScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcDriftScale, "Endless: Drift Length %", EcLaps, "DriftScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcSprintScale, "Endless: Sprint Length %", EcLaps, "SprintScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcDragScale, "Endless: Drag Length %", EcLaps, "DragScale", I, "100", "100", "", 25, 300, 5)
OPTION(BvfEcTargetMinutes, "Endless: Circuit and URL Minutes", EcLaps, "TargetMinutes", F, "4", "4", "", 1, 15, 0.5)
OPTION(BvfEcDriftTargetMinutes, "Endless: Drift Minutes", EcLaps, "DriftTargetMinutes", F, "2.5", "2.5", "", 0.5, 15,
       0.5)
OPTION(BvfEcCircuitSpeed, "Endless: Circuit Speed (m/s)", EcLaps, "CircuitSpeed", F, "45", "45", "", 10, 100, 1)
OPTION(BvfEcSpeedwaySpeed, "Endless: Speedway Speed (m/s)", EcLaps, "SpeedwaySpeed", F, "50", "50", "", 10, 100, 1)
OPTION(BvfEcDriftSpeed, "Endless: Drift Speed (m/s)", EcLaps, "DriftSpeed", F, "20", "20", "", 5, 100, 1)
OPTION(BvfEcCarLevel, "Endless: AI Car Level", EcAi, "CarLevel", I, "10", "10", "", 0, 10)
OPTION(BvfEcEasy, "Endless: AI Skill on Easy", EcAi, "Easy", I, "3", "3", "", 0, 9)
OPTION(BvfEcMedium, "Endless: AI Skill on Medium", EcAi, "Medium", I, "7", "7", "", 0, 9)
OPTION(BvfEcHard, "Endless: AI Skill on Hard", EcAi, "Hard", I, "9", "9", "", 0, 9)
OPTION(BvfEcCircuitOffset, "Endless: Circuit AI Skill +/-", EcAi, "CircuitOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcUrlOffset, "Endless: URL AI Skill +/-", EcAi, "URLOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcSprintOffset, "Endless: Sprint AI Skill +/-", EcAi, "SprintOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcDragOffset, "Endless: Drag AI Skill +/-", EcAi, "DragOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcDriftOffset, "Endless: Drift AI Skill +/-", EcAi, "DriftOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcStreetXOffset, "Endless: Street X AI Skill +/-", EcAi, "StreetXOffset", I, "0", "0", "", -9, 9)
OPTION(BvfEcNewTrackX, "Endless: X Icon for New Tracks", EcMap, "NewTrackX", B, "1", "1", "0")
OPTION(BvfEcPickups, "Endless: Money Pickups", EcPickups, "Enabled", B, "1", "1", "0")
OPTION(BvfEcPickupCash, "Endless: Cash per Pickup", EcPickups, "Cash", I, "500", "500", "", 0, 65535, 50)
OPTION(BvfEcPickupsPerWin, "Endless: Pickups per Win", EcPickups, "PerWin", I, "1", "1", "", 0, 10)
OPTION(BvfEcPickupSpacing, "Endless: Pickup Spacing (m)", EcPickups, "MinSpacing", F, "75", "75", "", 0, 1000, 5)
OPTION(BvfEcPrizePercent, "Endless: Prize %", EcRewards, "Percent", I, "100", "100", "", 0, 1000, 10)
OPTION(BvfEcCircuitPrize, "Endless: Circuit Prize", EcRewards, "Circuit", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcSprintPrize, "Endless: Sprint Prize", EcRewards, "Sprint", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcDragPrize, "Endless: Drag Prize", EcRewards, "Drag", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcDriftPrize, "Endless: Drift Prize", EcRewards, "Drift", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcStreetXPrize, "Endless: Street X Prize", EcRewards, "StreetX", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcSuvPrize, "Endless: SUV Prize", EcRewards, "SUV", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcUrlPrize, "Endless: URL Prize", EcRewards, "URL", I, "3000", "3000", "", 0, 1000000, 250)
OPTION(BvfEcSponsorPrize, "Endless: Sponsor Race Prize", EcRewards, "Sponsor", I, "0", "0", "", 0, 1000000, 250)
OPTION(BvfEcGrowPerWin, "Endless: Prize Growth per Win %", EcRewards, "GrowPerWin", I, "0", "0", "", 0, 100)
OPTION(BvfEcGrowMax, "Endless: Prize Growth Limit %", EcRewards, "GrowMax", I, "100", "100", "", 0, 1000, 10)

OPTION(BvfCoversMagazineWins, "Covers: Wins per Magazine", CoversEarn, "MagazineEveryWins", I, "3", "5", "0", 0, 1000)
OPTION(BvfCoversDvdWins, "Covers: Wins per DVD", CoversEarn, "DVDEveryWins", I, "10", "10", "0", 0, 1000)
OPTION(BvfCoversMaxWaiting, "Covers: Waiting per Car", CoversEarn, "MaxWaitingPerCar", I, "3", "3", "", 1, 30)
OPTION(BvfCoversMessage, "Covers: Text Message", CoversEarn, "Message", B, "1", "1", "0")
OPTION(BvfCoversMagazineChallenge, "Covers: Race to the Photographer", CoversEarn, "MagazineChallenge", B, "1", "1",
       "1")
OPTION(BvfCoversCashPerStar, "Covers: Cash per Star", CoversEarn, "CashPerStar", I, "500", "500", "0", 0, 3000, 100)
OPTION(BvfCoversCounter, "Covers: Version Counter", CoversViewer, "Counter", E, "2", "2", "0", 0, 2, 1,
       { "None", "Hidden", "Under Back" })

OPTION(BvfUpOutrunsPerPart, "Unique Parts: Outruns per Part", UniqueParts, "OutrunsPerPart", I, "10", "7", "0", 0,
       1000)
OPTION(BvfUpRaceToShop, "Unique Parts: Race to the Shop", UniqueParts, "RaceToShop", B, "1", "1", "1")
OPTION(BvfUpMessage, "Unique Parts: Text Message", UniqueParts, "Message", B, "1", "1", "0")

OPTION(BvfAiBlockMinGap, "Racer AI: Block Gap (m)", RaceAi, "BlockMinGap", F, "0", "30", "0", 0, 50, 1)
OPTION(BvfAiBlockStartDelay, "Racer AI: No Blocks at Start (s)", RaceAi, "BlockStartDelay", F, "0", "20", "0", 0, 120,
       1)
OPTION(BvfAiBlockDelay, "Racer AI: Block Delay (s)", RaceAi, "BlockDelay", F, "0", "1.5", "0", 0, 30, 0.5)
OPTION(BvfAiPassClearGap, "Racer AI: Pass Clearance (m)", RaceAi, "PassClearGap", F, "0", "5", "0", 0, 10, 0.5)
OPTION(BvfAiBlockPlayer, "Racer AI: May Block You", RaceAi, "BlockPlayer", B, "1", "1", "1")
OPTION(BvfAiDisableCatchUp, "Disable Catch-Up", RaceAi, "DisableCatchUp", B, "1", "0", "0")

}}
