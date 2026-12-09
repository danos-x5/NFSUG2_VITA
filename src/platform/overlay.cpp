// Textured quads over the finished frame, recorded as its last draw.

#include <platform/overlay.h>

#ifdef DEV_SETTINGS

#include <algorithm>
#include <cstring>

namespace pf { namespace render {

const OverlaySource* g_overlaySource = nullptr;
const OverlaySource* g_coverSource = nullptr;

namespace
{

const float PanelWidth = 960.0f, PanelHeight = 544.0f;

struct Vertex
{
    float x, y, z, rhw;
    uint32_t color;
    float u, v;
};

// Layout of FVF XYZRHW | DIFFUSE | TEX1.
uint8_t quadLayout()
{
    static const uint8_t s_layout = [] {
        VertexLayout l;
        memset(&l, 0, sizeof(l));
        l.stride = sizeof(Vertex);
        l.count = 3;
        l.positionT = true;
        l.elements[0] = { UsagePosition, TypeFloat4, 0 };
        l.elements[1] = { UsageColor, TypeColor, 16 };
        l.elements[2] = { UsageTex0, TypeFloat2, 20 };
        return registerLayout(l);
    }();
    return s_layout;
}

}

bool overlayDraw(Frame& frame, TextureStorage* texture, const OverlayQuad* quads, uint32_t count, uint32_t width,
                 uint32_t height, uint16_t viewport, DrawCall* draw)
{
    memset(draw, 0, sizeof(*draw));
    count = std::min(count, MaxOverlayQuads);
    if (!count || !texture)
        return false;
    Vertex* v = static_cast<Vertex*>(allocateVertices(frame, count * 4 * sizeof(Vertex)));
    uint16_t* indices = v ? static_cast<uint16_t*>(allocateVertices(frame, count * 6 * sizeof(uint16_t))) : nullptr;
    float* vc = indices ? allocateConstants(frame, sizeof(FixedVertexConstants) / 4, &draw->vertexConstants) : nullptr;
    float* fc = vc ? allocateConstants(frame, sizeof(FixedFragmentConstants) / 4, &draw->fragmentConstants) : nullptr;
    if (!fc)
        return false;
    const float sx = float(width) / PanelWidth, sy = float(height) / PanelHeight;
    Vertex* out = v;
    uint16_t* index = indices;
    for (uint32_t i = 0; i < count; ++i)
    {
        const OverlayQuad& q = quads[i];
        const float l = q.x0 * sx - 0.5f, t = q.y0 * sy - 0.5f, r = q.x1 * sx - 0.5f, b = q.y1 * sy - 0.5f;
        *out++ = Vertex{ l, t, 0.0f, 1.0f, q.color, q.u0, q.v0 };
        *out++ = Vertex{ r, t, 0.0f, 1.0f, q.color, q.u1, q.v0 };
        *out++ = Vertex{ r, b, 0.0f, 1.0f, q.color, q.u1, q.v1 };
        *out++ = Vertex{ l, b, 0.0f, 1.0f, q.color, q.u0, q.v1 };
        static const uint16_t Corners[6] = { 0, 1, 2, 0, 2, 3 };
        for (uint16_t corner : Corners)
            *index++ = uint16_t(i * 4 + corner);
    }
    FixedVertexConstants& vk = *reinterpret_cast<FixedVertexConstants*>(vc);
    memset(&vk, 0, sizeof(vk));
    vk.screen[0] = 2.0f / float(width);
    vk.screen[1] = -2.0f / float(height);
    vk.screen[2] = -1.0f;
    vk.screen[3] = 1.0f;
    for (int i = 0; i < 4; ++i)
    {
        vk.texMatrix[i * 5] = 1.0f;
        vk.diffuseMask[i] = 1.0f;
    }
    FixedFragmentConstants& fk = *reinterpret_cast<FixedFragmentConstants*>(fc);
    memset(&fk, 0, sizeof(fk));
    for (int i = 0; i < 4; ++i)
        fk.textureMask[i] = fk.scale[i] = 1.0f;

    DrawState& s = draw->state;
    s.textures[0] = texture;
    s.samplers[0] = Sampler{ AddressClamp, AddressClamp, 3, MipNone };
    s.vertexProgram = VpFixedScreen;
    s.fragmentProgram = FpFixedTexture;
    s.layout = quadLayout();
    s.primitive = PrimitiveTriangles;
    s.blendEnable = 1;
    s.srcBlend = 5;             // D3DBLEND_SRCALPHA
    s.dstBlend = 6;             // D3DBLEND_INVSRCALPHA
    s.colorMask = 0xf;
    s.cullMode = 1;
    s.depthFunc = 8;
    draw->vertices = v;
    draw->indices = indices;
    draw->count = count * 6;
    draw->vertexCount = count * 4;
    draw->viewport = viewport;
    texture->lastUse.store(frame.index, std::memory_order_relaxed);
    return true;
}

}}

#endif
