// NFSU2 Unlimiter's ini keys, for the mod packages' installers; nothing on the Mods tab. Its release zip is its own
// download, fetched before any mod that needs it: the Body Shop icons are read from it.

#include "unlimiter.h"
#include "../mod.h"
#include <overlay.h>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <sys/stat.h>

namespace ug2 { namespace mods {

namespace
{

// NFSU2 Unlimiter 3.1.1.1337 Body Shop icons: the release's Binary\Textures\FrontB\FrontEndTextures, 128x64 DXT3
const char* const IconHashes[unlimiter::IconCount] = {
    "181afc5cc8a0452acb9c58476beea124dd122e80f5d7721cbc211bee24d6d610",
    "919e0534c9bac69ad766e19673e01b5211765b11f31e90c51bb576609c672738",
    "ca9b4f25e7490e3ec03e02b405717ef5aa78a846a4593a51956d2032c2a54f3a",
    "f0e87703c4f94f36f4d186ad5d30487cd59152b7bd9e22d220eeedc2d64b2ce0",
    "70a72e2602f861f29e04244f2d51285428159321a4cdac073d387f10a1a55011",
    "9c7fa6dc71395c4eee15471bdb11cff48da31d11159a3c790a02c9a9c1d2f69c",
    "eceae65dbe3c92fa067db586fb660603a89a284e600ac6291ca334871d3860d5",
    "50b455c775554d2dd0f453778ce535ccc069e83da75938a86f699f4e73b5f54e",
    "54825e2b2560c1d5e6c05bc7f916eeedbd370989e91adeab4991cc1d71f840d7",
    "6bf0c54eacf4abf7c7a2602bc5c9284866ec5c7434479557c85d85527fbc75ca",
};

bool mentions(const std::string& path, const char* part)
{
    for (size_t i = 0; i + strlen(part) <= path.size(); ++i)
        if (strncasecmp(path.c_str() + i, part, strlen(part)) == 0)
            return true;
    return false;
}

// Brought by any mod that ships the mod's data or settings file, or on in the settings file the game reads.
class UnlimiterComponent : public Mod
{
public:
    using Mod::Mod;

    // Hand-placed icons count as there, as the game reads them first.
    Status status(const std::string& gameFolder, Check check) const override
    {
        bool placed = true;
        for (const char* icon : unlimiter::Icons)
        {
            struct stat info;
            const std::string path = overlay::path(gameFolder, std::string(unlimiter::HandPlacedFolder) +
                                                   unlimiter::IconFolder + icon + ".dds");
            placed = placed && stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
        }
        return placed ? Status::Ready : Mod::status(gameFolder, check);
    }

    bool neededBy(const Mod* by, const std::string& gameFolder) const override
    {
        // NFSU2 Unlimiter 3.1.1.1337 Body Shop icons: its UnlimiterData and settings file only work with it
        if (by)
        {
            for (const Archive& a : by->download.archives)
                for (const FileLocation& f : a.files)
                    for (const std::string& path : { f.from, f.to })
                        if (mentions(path, "UnlimiterData/") || mentions(path, "NFSU2UnlimiterSettings.ini"))
                            return true;
            return false;
        }
        std::string value;
        return ini::get(pathIn(gameFolder, iniPath), unlimiter::MainSection, unlimiter::ExtraCustomizationKey, &value) &&
               atoi(value.c_str()) != 0;
    }
};

Download releaseZip()
{
    // NFSU2 Unlimiter 3.1.1.1337: the release of tag v3.1.1.1337, whose only asset is named v3.3.1.1337 (its ASI is
    // FileVersion 3.1.1.1337)
    Archive zip;
    zip.url = "https://github.com/nlgxzef/NFSU2Unlimiter/releases/download/v3.1.1.1337/NFSU2.Unlimiter.v3.3.1.1337.zip";
    zip.bytes = 1315406;
    zip.sha256 = "f0dd09098dcb0eaecfd61b15e9268445842692bcf6b4a1b5b6b50ee645ede12f";
    for (int i = 0; i < unlimiter::IconCount; ++i)
        zip.files.push_back({ std::string("Binary/Textures/FrontB/FrontEndTextures/") + unlimiter::Icons[i] + ".dds",
                              std::string(unlimiter::IconFolder) + unlimiter::Icons[i] + ".dds", 8320, IconHashes[i] });
    Download d;
    d.author = unlimiter::Author;
    d.from = "GitHub";
    d.archives.push_back(zip);
    d.unpackTo = unlimiter::DataFolder;
    d.version = unlimiter::Version;
    return d;
}

}

Mod& UnlimiterMod()
{
    // NFSU2 Unlimiter 3.1.1.1337 every key: its ini's keys in order, Init()'s defaults (RandomNameHook: the code reads
    // EnableRandomNameHook, so the ini's key is never found and the default 1 always applies)
    static UnlimiterComponent mod(
    {
        unlimiter::Name, unlimiter::Version, unlimiter::Author, unlimiter::IniPath,
        true,   // NFSU2 Unlimiter 3.1.1.1337 every key: set only by mod packages or by hand (user, 30 Nov)
    },
    {
        { "Main", "AllNewCarsInitiallyUnlocked", "0", false },
        { "Main", "AllNewCarsCanBeDrivenByAI", "0", false },
        { unlimiter::MainSection, unlimiter::ExtraCustomizationKey, "1", false },
        { "Main", "RandomNameHook", "1", false },
        { unlimiter::FixesSection, unlimiter::DisappearingWheelsFixKey, "1", false },
        { "Fixes", "WorldCrashFixes", "1", false },
        { unlimiter::FixesSection, unlimiter::CabinNeonFixKey, "1", false },
        { "Fixes", "RaceEngageDialogFix", "1", false },
        { unlimiter::FixesSection, unlimiter::FngFixKey, "1", false },
        { unlimiter::MiscSection, unlimiter::ExpandMemoryPoolsKey, "1", false, unlimiter::ExpandMemoryPoolsWhy },
        { "Misc", "ForceStockPartsOnAddOnOpponents", "0", false },
    },
    {},
    // NFSU2 Unlimiter 3.1.1.1337 Body Shop icons: kept in mods/unlimiter.data, never built into a mod folder
    Install::ModFolder, releaseZip());
    return mod;
}

}}
