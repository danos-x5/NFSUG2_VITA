#ifndef MODS_CAR_SOUND_TUNER_SOUND_DATA_H_
#define MODS_CAR_SOUND_TUNER_SOUND_DATA_H_

// Car packs' sound data in a combined install: a pack whose ids clash with an earlier pack's keeps none of its own.

#include <map>
#include <string>
#include <vector>

namespace ug2 { namespace carsound {

// scripts/CarSoundData and SOUND files by game-relative path, lower case with '/': their bytes.
typedef std::map<std::string, std::string> SoundData;

// A sound data path's key; empty for other paths.
std::string soundKey(const std::string& gamePath);
// Paths both define with different bytes.
std::vector<std::string> clashes(const SoundData& accepted, const SoundData& pack);
// Adds the pack's files unless one clashes; logs why.
bool merge(SoundData* accepted, const SoundData& pack, const std::string& packName, std::string* why);

}}

#endif
