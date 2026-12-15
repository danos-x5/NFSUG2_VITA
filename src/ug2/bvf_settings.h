#ifndef UG2_BVF_SETTINGS_H_
#define UG2_BVF_SETTINGS_H_

// Bayview Forever's Stage 6 settings (Endless Career, Virtual Garage, Covers, Unique Parts) from the keys' values, with
// the ranges and fallbacks each of the mod's features applies to what it reads. No game access.

#include "../mods/setting.h"

#include <functional>

namespace ug2 { namespace bvf {

// Districts in the game's own code order (track info +0x7C): Jackson Heights, City Core, Beacon Hill, Coal Harbor,
// Airport.
const int Districts = 5;
// Race groups of the per-type keys: Circuit, URL, Sprint, Drag, Drift, StreetX.
const int Groups = 6;
// Payout kinds: Circuit, Sprint, Drag, Drift, StreetX, URL, Sponsor, SUV.
const int Kinds = 8;

struct Stage6
{
    bool virtualGarage = false, endlessCareer = false, covers = false, uniqueParts = false;

    bool pricesEnabled = true;
    int tierPrice[6] = { 10000, 10000, 20000, 35000, 50000, 75000 };   // by unlock stage; 0 and 1 are Starter
    bool rachelCars = true, rachelEvo = true;

    int perDistrict[Districts] = { 2, 2, 2, 2, 2 };
    int lengthScale = 100;
    int groupScale[Groups] = { 100, 100, 100, 100, 100, 100 };
    float targetMinutes = 4, driftTargetMinutes = 2.5f;
    float circuitSpeed = 45, speedwaySpeed = 50, driftSpeed = 20;
    int carLevel = 10;
    int skill[3] = { 3, 7, 9 };
    int skillOffset[Groups] = {};
    bool newTrackX = true;
    bool pickups = true;
    int pickupCash = 500, pickupsPerWin = 1;
    float pickupSpacing = 75;
    int rewardPercent = 100;
    int rewardFixed[Kinds] = { 0, 0, 0, 0, 0, 3000, 0, 0 };
    int growPerWin = 0, growMax = 100;

    int magazineEvery = 5, dvdEvery = 10, maxWaiting = 3;
    bool coverMessage = true, magazineChallenge = true;
    int cashPerStar = 500;
    int counter = 2;

    int outrunsPerPart = 7;
    bool raceToShop = true, partMessage = true;

    // Not in the ini: Unique Parts' and magazine challenges still go on the map while online stops Endless Career.
    bool challengesOnline = true;
};

// A key's value as the game uses it (bvf::number: a missing key is its shipped value).
typedef std::function<double(modreq::SettingId)> Number;

// The four switches are the [Features] values under [Vita] Enabled. Endless Career's numbers out of their range take
// the shipped value, the other features clamp, as the mod reads them; Unique Parts and the magazine challenge need
// Endless Career, as in the mod.
Stage6 readStage6(const Number& number, bool virtualGarage, bool endlessCareer, bool covers, bool uniqueParts);

}}

#endif /* !UG2_BVF_SETTINGS_H_ */
