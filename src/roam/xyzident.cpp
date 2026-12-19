// The game's nfsu2.xyz name and claim token: the cfg and the identity file the launcher keeps.

#include "xyzident.h"
#include "../ug2/game_folder.h"
#include "../ug2/online_game.h"
#include "../ug2/online_identity.h"
#include <platform/config.h>
#include <platform/log.h>
#include <platform/switches.h>
#include <algorithm>
#include <atomic>
#include <cctype>

namespace roam { namespace xyz {

namespace
{

// The one gameAvailable loaded, else the file as it is.
ug2::identity::Identity identity()
{
#ifdef NFSU_ONLINE
    if (ug2::online::gameIdentity().valid())
        return ug2::online::gameIdentity();
#endif
    ug2::identity::Identity id;
    ug2::identity::load(ug2::gameFolder(), &id);
    return id;
}

const std::string& vitaName()
{
    static const std::string name = ug2::identity::vitaUserName();
    return name;
}

const size_t BlockMax = 32, BlockName = 24;

// th0mk's block_names: printable ASCII, 24 at most, trimmed.
std::string blockName(const std::string& raw)
{
    std::string n;
    for (char c : raw)
        if (c >= ' ' && c <= '~' && n.size() < BlockName)
            n += c;
    const size_t a = n.find_first_not_of(' '), b = n.find_last_not_of(' ');
    return a == std::string::npos ? std::string() : n.substr(a, b - a + 1);
}

bool sameName(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

bool saveBlocked(const std::vector<std::string>& names)
{
    std::string text;
    for (const std::string& n : names)
        text += (text.empty() ? "" : ",") + n;
    if (text.size() >= 384)
        return false;
    pf::Config::set("free_roam_blocked", text.c_str());
    if (!pf::Config::save())
        pf::logError("roam: the blocked players are not saved in the cfg");
    return true;
}

}

std::string name()
{
    const ug2::identity::Identity id = identity();
    const bool claimed = !ug2::identity::cachedToken(id, pf::Config::getString("revived_passphrase", "")).empty();
    return ug2::identity::playName(pf::Config::getString("revived_name", ""), claimed, id, vitaName());
}

std::vector<std::string> blocked()
{
    std::vector<std::string> names;
    const std::string text = pf::Config::getString("free_roam_blocked", "");
    for (size_t at = 0; at <= text.size() && names.size() < BlockMax;)
    {
        const size_t comma = std::min(text.find(',', at), text.size());
        const std::string n = blockName(text.substr(at, comma - at));
        bool known = n.empty();
        for (const std::string& m : names)
            known = known || sameName(m, n);
        if (!known)
            names.push_back(n);
        at = comma + 1;
    }
    return names;
}

bool block(const std::string& name)
{
    const std::string n = blockName(name);
    std::vector<std::string> names = blocked();
    if (n.empty() || name.find(',') != std::string::npos || names.size() >= BlockMax)
        return false;
    for (const std::string& m : names)
        if (sameName(m, n))
            return true;
    names.push_back(n);
    return saveBlocked(names);
}

bool unblock(const std::string& name)
{
    const std::string n = blockName(name);
    std::vector<std::string> names = blocked();
    for (size_t i = 0; i < names.size(); ++i)
        if (sameName(names[i], n))
        {
            names.erase(names.begin() + long(i));
            return saveBlocked(names);
        }
    return false;
}

std::string claimToken()
{
    const char* passphrase = pf::Config::getString("revived_passphrase", "");
    if (!*passphrase)
        return std::string();
    const std::string token = ug2::identity::cachedToken(identity(), passphrase);
    static std::atomic<bool> told{ false };
    if (token.empty() && !told.exchange(true))
        pf::logError("online: revived_passphrase is no passphrase or has no key in %s yet: the launcher makes it at "
                     "start-up", ug2::identity::FileName);
    return token;
}

} }
