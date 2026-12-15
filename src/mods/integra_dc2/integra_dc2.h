#ifndef MODS_INTEGRA_DC2_H_
#define MODS_INTEGRA_DC2_H_

// Acura Integra Type-R (DC2) [Add-On] 1.1.5 as the launcher knows it: a car pack of mods/carpacks; its switches, the
// car and Initially Unlocked, are in mods/integra_dc2.ini.

#include "../carpack/carpack.h"

namespace ug2 { namespace integra_dc2 {

const char* const Name = "integra_dc2";     // its CAR_SET: mods/integra_dc2.ini, its mods/carpacks stamp line
const char* const Version = "1.1.5";
const char* const Car = "INTEGRA";
const char* const Data = "mods/integra_dc2.data";   // the kept, unpacked archive

// The archive's files the endscripts can read.
const std::vector<carpack::PinnedFile>& modFiles();
const carpack::Pack& pack();

}}

#endif
