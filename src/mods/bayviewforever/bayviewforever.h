#ifndef MODS_BAYVIEWFOREVER_H_
#define MODS_BAYVIEWFOREVER_H_

// Bayview Forever 0.2.9 as the port knows it: its settings file, sections, keys and data folder. The port rebuilds
// six of its features natively; none of the mod's code is used.

namespace ug2 { namespace bvf {

const char* const Name = "Bayview Forever";
const char* const Version = "0.2.9";
const char* const Author = "Broski280";
const char* const IniPath = "scripts/BayviewForever.ini";   // relative to the game folder
const char* const DataFolder = "BayviewForever";            // in the game folder, as on the PC

const char* const Vita = "Vita";                            // the port's own switch of the whole mod: Enabled
const char* const Features = "Features";
const char* const VgPrices = "VirtualGarage.Prices";
const char* const VgRachel = "VirtualGarage.Rachel";
const char* const EcRegions = "EndlessCareer.Regions";
const char* const EcLaps = "EndlessCareer.Laps";
const char* const EcAi = "EndlessCareer.AI";
const char* const EcMap = "EndlessCareer.Map";
const char* const EcPickups = "EndlessCareer.Pickups";
const char* const EcRewards = "EndlessCareer.Rewards";
const char* const CoversEarn = "Covers.Earn";
const char* const CoversViewer = "Covers.Viewer";
const char* const UniqueParts = "UniqueParts";
const char* const RaceAi = "RaceAI";

// [Features] switches of the mod's features the port does not rebuild, and the sections it never reads: theirs, and
// the debug, log and test keys (user, 15 Dec 2026). A name ending in '.' is a prefix.
const char* const Unported[5] = { "DragSteering", "Wheel", "HShifter", "Surround", "ParticleFix" };
const char* const UnportedSections[9] = { "DragSteering", "Wheel.", "HShifter.", "Surround.", "ParticleFix.", "Debug",
                                          "VirtualGarage.Log", "EndlessCareer.Test", "Covers.Log" };

}}

#endif
