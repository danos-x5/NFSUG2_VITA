// NFSU2 Car Sound Tuner's ini keys, for the record: always on in the port, nothing on the Mods tab, no files.

#include "car_sound_tuner.h"
#include "../mod.h"

namespace ug2 { namespace mods {

Mod& CarSoundTunerMod()
{
    // NFSU2 Car Sound Tuner 1.2.0.1337 every key: its shipped ini's keys in order, Init()'s defaults
    static Mod mod(
    {
        carsound::Name, carsound::Version, carsound::Author, carsound::IniPath,
        true,   // NFSU2 Car Sound Tuner 1.2.0.1337: always on (user, 5 Dec 2026); the ini is never read
    },
    {
        { "Main", "EnableCarSoundTuner", "1", false },
        { "Debug", "CarCount", "46", false },
        { "Debug", "DumpSoundData", "0", false },
    },
    {});
    return mod;
}

}}
