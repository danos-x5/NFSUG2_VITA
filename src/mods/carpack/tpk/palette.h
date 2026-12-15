// Car pack texture packs of separately packed textures (VINYLS.BIN): 32-bit textures of at most 256 colours become
// stock 8-bit palette textures.
#pragma once
#include "../binary/bytes.h"
#include <functional>
#include <string>

namespace ug2 { namespace carpack { namespace tpk {

// The rule's version; another one outdates a car set.
const int PaletteVersion = 1;

inline std::string paletteConversion()
{
    return "tpk-p8 " + std::to_string(PaletteVersion);
}

struct PaletteReport
{
    unsigned textures = 0, converted = 0, tooManyColours = 0, otherFormat = 0;
    unsigned levelsBuilt = 0, levelsCut = 0;  // textures whose chain was extended or shortened
    uint64_t bytesBefore = 0, bytesAfter = 0;
    std::string firstKept;                     // a texture left as it was, and why
};

// Converts one unpacked texture block; false when it stays.
bool paletteTexture(const bin::Bytes& block, uint32_t base, bin::Bytes* out, PaletteReport* report);

// Called before each texture with the count done; false cancels.
using Tick = std::function<bool(unsigned done, unsigned total)>;

// Converts in to out; why stays empty for other files.
bool paletteFile(const std::string& in, const std::string& out, bool* converted, PaletteReport* report,
                 std::string* why, const Tick& tick = nullptr, unsigned threads = 1);

} } }
