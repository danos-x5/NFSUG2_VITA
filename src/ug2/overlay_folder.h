#ifndef UG2_OVERLAY_FOLDER_H_
#define UG2_OVERLAY_FOLDER_H_

// Mod folders under <game>/mods: switch, install stamp, status and the interruption-safe swap. No guest code; the
// launcher links it (docs/overlay.md).

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace ug2 { namespace overlay {

const char* const ModsFolder = "mods";                  // relative to the game folder
const char* const SwitchFile = "vita.ini";              // in the mod folder
const char* const SwitchSection = "Vita";
const char* const SwitchKey = "Enabled";
const char* const StampFile = "vita_install.txt";       // in the mod folder, written last by the installer
const char* const StagingSuffix = ".installing";        // mods/<name>.installing: the new files being staged
const char* const OldSuffix = ".old";                   // mods/<name>.old: the previous install during a swap
const char* const CarsSuffix = ".ini";                  // mods/<pack>.ini: a car pack's chosen cars
const char* const StackFolder = "carpacks";             // mods/carpacks: the car packs' combined install
const int StackRevision = 1;                            // the combined install's own; raised when its bytes change
const char* const DataSuffix = ".data";                 // mods/<name>.data: an installer's kept files, never a mod
const char* const DownloadsFolder = "downloads";        // mods/downloads: the player's zips, only ever read, never a mod
const char* const ReuseFile = "vita_reuse.txt";         // in a staging folder: files it takes from the live install
const char* const CheckedFile = "vita_checked.txt";     // files checked by SHA-256, with their size and time
const char* const StackFile = "vita_stack.txt";         // mods/carpacks: what a later pack's install starts from

struct StampEntry
{
    std::string path;                                   // relative, '/' separators, the game folder's case
    uint64_t size = 0;
};

typedef std::set<std::string> Cars;

// One car pack of the combined install.
struct StampPack
{
    std::string name;                                   // modreq::carSets' name
    std::string version;
    int revision = 0;                                   // its installer's
    std::string zip = "-";
    Cars cars;                                          // some, upper case
};

struct Stamp
{
    std::string name;
    std::string version;
    std::string zip = "-";                              // the archive's sha256 in hex, or "-"
    int revision = 0;                                   // the installer's, written when not 0
    std::string convert;                                // mods/carpacks' file conversion (carsound::ginConversion)
    std::string port;                                   // the port version that installed it; empty: 0.9.8 or older
    std::vector<StampPack> packs;                       // mods/carpacks only, in install order
    std::vector<StampEntry> files;
};

// Whether a mod folder's name is the player's folder's.
bool playerFolder(const std::string& name);
std::string modFolder(const std::string& gameFolder, const std::string& name);
std::string stagingFolder(const std::string& gameFolder, const std::string& name);
std::string oldFolder(const std::string& gameFolder, const std::string& name);

// Parses a stamp; false with the faulty line in error.
bool parseStamp(const std::string& text, Stamp* out, std::string* error);
std::string formatStamp(const Stamp& stamp);
bool readStamp(const std::string& folder, Stamp* out, std::string* error);
// Through a temporary file and a rename.
bool writeStamp(const std::string& folder, const Stamp& stamp);
// Every stamped file present with its size.
bool verify(const std::string& folder, const Stamp& stamp, std::string* error);
// Whether a stamp path is a port file (vita.ini, stamp, the installers' records).
bool portFile(const std::string& path);

// A file whose SHA-256 was checked, and its size and modification time then.
struct Checked
{
    std::string path;                                   // relative to the record's folder
    uint64_t size = 0;
    int64_t seconds = 0, nanoseconds = 0;
    std::string sha256;
};
// The folder's CheckedFile; empty when missing or damaged.
std::vector<Checked> readChecked(const std::string& folder);
bool writeChecked(const std::string& folder, const std::vector<Checked>& files);
// Size and modification time; false when not a file.
bool fileTime(const std::string& path, uint64_t* size, int64_t* seconds, int64_t* nanoseconds);
// Size and time as recorded with this SHA-256.
bool stillChecked(const std::vector<Checked>& record, const std::string& folder, const std::string& path,
                  uint64_t size, const std::string& sha256);

bool switchOn(const std::string& folder);
bool setSwitch(const std::string& folder, bool on);
// vita.ini's switch, or a complete stamp (mods/carpacks: packs' cars too).
bool on(const std::string& folder);
// A car pack's folder from before mods/carpacks: never on.
bool replacedFolder(const std::string& name);

// The stamped CARS/<car>/GEOMETRY.BIN, upper case.
Cars stampCars(const Stamp& stamp);
// A pack's stamped cars; none when not stamped.
Cars packCars(const Stamp& stamp, const std::string& pack);
std::string joinCars(const Cars& cars);
// The chosen cars and InitiallyUnlocked; false with why when missing or damaged.
bool readCars(const std::string& folder, Cars* cars, std::string* why, bool* unlocked = nullptr);
// Writes and checks them; false: the previous file is back.
bool writeCars(const std::string& folder, const Cars& cars, bool unlocked = false);

struct Status
{
    std::string name;
    bool present = false;       // the mod folder exists
    bool enabled = false;       // vita.ini [Vita] Enabled = 1, or no vita.ini (the stamp decides)
    bool leftovers = false;     // mods/<name>.installing or mods/<name>.old exists
    bool stamped = false;       // the stamp parses
    bool complete = false;      // every stamped file has its size
    bool carsBad = false;       // mods/carpacks: a pack's chosen cars are damaged or not the stamped ones
    bool outdated = false;      // mods/carpacks: a complete stamp of another installer revision or conversion
    bool replaced = false;      // replacedFolder
    bool carSet = false;        // mods/carpacks
    std::set<std::string> unlocked;     // mods/carpacks: packs whose state file says InitiallyUnlocked = 1
    Stamp stamp;
    std::string reason;         // why it is off; empty when it can be on
    bool usable() const { return reason.empty(); }
    // Complete and of this revision, on or dormant.
    bool installed() const { return present && enabled && !leftovers && complete && !outdated; }
};
Status status(const std::string& gameFolder, const std::string& name);

// Sorted mod folder names; leftovers and data folders left out.
std::vector<std::string> names(const std::string& gameFolder);
// Switched-on mod folders; true when more than one.
bool conflict(const std::string& gameFolder, std::vector<std::string>* names);

// Swaps a verified staging folder in for mods/<name>; keeps vita.ini.
bool swapIn(const std::string& gameFolder, const std::string& name, std::string* error);
// Moves ReuseFile's files in, keeping it; false when one is missing.
bool takeReused(const std::string& gameFolder, const std::string& name);
// Moves them back to the live install.
void returnReused(const std::string& gameFolder, const std::string& name);
// Finishes or undoes an interrupted swap; not during an install.
bool repair(const std::string& gameFolder, const std::string& name);
void repairAll(const std::string& gameFolder);
bool removeTree(const std::string& path);

}}

#endif /* !UG2_OVERLAY_FOLDER_H_ */
