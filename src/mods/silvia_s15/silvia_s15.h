#ifndef MODS_SILVIA_S15_H_
#define MODS_SILVIA_S15_H_

// Nissan Silvia (S15) [Add-On] 1.0 as the launcher knows it: a car pack of mods/carpacks; its switches, the
// car and Initially Unlocked, are in mods/silvia_s15.ini.

#include "../carpack/carpack.h"

namespace ug2 { namespace silvia_s15 {

const char* const Name = "silvia_s15";     // its CAR_SET: mods/silvia_s15.ini, its mods/carpacks stamp line
const char* const Version = "1.0";
const char* const Car = "SILVIA";
const char* const Data = "mods/silvia_s15.data";   // the kept, unpacked archive

// The archive's files the endscripts can read.
const std::vector<carpack::PinnedFile>& modFiles();
const carpack::Pack& pack();

}}

#endif
