#ifndef MODS_S2000_AP1_H_
#define MODS_S2000_AP1_H_

// Honda S2000 (AP1) [Add-On] 2.0.1 as the launcher knows it: a car pack of mods/carpacks; its switches, the
// car and Initially Unlocked, are in mods/s2000_ap1.ini.

#include "../carpack/carpack.h"

namespace ug2 { namespace s2000_ap1 {

const char* const Name = "s2000_ap1";     // its CAR_SET: mods/s2000_ap1.ini, its mods/carpacks stamp line
const char* const Version = "2.0.1";
const char* const Car = "S2000";
const char* const Data = "mods/s2000_ap1.data";   // the kept, unpacked archive

// The archive's files the endscripts can read.
const std::vector<carpack::PinnedFile>& modFiles();
const carpack::Pack& pack();

}}

#endif
