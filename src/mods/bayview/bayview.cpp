// Bayview's Best on the Mods tab and as a car pack: its download, kept in mods/bayview.data, its scripts' questions and
// settings file. Its patches: none of its own; NFSU2 Unlimiter's.

#include "bayview.h"
#include "bayview_install.h"
#include <string>

namespace ug2 { namespace mods {

namespace
{

const char* const BayviewName = "'Bayview's Best' Car Pack";
const char* const BayviewState = "mods/bayview.ini";
const char* const BayviewCars[] = { "GS300", "CIVICEG", "INFIFX45", "CORVETTEC5" };

const carpack::CarSwitch s_gs300(BayviewName, "Lexus GS300", bayview::Name, BayviewState, BayviewCars[0], BayviewData);
const carpack::CarSwitch s_civic(BayviewName, "Honda Civic Si EG6", bayview::Name, BayviewState, BayviewCars[1],
                                 BayviewData);
const carpack::CarSwitch s_fx45(BayviewName, "Infiniti FX45", bayview::Name, BayviewState, BayviewCars[2], BayviewData);
const carpack::CarSwitch s_corvette(BayviewName, "Chevrolet Corvette C5", bayview::Name, BayviewState, BayviewCars[3],
                                    BayviewData);
const modreq::Setting s_unlocked(BayviewName, "Initially Unlocked", BayviewState, "Unlock", "InitiallyUnlocked",
                                 modreq::Kind::Bool, "0", "0", "0");

// The install's bytes with every car.
uint64_t bayviewWrites()
{
    const bool all[bayview::CarCount] = { true, true, true, true };
    return bayview::installBytes(all);
}

// Each car's US career unlock, then our install note.
const char* carNote(Id id)
{
    static const std::string Install =
        " The first car switched on downloads the pack into mods/bayview.data; Save installs the chosen cars into "
        "mods/carpacks, with any other car pack's. All cars off: the game is stock and the files stay. Saves keep a "
        "car that is switched off and give it back when it is on again.";
    static const std::string Notes[] = {
        "Unlocks in career: Stage 3, with the Lexus IS300. Initially Unlocked on: from the start." + Install,
        "Unlocks in career: from the start (with the Mazda Miata). Initially Unlocked: no change." + Install,
        "Unlocks in career: Stage 4, with the Infiniti G35. Initially Unlocked on: from the start." + Install,
        "Unlocks in career: Stage 5, with the Subaru Impreza WRX STi. Initially Unlocked on: from the start." +
            Install,
    };
    return Notes[id - BayviewGs300].c_str();
}

Feature carFeature(Id id, const carpack::CarSwitch& setting)
{
    return { id, modreq::SettingCount, BayviewsBest,
             "This pack currently has the following cars: Lexus GS300, Honda Civic Si (EG6), Infiniti FX45 [SUV], "
             "Chevrolet Corvette (C5). All of the cars in this mod are hand modelled by me",
             "1 installs the car", { "bayview_cars" }, &setting, carNote(id) };
}

Feature unlockedFeature()
{
    return { BayviewUnlocked, modreq::SettingCount, BayviewsBest,
             "Unlocks this car (if it's set as a racing car) from the beginning.",
             "1 unlocks the pack's cars from the start", { "bayview_unlocked" }, &s_unlocked,
             "One switch for all four cars, in career and Quick Race. Off: each car unlocks with its career event (the "
             "Civic EG is a starter car; see each car). On: all four from the start. Cars a save already holds stay; "
             "Save needs no reinstall." };
}

int bits(const overlay::Cars& cars)
{
    int out = 0;
    for (int c = 0; c < bayview::CarCount; ++c)
        out |= cars.count(BayviewCars[c]) ? 1 << c : 0;
    return out;
}

carpack::Pack describe()
{
    carpack::Pack p;
    p.name = bayview::Name;
    p.title = "Bayview's Best";
    p.version = bayview::Version;
    p.cars.assign(BayviewCars, BayviewCars + bayview::CarCount);
    p.questions = { "Install Lexus GS300?", "Install Honda Civic Si (EG6)?", "Install Infiniti FX45?",
                    "Install Chevrolet Corvette (C5)?" };
    p.choices = { "Install Cars" };
    p.launch = bayview::LaunchFile;
    // Binary 2.8.3 Launch Files: deviation: not loaded or saved (closed BEST encoder; the mod changes nothing in it)
    p.skip = { "CARS\\IS300\\TEXTURES.BIN" };
    p.files = bayview::modFiles();
    for (const char* key : bayview::listKeys())
        p.keys.push_back(key);
    p.settings.push_back(carpack::unlimiterSettings());
    // Bayview's Best 2.0.1: deviation (user decision, 8 Dec 2026): CORVETTEC5 unlocks as IMPREZAWRX, not at S5_URL_4
    p.careerAs = { { "CORVETTEC5", "IMPREZAWRX" } };
    p.sharedBytes = bayview::SharedInstallBytes;
    return p;
}

}

Mod& BayviewsBestMod()
{
    static BayviewPack mod;
    return mod;
}

BayviewPack::BayviewPack()
    :   PackMod(
    { BayviewName, bayview::Version, "moses", BayviewState },
    {   // https://nfsmods.xyz/mod/5196, v2.0.1: no ini of its own; mods/bayview.ini has the chosen cars
        { "Cars", "GS300", "1", true },
        { "Cars", "CIVICEG", "1", true },
        { "Cars", "INFIFX45", "1", true },
        { "Cars", "CORVETTEC5", "1", true },
        { "Unlock", "InitiallyUnlocked", "0", true },
    },
    {
        carFeature(BayviewGs300, s_gs300),
        carFeature(BayviewCivic, s_civic),
        carFeature(BayviewFx45, s_fx45),
        carFeature(BayviewCorvette, s_corvette),
        unlockedFeature(),
    },
    {
        "Bayview's Best Car Pack",
        "moses",
        "MediaFire, via nfsmods.xyz",
        {
            {
                "https://www.mediafire.com/file/iqhv5jt6bao263n/Bayview%2527s_Best_Car_Pack_v2.0.1.zip/file",
                "https://download#.mediafire.com/*/iqhv5jt6bao263n/*",
                "Bayview's_Best_Car_Pack_v2.0.1.zip",
                72213412, "07b7242fb69e0804c71b55a083d710844527989c4fd252363fb27e301e009724",
                carpack::archiveFiles("Bayview's_Best_Car_Pack_v2.0.1/", bayview::modFiles()),
            },
        },
        BayviewData,
        bayviewWrites(),
        bayview::Version,
    },
    describe())
{
}

int bayviewInstalled(const std::string& gameFolder)
{
    return bits(carpack::installed(gameFolder, bayview::Name));
}

int bayviewOutdated(const std::string& gameFolder)
{
    return bits(carpack::outdated(gameFolder, bayview::Name));
}

int bayviewOn(const std::string& gameFolder)
{
    return bits(carpack::on(gameFolder, bayview::Name));
}

bool bayviewData(const std::string& gameFolder)
{
    return BayviewsBestMod().Mod::status(gameFolder, Check::Quick) == Status::Ready;
}

int bayviewChosen(const std::string& gameFolder, const Values& values)
{
    return bits(static_cast<const BayviewPack&>(BayviewsBestMod()).chosen(gameFolder, values));
}

bool bayviewUnlocked(const std::string& gameFolder, const Values& values)
{
    return static_cast<const BayviewPack&>(BayviewsBestMod()).unlocked(gameFolder, values);
}

}}

namespace ug2 { namespace bayview {

const char* carKey(Car car)
{
    static const char* const Keys[CarCount] = { "GS300", "CIVICEG", "INFIFX45", "CORVETTEC5" };
    return unsigned(car) < unsigned(CarCount) ? Keys[car] : "";
}

const carpack::Pack& pack()
{
    return static_cast<const mods::BayviewPack&>(mods::BayviewsBestMod()).pack();
}

}}
