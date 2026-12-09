#ifndef UG2_IMAGE_H_
#define UG2_IMAGE_H_

// The executable's bytes built into the game (generated ug2_image.cpp): zlib data inflated into guest memory.

#include <cstddef>
#include <cstdint>
#include <string>

// A port .text read (literals) that generate.py bakes.
#define NFSU_TEXT_READ(address, bytes) static_assert((address) >= 0x401000 && (bytes) > 0, "guest .text read")

namespace ug2 { namespace image {

struct Range
{
    uint32_t address;
    uint32_t size;
};

// Inflates zlib data into base + each range's address, in order.
bool inflate(uint8_t* base, const uint8_t* data, size_t bytes, const Range* ranges, size_t count, std::string* error);

#ifdef DEV_TOOLS
// Logs built-in jump-table entries that are no code address.
int checkJumpTables(const uint8_t* guest);
// Logs non-zero bytes in .text outside the built-in ranges.
int checkUnbakedText(const uint8_t* guest);
// Host, text_guard: .text pages without built-in bytes made inaccessible.
void guardText(uint8_t* guest);
#endif

}}

#endif /* !UG2_IMAGE_H_ */
