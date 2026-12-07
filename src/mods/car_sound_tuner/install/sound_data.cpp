// NFSU2 Car Sound Tuner data of several car packs: no renumbering, a clashing pack's sound data is refused.

#include "sound_data.h"
#include "../car_sound_tuner.h"
#include <platform/log.h>

namespace ug2 { namespace carsound {

std::string soundKey(const std::string& gamePath)
{
    std::string key;
    for (char c : gamePath)
    {
        c = c >= 'A' && c <= 'Z' ? char(c + 32) : c == '\\' ? '/' : c;
        if (c == '/' && (key.empty() || key.back() == '/'))
            continue;
        key += c;
    }
    std::string data = DataFolder;
    for (char& c : data)
        c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return key.compare(0, data.size(), data) == 0 || key.compare(0, 6, "sound/") == 0 ? key : std::string();
}

std::vector<std::string> clashes(const SoundData& accepted, const SoundData& pack)
{
    std::vector<std::string> out;
    for (const auto& file : pack)
    {
        const auto found = accepted.find(file.first);
        if (found != accepted.end() && found->second != file.second)
            out.push_back(file.first);
    }
    return out;
}

bool merge(SoundData* accepted, const SoundData& pack, const std::string& packName, std::string* why)
{
    const std::vector<std::string> clash = clashes(*accepted, pack);
    if (!clash.empty())
    {
        // NFSU2 Car Sound Tuner 1.2.0.1337: port rule (user, 5 Dec 2026): a pack whose ids clash keeps the game's sounds, no renumbering
        *why = packName + "'s car sounds are left out: " + clash.front() + (clash.size() > 1 ? " and " +
               std::to_string(clash.size() - 1) + " more" : "") + " differ from an earlier pack's";
        pf::logError("carsound: %s", why->c_str());
        return false;
    }
    for (const auto& file : pack)
        (*accepted)[file.first] = file.second;
    return true;
}

}}
