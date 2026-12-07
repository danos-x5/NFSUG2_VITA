#ifndef UG2_CONTROLSPACK_H_
#define UG2_CONTROLSPACK_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Packs one DXT3 picture (256x256 unless given) as a texture pack the game's chunk loader accepts.

namespace ug2 { namespace controlspack {

// The game's hash of an upper case texture name.
uint32_t nameHash(const char* name);

// The pack is named after the texture; the picture is width x height texels (multiples of 4, powers of two).
std::vector<uint8_t> buildPack(const char* textureName, const uint8_t* dxt3, size_t bytes, int width = 256, int height = 256);

struct Picture
{
    std::string name;               // upper case, at most 23 characters
    std::vector<uint8_t> dxt3;      // one level, width x height texels
    int width = 0, height = 0;      // powers of two, at least 4
};
// Several pictures as one pack whose texture records are the game's front-end icons' (FrontB: class key 0x6B6D3253,
// render order 7, additive blending), in hash order as the game's packs are.
std::vector<uint8_t> buildIconPack(const char* packName, std::vector<Picture> pictures);

}}

#endif /* !UG2_CONTROLSPACK_H_ */
