#ifndef UG2_ONLINE_PACKS_H_
#define UG2_ONLINE_PACKS_H_

// The car packs' combined install for the online set's check (online_set.h PackStack), read from the game folder.

#include "online_set.h"
#include "overlay_folder.h"
#include "../mods/setting.h"

namespace ug2 { namespace online {

inline PackStack packStack(const std::string& gameFolder)
{
    const overlay::Status s = overlay::status(gameFolder, overlay::StackFolder);
    PackStack p;
    p.live = s.installed() && s.usable();
    p.outdated = s.present && s.complete && s.outdated;
    for (const overlay::StampPack& pack : s.stamp.packs)
    {
        p.packs.push_back({ pack.name, pack.revision });
        p.cars.insert(p.cars.end(), pack.cars.begin(), pack.cars.end());
    }
    return p;
}

inline std::vector<std::pair<std::string, int>> packSets()
{
    std::vector<std::pair<std::string, int>> out;
    for (const modreq::CarSet& set : modreq::carSets())
        out.push_back({ set.name, set.revision });
    return out;
}

}}

#endif
