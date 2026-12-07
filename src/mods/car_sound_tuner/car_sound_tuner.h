#ifndef MODS_CAR_SOUND_TUNER_H_
#define MODS_CAR_SOUND_TUNER_H_

// NFSU2 Car Sound Tuner as the port knows it: its files, always on, and the installers' engine file limits.

#include <string>

namespace ug2 { namespace carsound {

const char* const Name = "NFSU2 Car Sound Tuner";
const char* const Version = "1.2.0.1337";
const char* const Author = "nlgxzef";
const char* const IniPath = "scripts/NFSU2CarSoundTunerSettings.ini";    // never read: the port is always on
const char* const DataFolder = "scripts/CarSoundData/";                  // relative to the game folder
const char* const MappingFolder = "CarTypeMapping";
const char* const MappingSection = "CarTypeMapping";
const char* const MappingKey = "CarDataMapping";
const int Slots = 100;                                                   // ids 0..99, as the mod's tables

// Engine .gin files a car pack installs: the largest of the stock 84 (SPEED2.EXE US 1.2's SOUND/ENGINE).
const int GinMaxRate = 36000;
const int GinMaxGrains = 265;
const int GinMaxSamples = 173591;
const int GinMaxBytes = 103942;
// A file above any limit is converted: resampled down to GinRate, then cut to GinGrainLimit grains.
const int GinRate = 32000;
const int GinGrainLimit = 150;
const int GinConverterVersion = 1;

// The stamp's conversion record; another one outdates a car set.
inline std::string ginConversion()
{
    return "gin " + std::to_string(GinConverterVersion) + " " + std::to_string(GinRate) + " " +
           std::to_string(GinGrainLimit);
}

}}

#endif
