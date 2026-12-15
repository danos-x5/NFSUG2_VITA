// Nissan Silvia (S15) [Add-On] on the Mods tab and as a car pack: its download, kept in mods/silvia_s15.data,
// its scripts' answers and settings file. Its patches: none of its own; NFSU2 Unlimiter's and Car Sound Tuner's.

#include "silvia_s15.h"

namespace ug2 { namespace silvia_s15 {

const std::vector<carpack::PinnedFile>& modFiles()
{
    static const std::vector<carpack::PinnedFile> files = {
        { "Binary/CarTypeInfos/SILVIA.bin", 2292, "c9d53310570786f4aaa3a62868a9dd2f79888828dfbe09581e77075342fa13fb", 0 },
        { "Binary/DBModelParts/SILVIA.bin", 35126, "98f026f94f3e4cc2b7c4cf724a231afd15a7679e7d8069497a4483de54e6781d", 0 },
        { "Binary/Language/Language.end", 2396, "5cb01ee025004332386660940d385b08673528e8916d341123d76b3825ee59e5", -1 },
        { "Binary/Menu.end", 268, "a28ddfa17d691ba6653fd83654f79cf58f25d14beff28213e19b3b5ac147416e", -1 },
        { "Binary/SILVIA/GEOMETRY.BIN", 9676816, "f85006854b9b6d2bbc1bdab4d6835c4ab55b36257a3f106b4044e63068551202", 0 },
        { "Binary/SILVIA/PARTS_ANIMATIONS.bin", 32608, "6e370e527204e67768673647f3471629ee91430e5b93b62ef16c66cfad930162", 0 },
        { "Binary/SILVIA/TEXTURES.BIN", 864640, "9146ae4fc499ed1aadf9a4b99857dc7cb3d74527176fa44cdfca59877945c45b", 0 },
        { "Binary/SILVIA/VINYLS.BIN", 14934656, "a5a158b20261a524d06c4328f9fde3549924f186e1102039302e6ed42795c9e4", 0 },
        { "Binary/SecondaryLogo/SECONDARY_LOGO_SILVIA.dds", 16512, "cc2f08b6f520c184835f60ce8d11880e4456919365380472f8b43b9891ac09ad", 0 },
        { "Binary/Setup.end", 1638, "7a2231f4fac0b5a6944ab088a9773f35c14449b3f4281cc9de32bcd4b535a70d", -1 },
        { "Binary/Uninstall/Language/Language.end", 2176, "3055ae52d0b20a26f8f5e3fee15ed37017c86e731ae116dd64b3626f4d899092", -1 },
        { "Binary/Uninstall/Uninstall.end", 1157, "9b6e5b2a4b7a3e8bb8d40ece1fb357729141d8df51ceebf507c8014579cbd02b", -1 },
        { "Binary/UnlimiterData/SILVIA.ini", 1914, "5260034a8bd14ffd1ebad204d87619815e31268a954eea9f90948572609969e2", 0 },
        { "ModInstaller.end", 702, "87a371e4b9b03548349ef0762c510ddf5906efbfb3bacdb2cc7ed0b91e1d7789", -1 },
    };
    return files;
}

}}

namespace ug2 { namespace mods {

namespace
{

const char* const ModName = "Nissan Silvia (S15) [Add-On]";
const char* const State = "mods/silvia_s15.ini";

const carpack::CarSwitch s_car(ModName, "Nissan Silvia (S15)", silvia_s15::Name, State, silvia_s15::Car,
                               silvia_s15::Data);
const modreq::Setting s_unlocked(ModName, "Initially Unlocked", State, "Unlock", "InitiallyUnlocked",
                                 modreq::Kind::Bool, "0", "0", "0");

carpack::Pack describe()
{
    carpack::Pack p;
    p.name = silvia_s15::Name;
    p.title = "Nissan Silvia";
    p.version = silvia_s15::Version;
    p.cars = { silvia_s15::Car };
    p.choices = { "Install Nissan Silvia [ADDON]", "Install Vanilla Quality Silvia Menu Logo" };
    p.launch = "ModInstaller.end";
    p.files = silvia_s15::modFiles();
    p.keys = carpack::globalBKeys();
    p.settings.push_back(carpack::unlimiterSettings());
    p.sharedBytes = 22100000;                  // non-car install bytes, at most: a host install, rounded up
    return p;
}

class Pack : public carpack::PackMod
{
public:
    Pack()
        : PackMod(
        { ModName, silvia_s15::Version, "Darknes & MatiTheMudkip", State },
        {   // https://nfsmods.xyz/mod/5585, 1.0: no ini of its own; mods/silvia_s15.ini has the switches
            { "Cars", silvia_s15::Car, "1", true },
            { "Unlock", "InitiallyUnlocked", "0", true },
        },
        {
            { SilviaCar, modreq::SettingCount, NissanSilvia,
              "This mod aims to faithfully recreate the Silvia S15 in the pure UG2 style.", "1 installs the car", { "silvia_cars" }, &s_car,
              "Unlocks in career: Stage 3, with the Toyota Supra. Initially Unlocked on: from the start. "
              "The car switched on downloads the pack into mods/silvia_s15.data; Save installs it into "
              "mods/carpacks, with any other car pack's. Off: the game is stock and the files stay. Saves keep the "
              "car when it is switched off and give it back when it is on again." },
            { SilviaUnlocked, modreq::SettingCount, NissanSilvia,
              "Unlocks this car (if it's set as a racing car) from the beginning.",
              "1 unlocks the pack's car from the start", { "silvia_unlocked" }, &s_unlocked,
              "Off: the car unlocks with its career event (see the car). On: from the start, in career and Quick Race. "
              "A car a save already holds stays; Save needs no reinstall." },
        },
        {
            "Nissan Silvia (S15) [Add-On]",
            "Darknes & MatiTheMudkip",
            "nfsmods.xyz",
            {
                {
                    "https://nfsmods.xyz/uploads/mods/5585/420489-Nissan_Silvia_Addon.rar", "",
                    "420489-Nissan_Silvia_Addon.rar",
                    23850678, "5500576f107d28447173e192e6929da8dbd5a0b11b6fca8883ac52fdf7ea2261",
                    carpack::archiveFiles("Nissan_Silvia_Addon/", silvia_s15::modFiles()),
                },
            },
            silvia_s15::Data,
            carpack::installBytes(describe(), { silvia_s15::Car }),
            silvia_s15::Version,
        },
        describe())
    {
    }
};

}

Mod& NissanSilviaMod()
{
    static Pack mod;
    return mod;
}

}}

namespace ug2 { namespace silvia_s15 {

const carpack::Pack& pack()
{
    return static_cast<const carpack::PackMod&>(mods::NissanSilviaMod()).pack();
}

}}
