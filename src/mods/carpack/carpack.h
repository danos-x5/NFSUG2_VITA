#ifndef MODS_CARPACK_H_
#define MODS_CARPACK_H_

// Car packs of the combined install mods/carpacks: what describes a pack, the stock files, and a pack's Mods tab rows
// (docs/carpack.md).

#include "../mod.h"
#include <overlay_folder.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace carpack {

// A file an install may read, pinned by size and SHA-256.
struct PinnedFile
{
    const char* path;           // mod: relative to the unpacked archive's root; stock: to the game folder
    uint64_t size;
    const char* sha256;
    int car;                    // mod files: the car index whose install reads it, -1 for every install
};

// The stock US 1.2 files an install may read.
const std::vector<PinnedFile>& stockFiles();

struct SettingsLine
{
    std::string section, key, value;
};

// A settings file an install writes after the scripts.
struct SettingsFile
{
    std::string path;           // game-relative
    std::vector<SettingsLine> lines;
};

// A car whose career unlock takes a stock car's (a port deviation).
struct CareerAs
{
    std::string car, as;
    bool copy = false;                      // the pack's scripts give the car no record: copy_incareer after them
};

// What the installer needs of a pack.
struct Pack
{
    std::string name;                       // a CAR_SET of list.def: mods/<name>.ini and its stamp line
    std::string title;                      // in messages, "Bayview's Best"
    std::string version;
    std::vector<std::string> cars;          // CarTypeInfos names, by car index
    std::vector<std::string> questions;     // each car's endscript checkbox
    std::vector<std::string> declined;      // checkboxes always answered no
    std::vector<std::string> choices;       // taken in every combobox, the first one offered
    std::string launch;                     // the launch file, in the archive's root
    std::vector<std::string> skip;          // launch files neither loaded nor saved
    std::vector<PinnedFile> files;          // the archive's files the scripts may read
    std::vector<std::string> keys;          // Binary key-list strings it needs
    std::vector<SettingsFile> settings;
    std::vector<CareerAs> careerAs;         // after its scripts, in every GlobalB it saves
    uint64_t sharedBytes = 0;               // its install's non-car bytes, at most
};

// Binary key-list strings any install that saves GlobalB needs.
const std::vector<std::string>& globalBKeys();
// Unlimiter's settings file a pack with UnlimiterData writes: shipped values, DisappearingWheelsFix 0.
SettingsFile unlimiterSettings();
// A pack's pinned files in its archive, under its top folder.
std::vector<mods::FileLocation> archiveFiles(const std::string& top, const std::vector<PinnedFile>& files);

// What installing these cars of the pack writes, at most.
uint64_t installBytes(const Pack& pack, const overlay::Cars& cars);
// What a stack writes, at most: the largest shared part once, each pack's cars, growth per extra pack.
uint64_t stackBytes(const std::vector<std::pair<const Pack*, overlay::Cars>>& stack);
const uint64_t StackGrowthBytes = 1000000;  // shared files growing with a later pack's records and strings

// A car pack on the Mods tab: one switch per car, then Initially Unlocked; its kept archive in Download::unpackTo.
class PackMod : public mods::Mod
{
public:
    // Features in the pack's car order, then its Initially Unlocked row.
    PackMod(const mods::Info& info, std::vector<mods::IniKey> keys, std::vector<mods::Feature> features,
            mods::Download download, Pack pack);
    const Pack& pack() const { return m_pack; }
    // The feature's car index, or -1.
    int car(const mods::Feature& feature) const;
    bool unlockRow(const mods::Feature& feature) const;
    // Its cars from the Mods tab's values, else those on.
    overlay::Cars chosen(const std::string& gameFolder, const mods::Values& values) const;
    // Initially Unlocked from the Mods tab's values, else its state file's.
    bool unlocked(const std::string& gameFolder, const mods::Values& values) const;
    // Every pinned file of the kept archive with its size.
    bool data(const std::string& gameFolder) const;

    mods::Status status(const std::string& gameFolder, mods::Check check) const override;
    pf::TextFile settingsFile(const std::string& gameFolder) const override;
    mods::State read(const mods::Feature& feature, const std::string& gameFolder) const override;
    std::string notice(const mods::Feature& feature, const std::string& gameFolder) const override;
    bool met(const mods::Feature& feature, const std::string& gameFolder, const mods::Values& values) const override;
    bool changed(const std::string& gameFolder, const mods::Values& values) const override;
    uint64_t buildBytes(const std::string& gameFolder, const mods::Values& values) const override;
#ifdef NFSU_MOD_DOWNLOAD
    // carpack_install.cpp:
    bool ready(const std::string& gameFolder, const mods::Values& values, std::string* error) const override;
    bool build(const std::string& gameFolder, const mods::Values& values, const mods::Report& progress,
               const std::atomic<bool>& abort, std::string* error) const override;
#endif

private:
    Pack m_pack;
};

// One car's switch: on while chosen and installed; needs the pack's kept archive.
class CarSwitch : public modreq::Setting
{
public:
    CarSwitch(const char* mod, const char* name, const char* pack, const char* stateFile, const char* car,
              const char* data);
    bool requirementsMet(const std::string& gameFolder) const override;
    std::string requirementsString(const std::string& gameFolder) const override;

private:
    const char* m_pack;
    const char* m_data;
};

// The registered packs, in install order.
const std::vector<const PackMod*>& packs();
const PackMod* find(const std::string& name);

// Its cars in a complete mods/carpacks of this build.
overlay::Cars installed(const std::string& gameFolder, const std::string& pack);
// Its cars while mods/carpacks is on.
overlay::Cars on(const std::string& gameFolder, const std::string& pack);
// Its cars in an outdated or pre-carpacks install.
overlay::Cars outdated(const std::string& gameFolder, const std::string& pack);
// The port version that installed the packs: "version 0.9.9", or "0.9.8 or older" when none is recorded.
std::string installedBy(const std::string& gameFolder);
// Those of them the player had on (its state file): off until Save rebuilds them.
overlay::Cars lapsed(const std::string& gameFolder, const std::string& pack);

// The start-up screen's: every pack with lapsed cars.
struct Lapsed
{
    std::string by;                     // installedBy()
    std::vector<std::string> packs;     // titles, in install order
    std::vector<int> features;          // the cars' mods::Id
};
Lapsed lapsed(const std::string& gameFolder);

}}

#endif
