#ifndef ROAM_TRIPCOVERPICTURE_H
#define ROAM_TRIPCOVERPICTURE_H

// The cover's picture, as the Revived fork's ug2/tripcover.cpp composes it: a dark radial backdrop, a 454 px card of
// lines, a spinner. No game or GPU access.

#include <cstdint>
#include <string>
#include <vector>

namespace roam { namespace tripcover {

const int Width = 960, Height = 544;
const int SpinFrames = 48;      // one turn, 0.9 s
const int SpinTurnUs = 900000;

struct Picture
{
    std::vector<uint32_t> pixels;   // 0xAARRGGBB, Width wide; the spinner's frames side by side below row Height
    int rows = 0;
    int spinX = 0, spinY = 0, spinSize = 0;
};

// Lines in mp_cover's format (docs/trip-cover.md); a tab: right column.
void compose(const std::string& lines, Picture* out);

}}

#endif
