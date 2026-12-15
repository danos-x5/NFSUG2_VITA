// Acura Integra Type-R (DC2) [Add-On] on the Mods tab and as a car pack: its download, kept in mods/integra_dc2.data,
// its scripts' answers and settings file. Its patches: none of its own; NFSU2 Unlimiter's and Car Sound Tuner's.

#include "integra_dc2.h"

namespace ug2 { namespace integra_dc2 {

const std::vector<carpack::PinnedFile>& modFiles()
{
    static const std::vector<carpack::PinnedFile> files = {
        { "Binary/CarSoundData/CarTypeMapping/INTEGRA.ini", 36, "18292ac66194362397c694bd183d0906d933e588bd614d98bca7354f9262dc59", 0 },
        { "Binary/CarTypeInfos/INTEGRA.bin", 2292, "990eb9d9874bed8c2c1d336fa7e3dccf769a36e620712227eec72731466ae6e2", 0 },
        { "Binary/DBModelParts/INTEGRA.bin", 33480, "01edcd1e45bffaa03ca2469049c6c596c393e12236f86f8f9c994df311ccd4ab", 0 },
        { "Binary/INTEGRA/GEOMETRY.BIN", 5462928, "ed552e276afa9775fbd65e1dea2238df4a299bab8d54c0aa8b732c1c2688331a", 0 },
        { "Binary/INTEGRA/PARTS_ANIMATIONS.bin", 32608, "3ddf19f767f5d39634ca2c8719423497eb5c8e5cb9fe8598bd416a22df85f658", 0 },
        { "Binary/INTEGRA/TEXTURES.BIN", 644066, "2c84737db3e5a7996cf129eb52e78ec390a612f66a1d6636c948b55fefe7634a", 0 },
        { "Binary/INTEGRA/VINYLS.BIN", 54986503, "0c922bd9af55b8bbbf2396ba6b021de5631272a4e4999d8c90e5b2fcec78252c", 0 },
        { "Binary/Menu.end", 268, "bcd2d751d89d8837d4c4d47a29dbb19e4e68aead861df6e2d931b6acf6338d97", -1 },
        { "Binary/SecondaryLogo/SECONDARY_LOGO_INTEGRA.dds", 16512, "5ddd16ec6cad59ddba580b587a0258352d2ced289bf1d69427eb4aa42624e091", 0 },
        { "Binary/Setup.end", 1821, "e76a4033102271a9f7e2a7c135898849cee87e06dddb477dc816f4ca3d7e0da7", -1 },
        { "Binary/Uninstall/Uninstall.end", 1207, "1bc4311a38ac231b7c4fa2bdabe62cf53c715d9a25503f5d4d717fea558f56e6", -1 },
        { "Binary/UnlimiterData/INTEGRA.ini", 4278, "5949bba48005726b6bd3f5c303216a395f327834d7f209b123322680a4cf330b", 0 },
        { "ModInstaller.end", 702, "87a371e4b9b03548349ef0762c510ddf5906efbfb3bacdb2cc7ed0b91e1d7789", -1 },
    };
    return files;
}

}}

namespace ug2 { namespace mods {

namespace
{

const char* const ModName = "Acura Integra Type-R (DC2) [Add-On]";
const char* const State = "mods/integra_dc2.ini";

const carpack::CarSwitch s_car(ModName, "Acura Integra Type-R (DC2)", integra_dc2::Name, State, integra_dc2::Car,
                               integra_dc2::Data);
const modreq::Setting s_unlocked(ModName, "Initially Unlocked", State, "Unlock", "InitiallyUnlocked",
                                 modreq::Kind::Bool, "0", "0", "0");

carpack::Pack describe()
{
    carpack::Pack p;
    p.name = integra_dc2::Name;
    p.title = "Acura Integra Type-R";
    p.version = integra_dc2::Version;
    p.cars = { integra_dc2::Car };
    p.choices = { "Install Acura Integra Type-R [Add-On]", "Install Vanilla Quality Integra Menu Logo" };
    p.launch = "ModInstaller.end";
    p.files = integra_dc2::modFiles();
    p.keys = carpack::globalBKeys();
    p.settings.push_back(carpack::unlimiterSettings());
    p.sharedBytes = 19600000;                  // non-car install bytes, at most: a host install, rounded up
    return p;
}

class Pack : public carpack::PackMod
{
public:
    Pack()
        : PackMod(
        { ModName, integra_dc2::Version, "NFS2019", State },
        {   // https://nfsmods.xyz/mod/5185, 1.1.5: no ini of its own; mods/integra_dc2.ini has the switches
            { "Cars", integra_dc2::Car, "1", true },
            { "Unlock", "InitiallyUnlocked", "0", true },
        },
        {
            { IntegraCar, modreq::SettingCount, IntegraTypeR, "Converted from UG1 and using Civic and Prostreet parts",
              "1 installs the car", { "integra_cars" }, &s_car,
              "Unlocks in career: Stage 4, with the Mitsubishi 3000GT. Initially Unlocked on: from the start. "
              "The car switched on downloads the pack into mods/integra_dc2.data; Save installs it into "
              "mods/carpacks, with any other car pack's. Off: the game is stock and the files stay. Saves keep the "
              "car when it is switched off and give it back when it is on again." },
            { IntegraUnlocked, modreq::SettingCount, IntegraTypeR,
              "Unlocks this car (if it's set as a racing car) from the beginning.",
              "1 unlocks the pack's car from the start", { "integra_unlocked" }, &s_unlocked,
              "Off: the car unlocks with its career event (see the car). On: from the start, in career and Quick Race. "
              "A car a save already holds stays; Save needs no reinstall." },
        },
        {
            "Acura Integra Type-R (DC2) [Add-On]",
            "NFS2019",
            "nfsmods.xyz",
            {
                {
                    "https://nfsmods.xyz/uploads/mods/5185/76164f-Integra_Type-R.rar", "", "76164f-Integra_Type-R.rar",
                    39934211, "e1e49d37d411157ad30ef2caaefe8757ba4a56e586070ba9343401cd2984bf37",
                    carpack::archiveFiles("Integra_Type-R/", integra_dc2::modFiles()),
                },
            },
            integra_dc2::Data,
            carpack::installBytes(describe(), { integra_dc2::Car }),
            integra_dc2::Version,
        },
        describe())
    {
    }
};

}

Mod& IntegraTypeRMod()
{
    static Pack mod;
    return mod;
}

}}

namespace ug2 { namespace integra_dc2 {

const carpack::Pack& pack()
{
    return static_cast<const carpack::PackMod&>(mods::IntegraTypeRMod()).pack();
}

}}
