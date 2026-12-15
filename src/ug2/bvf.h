#ifndef UG2_BVF_H_
#define UG2_BVF_H_

// Bayview Forever 0.2.9 in the game: its settings as read at start-up, the online gate, its data folder and the
// shared hooks of its features. Off without scripts/BayviewForever.ini.

#include "../mods/bayviewforever/bayviewforever.h"
#include "../mods/setting.h"
#include "bvf_settings.h"
#include <cstdint>
#include <string>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace ug2 { namespace bvf {

// Every feature's settings, read once at start-up (configure).
struct Settings
{
    bool enabled = false;                                                   // [Vita] Enabled, the port's own
    bool virtualGarage = false, endlessCareer = false, covers = false;     // [Features], and enabled
    bool raceAi = false, uniqueParts = false, respawnAtGarage = false;
    float blockMinGap = 0, blockStartDelay = 0, blockDelay = 0;              // [RaceAI], clamped as the mod does
    float passClearGap = 0;
    bool blockPlayer = true, disableCatchUp = false;
    Stage6 stage6;                                                          // the Stage 6 features
};

// The settings from readModSettings' values.
Settings read();
// At start-up, after readModSettings and before the game runs: reads the settings and logs them once.
void configure(const std::string& gameFolder);
const Settings& settings();

// A key as the game uses it: the file's value; a missing key or file, the shipped value (the [Features] switches
// are off without the file: modrt::active).
double number(modreq::SettingId id);
inline bool on(modreq::SettingId id) { return number(id) != 0; }

// The online line: an online session starts (true) or ends (false); any thread.
void setOnlineSession(bool active);
bool onlineSession();
// [Features] EndlessCareer and no online session: Stage 6 is the mod's, else stock.
bool endlessCareerActive();

// A file in <game folder>/BayviewForever (ux0:data/NeedForSpeedUnderground2 or ux0:data/NFSU2), the folder
// created first.
std::string dataPath(const std::string& name);

// Career_OnEnterShop's one call (0x499497): hooks before and after the game's own, in the order added.
typedef void (*ShopHook)(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop);
void addShopHooks(ShopHook before, ShopHook after);
// The call switch's flag: some hook is added.
extern bool shopHooked;
// native::bvfEnterShop: the hooks; each leaves cpu as it found it.
void enterShopBefore(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop);
void enterShopAfter(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop);

}}

#endif
