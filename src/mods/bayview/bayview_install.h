#ifndef LAUNCHER_BAYVIEW_H_
#define LAUNCHER_BAYVIEW_H_

// Bayview's Best Car Pack 2.0.1 alone in the combined install mods/carpacks: the bytes headless Binary 2.8.3 writes,
// after pinned checks of the mod and the stock files (docs/bayview.md, docs/carpack.md).

#include "bayview_files.h"
#include "../carpack/carpack_install.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace bayview {

const char* const LaunchFile = "ModInstaller.end";

// The car's CarTypeInfos name, as in mods/bayview.ini.
const char* carKey(Car car);

// Binary key-list strings the install needs, in list order.
const std::vector<const char*>& listKeys();

// The pack as the combined installer runs it.
const carpack::Pack& pack();

typedef carpack::BaseFiles BaseFiles;
typedef carpack::GameFolder GameFolder;
using carpack::storedCase;

struct Options
{
    std::string gameFolder;     // mods/carpacks and mods/bayview.ini go here; nothing else is written
    std::string modRoot;        // the unpacked archive: ModInstaller.end and MODCARS
    BaseFiles* base = nullptr;  // null: the game folder's files
    bool cars[CarCount] = { true, true, true, true };
    bool unlocked = false;      // the cars' InitiallyUnlocked, in mods/bayview.ini
    std::string zipSha256 = "-";
    std::function<void(float fraction, const std::string& text)> progress;
    const std::atomic<bool>* abort = nullptr;
    bool removeDamaged = false; // a mod file failing its check is deleted from modRoot
    std::function<bool(const std::string& step, std::string* error)> fault;  // tests: false fails that step
    bin::Keys* keys = nullptr;  // tests: fresh keys with their own list; null: listKeys()
    bool corvetteWithImpreza = true;    // false: Binary's S5_URL_4 unlock of the Corvette (tests)
};

// The combined installer's options for these.
carpack::Options stackOptions(const Options& options);
// Checks needing no mod files: other mods, cars, stock files.
bool ready(const Options& options, std::string* error);
// Installs and swaps in; false: one reason, nothing changed.
bool install(const Options& options, std::string* error);
// Chooses the cars; installs only a set not installed.
bool update(const Options& options, std::string* error);

// Bayview's cars in a complete mods/carpacks of this build.
bool installed(const std::string& gameFolder, bool cars[CarCount]);

}}

#endif
