#ifndef PLATFORM_OVERLAY_H_
#define PLATFORM_OVERLAY_H_

// Textured quads over the finished frame, recorded as its last draw.

#include <platform/render.h>

namespace pf { namespace render {

struct OverlayQuad
{
    float x0, y0, x1, y1;       // 960x544 pixels
    float u0, v0, u1, v1;
    uint32_t color;             // 0xAARRGGBB, times the texel
};

const uint32_t MaxOverlayQuads = 4096;

#ifdef DEV_SETTINGS
// Called per submitted frame, on the thread that submits it.
struct OverlaySource
{
    bool (*wanted)();
    // Fills draw; false without a draw.
    bool (*draw)(Frame& frame, uint32_t width, uint32_t height, uint16_t viewport, DrawCall* draw);
};
extern const OverlaySource* g_overlaySource;
// Drawn after g_overlaySource: the free-roam race trip's cover.
extern const OverlaySource* g_coverSource;

// All quads as one blended draw; false when the frame is full.
bool overlayDraw(Frame& frame, TextureStorage* texture, const OverlayQuad* quads, uint32_t count, uint32_t width,
                 uint32_t height, uint16_t viewport, DrawCall* draw);
#endif

}}

#endif
