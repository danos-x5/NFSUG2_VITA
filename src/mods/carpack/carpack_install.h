#ifndef MODS_CARPACK_INSTALL_H_
#define MODS_CARPACK_INSTALL_H_

// The combined install: each chosen car pack's Endscript run in install order over the previous one's files, staged in
// mods/carpacks.installing, checked for collisions and limits, then swapped in (docs/carpack.md).

#include "carpack.h"
#include "binary/keys.h"
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace carpack {

// The game files an install starts from, by game-relative path.
class BaseFiles
{
public:
    virtual ~BaseFiles() {}
    virtual bool exists(const std::string& path) = 0;
    virtual bool read(const std::string& path, bin::Bytes* out, std::string* error) = 0;
    // The path in the base's case; missing parts as given.
    virtual std::string stored(const std::string& path) = 0;
};

// A game folder's own files, matched case-insensitively.
class GameFolder : public BaseFiles
{
public:
    explicit GameFolder(const std::string& folder) : m_folder(folder) {}
    bool exists(const std::string& path) override;
    bool read(const std::string& path, bin::Bytes* out, std::string* error) override;
    std::string stored(const std::string& path) override;

private:
    std::string m_folder;
};

// A folder's existing path matching relative case-insensitively, or relative's case.
std::string storedCase(const std::string& folder, const std::string& relative);

// One pack of the stack and its chosen cars.
struct Choice
{
    const Pack* pack = nullptr;
    std::string modRoot;        // its unpacked archive
    overlay::Cars cars;         // none: the pack is not installed
    bool unlocked = false;      // its Initially Unlocked, in mods/<pack>.ini
    std::string zip = "-";      // the archive's SHA-256
    bin::Keys* keys = nullptr;  // tests: fresh keys with their own list; null: the pack's
};

struct Limits
{
    int carTypes = 127;         // Unlimiter's car count bytes are sign-extended imm8 operands
    int stockCars = 48;         // FEPlayerCarDB's stock car table
};

struct Options
{
    std::string gameFolder;     // mods/carpacks and mods/<pack>.ini go here; nothing else is written
    std::vector<Choice> packs;  // installed: the installed stack's order, new packs after in list.def's; not listed: none
    BaseFiles* base = nullptr;  // null: the game folder's files
    std::function<void(float fraction, const std::string& text)> progress;
    const std::atomic<bool>* abort = nullptr;
    bool removeDamaged = false; // a mod file failing its check is deleted from its modRoot
    std::function<bool(const std::string& step, std::string* error)> fault;  // tests: false fails that step
    bool careerOverrides = true;    // false: the packs' own career unlocks, as Binary writes them (tests)
    bool recordChecks = false;  // each modRoot keeps a record of its checked files (overlay::CheckedFile)
    bool parseOnce = true;      // each game file parsed once and serialised once; false: each pack's run (tests)
    bool givenOrder = false;    // tests: the packs in the order given, not the installed one then list.def's
    unsigned threads = 3;       // vinyl and model conversion threads; the launcher has 3 cores
    Limits limits;
};

// Checks needing no mod file: folders, cars, names, stock files.
bool ready(const Options& options, std::string* error);
// Installs and swaps in; false: one reason, nothing changed.
bool install(const Options& options, std::string* error);
// Chooses the cars; installs only a stack not installed.
bool update(const Options& options, std::string* error);

}}

#endif
