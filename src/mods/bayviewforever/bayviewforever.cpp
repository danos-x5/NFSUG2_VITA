// Bayview Forever on the Mods tab: one switch; the features run at the mod's shipped settings. No files to download.

#include "bayviewforever.h"
#include "../mod.h"

namespace ug2 { namespace mods {

namespace
{

const char* const Credit = "Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3), rebuilt by the port; none of "
                           "the mod's code is used.";

}

// The overlap is the cfg key that would control the same thing; none may exist.
#define FEATURE_NOTE(id, description, comment, note) \
    { id, modreq::id, BayviewForever, description, comment, { #id }, nullptr, note }

Mod& BayviewForeverMod()
{
    using namespace bvf;
    // Bayview Forever 0.2.9: only the port's switch is a row (user, 15 Dec 2026); the game reads the other keys
    static Mod mod(
    { bvf::Name, bvf::Version, bvf::Author, bvf::IniPath },
    {
        { Vita, "Enabled", "0", true },
    },
    {
        FEATURE_NOTE(BvfEnabled, "Once you have beaten Caleb: unlimited garage slots, Rachel lends you her 350Z, "
                     "RX-8 and Evo, Stage 6 races keep coming (stock Stage 6 during online free roam), wins earn "
                     "magazine and DVD covers, outrun wins earn unique parts, and the racer AI is fairer. Uses the "
                     "mod's shipped settings; Respawn at Garage stays off as shipped. Not on the Vita: drag steering, "
                     "wheel, H-shifter, surround sound and the particle fix.",
                     "1 runs Bayview Forever on the Vita (the PC mod ignores this key)", Credit),
    });
    return mod;
}

}}
