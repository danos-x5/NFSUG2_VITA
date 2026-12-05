#ifndef UG2_NATIVE_SPHERE_PIXELS_H_
#define UG2_NATIVE_SPHERE_PIXELS_H_

// sub_5d64d0's sphere width in pixels (k * r / distance) in the guest's x87 order, shared by its callers.

#include <native/common.h>

#include <cmath>

namespace ug2 { namespace native {

// False, with 0, when the sphere is behind the cull info's view.
inline bool spherePixels(x86::reg32 info, x86::reg32 pos, float radius, x86::reg64& pixels)
{
    const Real r = Real(radius);
    const Real dx = ld(pos) - ld(info + 0x60);
    const Real dy = ld(pos + 4) - ld(info + 0x64);
    const Real dz = ld(pos + 8) - ld(info + 0x68);
    Real dot = dz * ld(info + 0x78);
    dot += dy * ld(info + 0x74);
    dot += dx * ld(info + 0x70);
    if (double(-r) > double(dot))
    {
        pixels = 0;
        return false;
    }
    Real sum = dx * dx;
    sum += dz * dz;
    sum += dy * dy;
    const float gap = float(Real(std::sqrt(sum)) - r);
    Real width = ld(info + 0x80);
    if (double(gap) > double(radius))
    {
        width /= Real(gap);
        width *= r;
    }
    pixels = x86::reg64(x86::truncInteger64(double(width)));
    return true;
}

}}

#endif /* !UG2_NATIVE_SPHERE_PIXELS_H_ */
