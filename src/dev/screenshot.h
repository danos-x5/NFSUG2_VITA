#ifndef DEV_SCREENSHOT_H_
#define DEV_SCREENSHOT_H_

// Development screenshots, shared by the game (debug_shot_frames, debug_hold_frame) and the launcher (shot_c.req):
// a 32-bit frame saved as a 24-bit BMP. DEV_TOOLS only.

#include <cstdint>
#include <vector>

namespace ug2 { namespace screenshot {

// Bottom-up BGR BMP of A8B8G8R8 pixels; pitch in pixels. hash: FNV-1a of the colours.
std::vector<uint8_t> bmp(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t pitch,
                         uint64_t* hash = nullptr);
// Writes path + ".part", then renames it to path; returns the colour hash.
uint64_t write(const char* path, const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t pitch,
               bool* written = nullptr);

}}

#endif
