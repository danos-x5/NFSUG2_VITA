// Honda S2000 (AP1) [Add-On] on the Mods tab and as a car pack: its download, kept in mods/s2000_ap1.data,
// its scripts' answers and settings file. Its patches: none of its own; NFSU2 Unlimiter's and Car Sound Tuner's.

#include "s2000_ap1.h"

namespace ug2 { namespace s2000_ap1 {

const std::vector<carpack::PinnedFile>& modFiles()
{
    static const std::vector<carpack::PinnedFile> files = {
        { "Binary/CarSoundData/CarTypeMapping/S2000.ini", 38, "a8aeaa300d1674671c98b5d50cd7762ba7598736f4d07161e6763f7aed18a1e7", 0 },
        { "Binary/CarTypeInfos/S2000.bin", 2192, "4910a05242958adc1af851eaf77fd064e890eeffbdabe1357c992188fefa150e", 0 },
        { "Binary/DBModelParts/S2000.bin", 48363, "43db00f4233fefd1345f4179f3bae8ebb76bede8d4af5e9d21231fd4c48c8a27", 0 },
        { "Binary/Menu.end", 256, "84b24c0d4c8ae95004a307a9f2a46a14178f7a62eed8c626f73aed3215cee2bf", -1 },
        { "Binary/S2000/GEOMETRY.BIN", 9254928, "3cc4227e9e550b3d804ca2733fecaf20a3df3d14f59584f68be8635a5963b221", 0 },
        { "Binary/S2000/PARTS_ANIMATIONS.BIN", 32608, "6088ed2a62d9df053b9e6eb66cb6a30f7df02a902a30e0ab8d49f3678092129b", 0 },
        { "Binary/S2000/TEXTURES.BIN", 916928, "c5aa2eb12eaed983380a0b33e6b154ccdd361a679df6117ac0e81e912edef2d9", 0 },
        { "Binary/S2000/VINYLS.BIN", 61548800, "da21fc0202fcb1f32991ea0b7adc9126280f87c28d37ac0880dc3b94206e7640", 0 },
        { "Binary/SecondaryLogo/SECONDARY_LOGO_S2000.dds", 16512, "cadec032db83c6825f998face96fffc72ff34cb84524a35c6c29ea0a2a6168c6", 0 },
        { "Binary/Setup.end", 1996, "e73200757dda3bc8022017693b9271669b7f18be04c1039bd10f2646b0f8e467", -1 },
        { "Binary/SlotOverrides/S2000_PART_WING_MIRROR.bin", 72, "0a9d7b7fb82b5940c97120868f6d0070bed647bf2f3a502b4c96bedbbfea304e", 0 },
        { "Binary/Uninstall/Uninstall.end", 1258, "7cd0d8108fffe661e39e02de139f70a75a74daf32ca9ae7f432be8d73950d955", -1 },
        { "Binary/UnlimiterData/S2000.ini", 49434, "37b14740a74fdda4be5e2d68994ad765f58d649f777354876054ac7e3c3ce9da", 0 },
        { "ModInstaller.end", 702, "87a371e4b9b03548349ef0762c510ddf5906efbfb3bacdb2cc7ed0b91e1d7789", -1 },
    };
    return files;
}

}}

namespace ug2 { namespace mods {

namespace
{

const char* const ModName = "Honda S2000 (AP1) [Add-On]";
const char* const State = "mods/s2000_ap1.ini";

const carpack::CarSwitch s_car(ModName, "Honda S2000 (AP1)", s2000_ap1::Name, State, s2000_ap1::Car,
                               s2000_ap1::Data);
const modreq::Setting s_unlocked(ModName, "Initially Unlocked", State, "Unlock", "InitiallyUnlocked",
                                 modreq::Kind::Bool, "0", "0", "0");

carpack::Pack describe()
{
    carpack::Pack p;
    p.name = s2000_ap1::Name;
    p.title = "Honda S2000";
    p.version = s2000_ap1::Version;
    p.cars = { s2000_ap1::Car };
    p.choices = { "Install Honda S2000 (AP1) [Add-On]", "Install Vanilla Quality S2000 Menu Logo" };
    p.launch = "ModInstaller.end";
    p.files = s2000_ap1::modFiles();
    p.keys = carpack::globalBKeys();
    p.settings.push_back(carpack::unlimiterSettings());
    // Honda S2000 (AP1) 2.0.1: deviation (docs/carpack.md#career-unlocks): its script copies no record; unlocks as RX8
    p.careerAs = { { s2000_ap1::Car, "RX8", true } };
    p.sharedBytes = 19600000;                  // non-car install bytes, at most: a host install, rounded up
    return p;
}

class Pack : public carpack::PackMod
{
public:
    Pack()
        : PackMod(
        { ModName, s2000_ap1::Version, "NFS2019", State },
        {   // https://nfsmods.xyz/mod/5291, 2.0.1: no ini of its own; mods/s2000_ap1.ini has the switches
            { "Cars", s2000_ap1::Car, "1", true },
            { "Unlock", "InitiallyUnlocked", "0", true },
        },
        {
            { S2000Car, modreq::SettingCount, HondaS2000,
              "Converted from UG1 and using Miata and Prostreet and Shift 2 Unleashed parts.", "1 installs the car", { "s2000_cars" }, &s_car,
              "Unlocks in career: Stage 4, with the Mazda RX-8. Initially Unlocked on: from the start. "
              "The car switched on downloads the pack into mods/s2000_ap1.data; Save installs it into "
              "mods/carpacks, with any other car pack's. Off: the game is stock and the files stay. Saves keep the "
              "car when it is switched off and give it back when it is on again." },
            { S2000Unlocked, modreq::SettingCount, HondaS2000,
              "Unlocks this car (if it's set as a racing car) from the beginning.",
              "1 unlocks the pack's car from the start", { "s2000_unlocked" }, &s_unlocked,
              "Off: the car unlocks with its career event (see the car). On: from the start, in career and Quick Race. "
              "A car a save already holds stays; Save needs no reinstall." },
        },
        {
            "Honda S2000 (AP1) [Add-On]",
            "NFS2019",
            "nfsmods.xyz",
            {
                {
                    "https://nfsmods.xyz/uploads/mods/5291/a7d7e3-S2K_ap1_v2.0.1.rar", "", "a7d7e3-S2K_ap1_v2.0.1.rar",
                    46260958, "c7b6f95b562e12f2fb422f87a07aa3452847683678b330059a44ebd2a6b74e40",
                    carpack::archiveFiles("S2K_ap1/", s2000_ap1::modFiles()),
                },
            },
            s2000_ap1::Data,
            carpack::installBytes(describe(), { s2000_ap1::Car }),
            s2000_ap1::Version,
        },
        describe())
    {
    }
};

}

Mod& HondaS2000Mod()
{
    static Pack mod;
    return mod;
}

}}

namespace ug2 { namespace s2000_ap1 {

const carpack::Pack& pack()
{
    return static_cast<const carpack::PackMod&>(mods::HondaS2000Mod()).pack();
}

}}
