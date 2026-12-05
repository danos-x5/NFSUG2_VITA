#ifndef UG2_NATIVE_SCENERY_CULL_H_
#define UG2_NATIVE_SCENERY_CULL_H_

// The box-tree walk (sub_5d69b0) runs sub_5d6570's first tests itself, with the view read once per walk.

#include <native/box_frustum.h>
#include <native/common.h>

namespace ug2 { namespace native { namespace scenery_cull {

// sub_5d6570's returns before its first write: EA's preculler bit, then the view's flag mask.
struct Gate
{
    x86::reg32 instances = 0;   // section +0x20: 64-byte instances
    x86::reg32 precull = 0;     // the view's byte in the section's preculler rows (section +0x30)
    x86::reg8 bit = 0;          // the view's bit in it; 0 when the view has no preculler cell
    x86::reg8 flags = 0;        // cull info +0x44: instance flags (^ 0x60) that exclude an instance

    Gate() = default;
    Gate(x86::reg32 section, x86::reg32 ci)
    {
        instances = rc::ld32(section + 0x20);
        const int32_t cell = int32_t(rc::ld32(ci + 0x84));
        if (cell >= 0)
        {
            precull = rc::ld32(section + 0x30) + x86::reg32(cell >> 3);
            bit = x86::reg8(1u << (cell & 7));
        }
        flags = rc::ld8(ci + 0x44);
    }

    x86::reg32 instance(x86::reg32 index) const { return instances + (index << 6); }

    // True when sub_5d6570 returns at once for the instance.
    bool skips(x86::reg32 inst) const
    {
        if (bit != 0 && (rc::ld8(precull + (rc::ld32(inst + 0x1c) << 7)) & bit))
            return true;
        return (flags & x86::reg8(rc::ld8(inst + 0x1a) ^ 0x60)) != 0;
    }
};

struct Direct
{
    bool on;        // the walk may skip and draw instances itself
    bool mayHide;   // visibility::mayHide() for the walk
};

// Read once per walk (sub_5d6570.cpp).
Direct direct();

// sub_5d6570 for an instance the gate passed; frustum null tests through sub_5bc300.
void drawInstance(win32::WinApplication* app, x86::CPU& cpu, x86::reg32 entry, x86::reg32 section,
                  x86::reg32 ci, x86::reg32 index, x86::reg32 inst, x86::reg32 state, bool mayHide,
                  const boxcull::Frustum* frustum);

}}}

#endif /* !UG2_NATIVE_SCENERY_CULL_H_ */
