// Bayview Forever's Stage 6 settings; see bvf_settings.h.

#include "bvf_settings.h"

#include <cstdlib>

namespace ug2 { namespace bvf {

namespace
{

class Reader
{
public:
    explicit Reader(const Number& number) : m_number(number) {}

    bool flag(modreq::SettingId id) const { return m_number(id) != 0; }
    // The Virtual Garage, Covers and Unique Parts clamp what they read.
    int clamped(modreq::SettingId id, int lo, int hi) const
    {
        const double v = m_number(id);
        return v < lo ? lo : (v > hi ? hi : static_cast<int>(v));
    }
    // Endless Career takes its default (the shipped value) for a number out of its range.
    int ranged(modreq::SettingId id, int lo, int hi) const
    {
        const double v = m_number(id);
        return v >= lo && v <= hi ? static_cast<int>(v) : atoi(modreq::setting(id).shipped);
    }
    float decimal(modreq::SettingId id, float lo, float hi) const
    {
        const float v = static_cast<float>(m_number(id));
        return v >= lo && v <= hi ? v : static_cast<float>(atof(modreq::setting(id).shipped));
    }

private:
    const Number& m_number;
};

}

Stage6 readStage6(const Number& number, bool virtualGarage, bool endlessCareer, bool covers, bool uniqueParts)
{
    using namespace modreq;
    const Reader r(number);
    Stage6 s;
    s.virtualGarage = virtualGarage;
    s.endlessCareer = endlessCareer;
    s.covers = covers;
    // Bayview Forever 0.2.9 [Features] UniqueParts: needs EndlessCareer = 1 (its challenges follow Endless Career's rebuild)
    s.uniqueParts = uniqueParts && endlessCareer;

    s.pricesEnabled = r.flag(BvfVgPrices);
    const SettingId tiers[6] = { BvfVgStarter, BvfVgStarter, BvfVgStage2, BvfVgStage3, BvfVgStage4, BvfVgStage5 };
    for (int i = 0; i < 6; ++i)
        s.tierPrice[i] = r.clamped(tiers[i], 0, 9999999);
    s.rachelCars = r.flag(BvfVgRachelCars);
    s.rachelEvo = r.flag(BvfVgRachelEvo);

    const SettingId regions[Districts] = { BvfEcJacksonHeights, BvfEcCityCore, BvfEcBeaconHill, BvfEcCoalHarbor,
                                           BvfEcAirport };
    for (int d = 0; d < Districts; ++d)
        s.perDistrict[d] = r.ranged(regions[d], 0, 4);
    const SettingId scales[Groups] = { BvfEcCircuitScale, BvfEcUrlScale, BvfEcSprintScale, BvfEcDragScale,
                                       BvfEcDriftScale, BvfEcStreetXScale };
    const SettingId offsets[Groups] = { BvfEcCircuitOffset, BvfEcUrlOffset, BvfEcSprintOffset, BvfEcDragOffset,
                                        BvfEcDriftOffset, BvfEcStreetXOffset };
    s.lengthScale = r.ranged(BvfEcLengthScale, 25, 300);
    for (int g = 0; g < Groups; ++g)
    {
        s.groupScale[g] = r.ranged(scales[g], 25, 300);
        s.skillOffset[g] = r.ranged(offsets[g], -9, 9);
    }
    s.targetMinutes = r.decimal(BvfEcTargetMinutes, 1, 15);
    s.driftTargetMinutes = r.decimal(BvfEcDriftTargetMinutes, 0.5f, 15);
    s.circuitSpeed = r.decimal(BvfEcCircuitSpeed, 10, 100);
    s.speedwaySpeed = r.decimal(BvfEcSpeedwaySpeed, 10, 100);
    s.driftSpeed = r.decimal(BvfEcDriftSpeed, 5, 100);
    s.carLevel = r.ranged(BvfEcCarLevel, 0, 10);
    s.skill[0] = r.ranged(BvfEcEasy, 0, 9);
    s.skill[1] = r.ranged(BvfEcMedium, 0, 9);
    s.skill[2] = r.ranged(BvfEcHard, 0, 9);
    s.newTrackX = r.ranged(BvfEcNewTrackX, 0, 1) != 0;
    s.pickups = r.ranged(BvfEcPickups, 0, 1) != 0;
    s.pickupCash = r.ranged(BvfEcPickupCash, 0, 65535);
    s.pickupsPerWin = r.ranged(BvfEcPickupsPerWin, 0, 10);
    s.pickupSpacing = r.decimal(BvfEcPickupSpacing, 0, 1000);
    s.rewardPercent = r.ranged(BvfEcPrizePercent, 0, 1000);
    const SettingId prizes[Kinds] = { BvfEcCircuitPrize, BvfEcSprintPrize, BvfEcDragPrize, BvfEcDriftPrize,
                                      BvfEcStreetXPrize, BvfEcUrlPrize, BvfEcSponsorPrize, BvfEcSuvPrize };
    for (int k = 0; k < Kinds; ++k)
        s.rewardFixed[k] = r.ranged(prizes[k], 0, 1000000);
    s.growPerWin = r.ranged(BvfEcGrowPerWin, 0, 100);
    s.growMax = r.ranged(BvfEcGrowMax, 0, 1000);

    s.magazineEvery = r.clamped(BvfCoversMagazineWins, 0, 1000);
    s.dvdEvery = r.clamped(BvfCoversDvdWins, 0, 1000);
    s.maxWaiting = r.clamped(BvfCoversMaxWaiting, 1, 30);
    s.coverMessage = r.flag(BvfCoversMessage);
    // Bayview Forever 0.2.9 [Covers.Earn] MagazineChallenge: needs EndlessCareer = 1, else straight to the photo shoot
    s.magazineChallenge = r.flag(BvfCoversMagazineChallenge) && endlessCareer;
    s.cashPerStar = r.clamped(BvfCoversCashPerStar, 0, 3000);
    s.counter = r.clamped(BvfCoversCounter, 0, 2);

    s.outrunsPerPart = r.clamped(BvfUpOutrunsPerPart, 0, 1000);
    s.raceToShop = r.flag(BvfUpRaceToShop);
    s.partMessage = r.flag(BvfUpMessage);
    return s;
}

}}
