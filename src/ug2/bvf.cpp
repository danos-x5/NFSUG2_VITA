// Bayview Forever 0.2.9's settings, online gate, data folder and shop hooks; its features' game code is in bvf_*.cpp
// and native/bvf_*.cpp.

#include "bvf.h"
#include "mods_runtime.h"
#include "overlay.h"
#define MINI_CASE_SENSITIVE
#include "mini/ini.h"
#include <platform/log.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <vector>

namespace ug2 { namespace bvf {

namespace
{

Settings s_settings;
std::string s_gameFolder;
std::atomic<bool> s_online{ false };
std::vector<ShopHook> s_before, s_after;

float clamped(modreq::SettingId id, float lo, float hi)
{
    const float v = float(number(id));
    return v < lo ? lo : v > hi ? hi : v;
}

bool unported(const std::string& section)
{
    for (const char* prefix : UnportedSections)
        if (section.compare(0, strlen(prefix), prefix) == 0 && (prefix[strlen(prefix) - 1] == '.' || section == prefix))
            return true;
    return false;
}

// Unported and unknown keys: logged once, never used.
void logIgnored(const mINI::INIStructure& ini)
{
    std::string features, sections, unknown;
    int sectionKeys = 0;
    for (const auto& section : ini)
    {
        for (const auto& item : section.second)
        {
            const bool known = modreq::find(IniPath, section.first.c_str(), item.first.c_str()) != modreq::SettingCount;
            bool unportedSwitch = false;
            for (const char* key : Unported)
                unportedSwitch |= section.first == Features && item.first == key;
            if (known)
                continue;
            if (unportedSwitch)
                features += (features.empty() ? "" : ", ") + item.first + " = " + item.second;
            else if (unported(section.first))
            {
                if (sections.find("[" + section.first + "]") == std::string::npos)
                    sections += (sections.empty() ? "[" : ", [") + section.first + "]";
                ++sectionKeys;
            }
            else
                unknown += (unknown.empty() ? "[" : ", [") + section.first + "] " + item.first;
        }
    }
    if (!features.empty() || sectionKeys)
        pf::logInfo("mods: %s %s: not on the Vita, ignored: [Features] %s; %d keys in %s", Name, Version,
                    features.empty() ? "none" : features.c_str(), sectionKeys,
                    sections.empty() ? "no section" : sections.c_str());
    if (!unknown.empty())
        pf::logInfo("mods: %s %s: unknown keys, ignored: %s", Name, Version, unknown.c_str());
}

}

double number(modreq::SettingId id)
{
    // Bayview Forever 0.2.9 every key: deviation (user, 15 Dec 2026): a missing key is its shipped value
    return modrt::installed(IniPath) ? modrt::value(id) : atof(modreq::setting(id).shipped);
}

Settings read()
{
    using namespace modreq;
    Settings s;
    // Bayview Forever 0.2.9 [Features]: each switch as the game reads it (missing: shipped), only under [Vita] Enabled
    s.enabled = modrt::active(BvfEnabled);
    s.virtualGarage = s.enabled && modrt::active(BvfVirtualGarage);
    s.endlessCareer = s.enabled && modrt::active(BvfEndlessCareer);
    s.covers = s.enabled && modrt::active(BvfCovers);
    s.raceAi = s.enabled && modrt::active(BvfRaceAi);
    s.uniqueParts = s.enabled && modrt::active(BvfUniqueParts);
    s.respawnAtGarage = s.enabled && modrt::active(BvfRespawnAtGarage);
    // Bayview Forever 0.2.9 [RaceAI]: race_ai.cpp's clamps
    s.blockMinGap = clamped(BvfAiBlockMinGap, 0, 50);
    s.blockStartDelay = clamped(BvfAiBlockStartDelay, 0, 120);
    s.blockDelay = clamped(BvfAiBlockDelay, 0, 30);
    s.passClearGap = clamped(BvfAiPassClearGap, 0, 10);
    s.blockPlayer = on(BvfAiBlockPlayer);
    s.disableCatchUp = on(BvfAiDisableCatchUp);
    s.stage6 = readStage6(number, s.virtualGarage, s.endlessCareer, s.covers, s.uniqueParts);
    return s;
}

void configure(const std::string& gameFolder)
{
    s_gameFolder = gameFolder;
    s_settings = read();
    mINI::INIStructure ini;
    if (!modrt::installed(IniPath) || !mINI::INIFile(overlay::path(gameFolder, IniPath)).read(ini))
        return;
    logIgnored(ini);
    const Settings& s = s_settings;
    pf::logInfo("mods: %s %s: %s; virtual garage %d, endless career %d, covers %d, racer AI %d, unique parts %d, "
                "respawn at garage %d", Name, Version, s.enabled ? "on" : "off ([Vita] Enabled)", s.virtualGarage,
                s.endlessCareer, s.covers, s.raceAi, s.uniqueParts, s.respawnAtGarage);
}

const Settings& settings()
{
    return s_settings;
}

void setOnlineSession(bool active)
{
    if (s_online.exchange(active) != active && s_settings.endlessCareer)
        pf::logInfo("mods: %s %s: online session %s, Endless Career %s", Name, Version, active ? "on" : "off",
                    active ? "stock until it ends" : "back on");
}

bool onlineSession()
{
    return s_online.load();
}

bool endlessCareerActive()
{
    return s_settings.endlessCareer && !onlineSession();
}

std::string dataPath(const std::string& name)
{
    const std::string folder = s_gameFolder + "/" + DataFolder;
    mkdir(folder.c_str(), 0777);
    return folder + "/" + name;
}

bool shopHooked = false;

void addShopHooks(ShopHook before, ShopHook after)
{
    if (before)
        s_before.push_back(before);
    if (after)
        s_after.push_back(after);
    shopHooked = true;
}

void enterShopBefore(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop)
{
    for (ShopHook hook : s_before)
        hook(app, cpu, shop);
}

void enterShopAfter(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop)
{
    for (ShopHook hook : s_after)
        hook(app, cpu, shop);
}

}}
