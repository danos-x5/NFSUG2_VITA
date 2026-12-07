#ifndef UG2_UNLIMITER_MOD_H_
#define UG2_UNLIMITER_MOD_H_

// NFSU2 Unlimiter as the port knows it: its settings file, its data folder and the keys the port reads.

namespace ug2 { namespace unlimiter {

const char* const Name = "NFSU2 Unlimiter";
const char* const Version = "3.1.1.1337";
const char* const Author = "nlgxzef";
const char* const IniPath = "scripts/NFSU2UnlimiterSettings.ini";   // relative to the game folder
const char* const CarDataFolder = "scripts/UnlimiterData/";         // relative to the game folder, as the PC mod's
const char* const FngFixesFile = "scripts/UnlimiterData/_FNGFixes.ini";
const char* const GeneralFile = "scripts/UnlimiterData/_General.ini";
const char* const RimBrandsFile = "scripts/UnlimiterData/_RimBrands.ini";

// The Body Shop icons its release's Binary step adds to FrontB: the release zip's copy, kept as downloaded data, or a
// hand-placed one (each folder relative to the game folder, then IconFolder + name + ".dds").
const char* const DataFolder = "mods/unlimiter.data";
const char* const HandPlacedFolder = "scripts/UnlimiterData/";
const char* const IconFolder = "FrontEndTextures/";
const int IconCount = 10;
const char* const Icons[IconCount] = {
    "VISUAL_PART_FRONT_FENDER", "VISUAL_PART_ROOF", "VISUAL_PART_TRUNK", "VISUAL_PART_CABIN",
    "VISUAL_PART_ATTACHMENT1", "VISUAL_PART_ATTACHMENT2", "VISUAL_PART_ATTACHMENT3", "VISUAL_PART_ATTACHMENT4",
    "VISUAL_PART_ATTACHMENT5", "VISUAL_PART_LICENSE_PLATES",
};

const char* const MainSection = "Main";
const char* const ExtraCustomizationKey = "EnableExtraCustomization";

const char* const FixesSection = "Fixes";
const char* const DisappearingWheelsFixKey = "DisappearingWheelsFix";
const char* const CabinNeonFixKey = "CabinNeonFix";
const char* const FngFixKey = "FNGFix";
const char* const MiscSection = "Misc";
const char* const ExpandMemoryPoolsKey = "ExpandMemoryPools";      // not available on the Vita
const char* const ExpandMemoryPoolsWhy = "the doubled pools need about 123 MB more than the 196 MB guest arena";

}}

#endif
