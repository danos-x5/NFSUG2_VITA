#ifndef MODS_BAYVIEW_H_
#define MODS_BAYVIEW_H_

// Bayview's Best Car Pack 2.0.1 as the launcher knows it: a car pack of mods/carpacks; its switches, the cars and
// Initially Unlocked, are in mods/bayview.ini.

#include "../carpack/carpack.h"

namespace ug2 { namespace mods {

class BayviewPack : public carpack::PackMod
{
public:
    BayviewPack();
};

const char* const BayviewData = "mods/bayview.data";    // the kept, unpacked v2.0.1 archive
// Car bits in a complete mods/carpacks of this build.
int bayviewInstalled(const std::string& gameFolder);
// Car bits of an outdated or pre-carpacks install.
int bayviewOutdated(const std::string& gameFolder);
// Car bits while mods/carpacks is on.
int bayviewOn(const std::string& gameFolder);
// Every pinned file of the kept data with its size.
bool bayviewData(const std::string& gameFolder);
// Car bits from the Mods tab's values, else those on.
int bayviewChosen(const std::string& gameFolder, const Values& values);
// Initially Unlocked from the Mods tab's values, else mods/bayview.ini's.
bool bayviewUnlocked(const std::string& gameFolder, const Values& values);

}}

#endif
