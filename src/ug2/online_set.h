#ifndef UG2_ONLINE_SET_H_
#define UG2_ONLINE_SET_H_

// The online set (online_set.txt, compiled in): what online play needs of the version and the mod settings, the
// published oldest version and set, and the check. Shared by the launcher and the game; no platform calls.

#include <string>
#include <vector>

namespace ug2 { namespace online {

const char FileName[] = "online_set.txt";               // the last update check's values, in the game folder
const char ShippedPath[] = "app0:online_set.txt";       // this build's own copy in the VPK
const char RefusalText[] =
    "To activate online play close the game, go to the settings menu, and navigate to the 'Online' tab.";
// The old placeholder for our own server (never answers): treated as unset, so the Online tab pings nfsu2.xyz.
const char PlaceholderUsServer[] = "203.0.113.1:47210";
// Our server for Vita races and the Online tab's ping when the cfg names none (online_server_us's default).
// The free-roam server's port; 47210 on the same machine is the race server of the games up to 0.9.10.
const char DefaultUsServer[] = "85.155.184.174:47211";

enum class Need { Any, On, Off, Equal };

struct Rule
{
    std::string mod, version;       // "Extra Options", "5.1.0.1340"
    std::string name;               // the setting as the Mods tab names it
    std::string section, key;
    Need need = Need::Any;
    double value = 0;               // Equal
    int line = 0;
};

struct Rules
{
    int set = 0;
    std::string min;                // the oldest version that plays online with this set
    std::vector<Rule> rules;
};

bool parseRules(const std::string& text, Rules* out, std::string* error);
// This build's rules; empty with set 0 when the text does not parse.
const Rules& compiled();
const std::string& compiledError();

// Same letters and digits, ignoring case; the registry's name may have more in front.
bool sameMod(const std::string& ruleMod, const char* registryMod);
// The rule of this key, -1 none.
int find(const Rules& rules, const char* mod, const char* section, const char* key);

// The oldest online version and the set, as the update manifest publishes them.
struct Published
{
    std::string min;
    int set = 0;
};
// "min X.Y.Z" and "set N" lines; other lines are skipped. False unless both are there and valid.
bool parsePublished(const std::string& text, Published* out);
std::string publishedText(const Published& published);
// The saved file if valid, else the shipped copy, else this build's own values.
Published choose(const std::string& savedText, const std::string& shippedText);

// A rule's setting as the game would run it.
struct Value
{
    bool known = false;             // false: no such setting in this build, the rule is skipped
    bool present = false;           // the key is in the mod's file
    double number = 0;
    double absent = 0;              // what a key left out counts as
    bool filesMet = true;           // the setting's files are installed
};

// MAJOR.MINOR.PATCH, a "-suffix" (pre-release) ignored.
bool parseVersion(const std::string& text, int out[3]);
// -1, 0, 1; *ok false when either is not a version.
int compareVersions(const std::string& a, const std::string& b, bool* ok);

// Unmet requirements in rule order, update first; values by rule index (missing ones unknown).
std::vector<std::string> unmet(const Rules& rules, const Published& published, const char* version,
                               const std::vector<Value>& values);

// The car packs' combined install (mods/carpacks) as its stamp says.
struct PackStack
{
    bool live = false;              // complete, of this build's revision and conversion, and on
    bool outdated = false;          // complete, of another installer revision or file conversion
    std::vector<std::pair<std::string, int>> packs;    // name and installer revision, in install order
    std::vector<std::string> cars;  // the packs' stamped cars, upper case
};
// Car rows' needs: each car, every known pack's revision, order.
std::vector<std::string> packUnmet(const Rules& rules, const PackStack& stack,
                                   const std::vector<std::pair<std::string, int>>& sets);
const char PackOrderLine[] = "Car packs must be installed again in their standard order";
const char PackVersionLine[] = "Car packs must be installed again for this version";

}}

#endif
