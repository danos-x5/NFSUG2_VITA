// Bayview's Best on the Mods tab: its download, kept in mods/bayview.data, and which cars are installed and on. Its
// patches: none of its own; NFSU2 Unlimiter's.

#include "bayview.h"
#include "bayview_files.h"
#include <overlay.h>
#include <cstdlib>
#include <string>

namespace ug2 { namespace mods {

namespace
{

const char* const BayviewName = "'Bayview's Best' Car Pack";
const char* const BayviewFolder = "mods/bayview";
const char* const BayviewCars[] = { "GS300", "CIVICEG", "INFIFX45", "CORVETTEC5" };

// One car of the pack: on while chosen and installed; its data must be kept.
class BayviewCar : public modreq::Setting
{
public:
    BayviewCar(const char* name, const char* car)
        : Setting(BayviewName, name, BayviewFolder, "Cars", car, modreq::Kind::Bool, "0", "1", "0") {}

    bool requirementsMet(const std::string& gameFolder) const override { return bayviewData(gameFolder); }
    std::string requirementsString(const std::string&) const override
    {
        return "the pack's files must be in mods/bayview.data; switching a car on downloads them";
    }
};

const BayviewCar s_gs300("Lexus GS300", BayviewCars[0]);
const BayviewCar s_civic("Honda Civic Si EG6", BayviewCars[1]);
const BayviewCar s_fx45("Infiniti FX45", BayviewCars[2]);
const BayviewCar s_corvette("Chevrolet Corvette C5", BayviewCars[3]);
const modreq::Setting s_unlocked(BayviewName, "Initially Unlocked", BayviewFolder, "Unlock", "InitiallyUnlocked",
                                 modreq::Kind::Bool, "0", "0", "0");

// The archive's pinned files, unpacked for the installer.
std::vector<FileLocation> bayviewFiles()
{
    std::vector<FileLocation> files;
    for (const bayview::PinnedFile& f : bayview::modFiles())
        files.push_back({ std::string("Bayview's_Best_Car_Pack_v2.0.1/") + f.path, f.path, f.size, f.sha256 });
    return files;
}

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
        "mods/bayview. All cars off: the game is stock and the files stay. Saves keep a car that is switched off and "
        "give it back when it is on again.";
    static const std::string Notes[] = {
        "Unlocks in career: Stage 3, with the Lexus IS300. Initially Unlocked on: from the start." + Install,
        "Unlocks in career: from the start (with the Mazda Miata). Initially Unlocked: no change." + Install,
        "Unlocks in career: Stage 4, with the Infiniti G35. Initially Unlocked on: from the start." + Install,
        "Unlocks in career: Stage 5, with the Subaru Impreza WRX STi. Initially Unlocked on: from the start." +
            Install,
    };
    return Notes[id - BayviewGs300].c_str();
}

Feature car(Id id, const BayviewCar& setting)
{
    return { id, modreq::SettingCount, BayviewsBest,
             "This pack currently has the following cars: Lexus GS300, Honda Civic Si (EG6), Infiniti FX45 [SUV], "
             "Chevrolet Corvette (C5). All of the cars in this mod are hand modelled by me",
             "1 installs the car", { "bayview_cars" }, &setting, carNote(id) };
}

Feature unlocked()
{
    return { BayviewUnlocked, modreq::SettingCount, BayviewsBest,
             "Unlocks this car (if it's set as a racing car) from the beginning.",
             "1 unlocks the pack's cars from the start", { "bayview_unlocked" }, &s_unlocked,
             "One switch for all four cars, in career and Quick Race. Off: each car unlocks with its career event (the "
             "Civic EG is a starter car; see each car). On: all four from the start. Cars a save already holds stay; "
             "Save needs no reinstall." };
}

bool isCar(const Feature& feature)
{
    return feature.id >= BayviewGs300 && feature.id <= BayviewCorvette;
}

int bayviewBits(const overlay::Status& s)
{
    if (!s.complete || s.stamp.name != bayview::Name || s.stamp.version != bayview::Version)
        return 0;
    const overlay::Cars cars = overlay::stampCars(s.stamp);
    int bits = 0;
    for (int c = 0; c < 4; ++c)
        bits |= cars.count(BayviewCars[c]) ? 1 << c : 0;
    return bits;
}

}

Mod& BayviewsBestMod()
{
    static BayviewPack mod;
    return mod;
}

BayviewPack::BayviewPack()
    :   Mod(
    { BayviewName, bayview::Version, "moses", BayviewFolder },
    {   // https://nfsmods.xyz/mod/5196, v2.0.1: no ini of its own; mods/bayview.ini has the chosen cars
        { "Cars", "GS300", "1", true },
        { "Cars", "CIVICEG", "1", true },
        { "Cars", "INFIFX45", "1", true },
        { "Cars", "CORVETTEC5", "1", true },
        { "Unlock", "InitiallyUnlocked", "0", true },
    },
    {
        car(BayviewGs300, s_gs300),
        car(BayviewCivic, s_civic),
        car(BayviewFx45, s_fx45),
        car(BayviewCorvette, s_corvette),
        unlocked(),
    },
    Install::ModFolder,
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
                bayviewFiles(),
            },
        },
        BayviewData,
        bayviewWrites(),
        bayview::Version,
    })
{
}

Status BayviewPack::status(const std::string& gameFolder, Check check) const
{
    const Status files = Mod::status(gameFolder, check);
    return files == Status::Ready && overlay::status(gameFolder, bayview::Name).outdated ? Status::Outdated : files;
}

pf::TextFile BayviewPack::settingsFile(const std::string& gameFolder) const
{
    return bayviewInstalled(gameFolder) ? pf::TextFile::Readable : pf::TextFile::Missing;
}

State BayviewPack::read(const Feature& feature, const std::string& gameFolder) const
{
    const int cars = bayviewOn(gameFolder);
    State s;
    s.iniFound = cars != 0;
    s.keyFound = true;
    s.value = isCar(feature) ? (cars >> (feature.id - BayviewGs300)) & 1 : bayviewUnlocked(gameFolder, {});
    s.on = s.value != 0;
    return s;
}

std::string BayviewPack::notice(const Feature& feature, const std::string& gameFolder) const
{
    return isCar(feature) && (bayviewOutdated(gameFolder) >> (feature.id - BayviewGs300)) & 1
               ? "Installed by another version: off until Save rebuilds it." : "";
}

bool BayviewPack::met(const Feature& feature, const std::string& gameFolder, const Values& values) const
{
    if (!isCar(feature))
        return true;
    const int chosen = bayviewChosen(gameFolder, values);
    return chosen == 0 || chosen == bayviewInstalled(gameFolder) || bayviewData(gameFolder);
}

bool BayviewPack::changed(const std::string& gameFolder, const Values& values) const
{
    return bayviewChosen(gameFolder, values) != bayviewOn(gameFolder) ||
           bayviewUnlocked(gameFolder, values) != bayviewUnlocked(gameFolder, {});
}

uint64_t BayviewPack::buildBytes(const std::string& gameFolder, const Values& values) const
{
    const int chosen = bayviewChosen(gameFolder, values);
    if (chosen == 0 || chosen == bayviewInstalled(gameFolder))
        return 0;
    bool cars[bayview::CarCount];
    for (int c = 0; c < bayview::CarCount; ++c)
        cars[c] = (chosen >> c) & 1;
    return bayview::installBytes(cars);
}

int bayviewInstalled(const std::string& gameFolder)
{
    const overlay::Status s = overlay::status(gameFolder, bayview::Name);
    return s.installed() ? bayviewBits(s) : 0;
}

int bayviewOutdated(const std::string& gameFolder)
{
    const overlay::Status s = overlay::status(gameFolder, bayview::Name);
    return s.outdated ? bayviewBits(s) : 0;
}

int bayviewOn(const std::string& gameFolder)
{
    const overlay::Status s = overlay::status(gameFolder, bayview::Name);
    return s.usable() ? bayviewBits(s) : 0;
}

bool bayviewData(const std::string& gameFolder)
{
    return BayviewsBestMod().Mod::status(gameFolder, Check::Quick) == Status::Ready;
}

int bayviewChosen(const std::string& gameFolder, const Values& values)
{
    int cars = bayviewOn(gameFolder);
    for (auto& v : values)
        if (v.first >= BayviewGs300 && v.first <= BayviewCorvette)
        {
            const int bit = 1 << (v.first - BayviewGs300);
            cars = atof(v.second.c_str()) != 0 ? cars | bit : cars & ~bit;
        }
    return cars;
}

bool bayviewUnlocked(const std::string& gameFolder, const Values& values)
{
    for (auto& v : values)
        if (v.first == BayviewUnlocked)
            return atof(v.second.c_str()) != 0;
    return overlay::status(gameFolder, bayview::Name).unlocked;
}

}}
