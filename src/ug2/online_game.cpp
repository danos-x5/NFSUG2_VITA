// Online mode in the game: each rule's shared mod setting (mods/setting.h) read from its file as the game reads it.

#include "online_game.h"
#include "online_packs.h"
#include "online_set.h"
#include "mods_runtime.h"
#include <platform/config.h>
#include <platform/log.h>
#include <platform/textfile.h>
#include <cstdlib>

namespace ug2 { namespace online {

std::vector<std::string> gameUnmet(const std::string& gameFolder, const std::string& savedText,
                                   const std::string& shippedText, const char* version)
{
    const Rules& rules = compiled();
    std::vector<Value> values(rules.rules.size());
    for (int i = 0; i < modreq::SettingCount; ++i)
    {
        const modreq::Setting& s = modreq::setting(modreq::SettingId(i));
        const int rule = find(rules, s.mod, s.section, s.key);
        if (rule < 0)
            continue;
        const modrt::State state = modrt::state(modreq::SettingId(i), gameFolder);
        Value& v = values[size_t(rule)];
        v.known = true;
        v.present = state.keyFound && !state.unreadable;
        v.number = state.value;
        v.absent = atof(*s.vanilla ? s.vanilla : s.codeDefault);
        v.filesMet = state.met;
    }
    std::vector<std::string> out = unmet(rules, choose(savedText, shippedText), version, values);
    for (const std::string& line : packUnmet(rules, packStack(gameFolder), packSets()))
        out.push_back(line);
    return out;
}

#ifdef NFSU_ONLINE
namespace
{

identity::Identity s_identity;

}

const identity::Identity& gameIdentity()
{
    return s_identity;
}

void gameRenamed(const std::string& name)
{
    s_identity.name = name;
}
#endif

bool gameAvailable(const std::string& gameFolder, std::vector<std::string>* why)
{
    if (!pf::Config::getBool("online_features", true))
    {
        why->assign(1, "Online features is off");
        return false;
    }
    std::string saved, shipped;
    if (pf::readTextFile((gameFolder + "/" + FileName).c_str(), &saved) != pf::TextFile::Readable)
        saved.clear();
    if (pf::readTextFile(ShippedPath, &shipped) != pf::TextFile::Readable)
        shipped.clear();
#ifdef NFSU_VERSION
    *why = gameUnmet(gameFolder, saved, shipped, NFSU_VERSION);
#else
    *why = gameUnmet(gameFolder, saved, shipped, "0.0.0");
#endif
#ifdef NFSU_ONLINE
    bool made = false;
    std::string error;
    const std::string vitaName = identity::vitaUserName();
    if (!identity::ensure(gameFolder, vitaName, &identity::systemRandom, &s_identity, &made, &error))
    {
        pf::logError("online: %s", error.c_str());
        why->push_back("The online username could not be saved");
    }
    else
    {
        const bool claimed = !identity::cachedToken(s_identity, pf::Config::getString("revived_passphrase", "")).empty();
        s_identity.name = identity::playName(pf::Config::getString("revived_name", ""), claimed, s_identity, vitaName);
    }
#endif
    return why->empty();
}

}}
