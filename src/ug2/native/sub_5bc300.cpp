// Native replacement of sub_5bc300: box A, B against the six frustum planes (thiscall, optional matrix M).

#include <native/box_frustum.h>
#include <native/common.h>
#include <native/shadow.h>
#include <platform/switches.h>
#include <platform/cached.h>
#include <platform/config.h>

#if defined(__ARM_NEON) && !defined(NFSU_FPU_DOUBLE)
#define UG2_BOX_NEON 1
#endif

namespace ug2
{

void sub_5bc300_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

namespace
{

enum Mode
{
    Guest,
    Scalar,
    Neon,
};

const x86::reg32 Half = 0x784260;
const x86::reg32 Zero = 0x7d7d3c;
// Outcome code: plane | result << 3; plane is the rejecting plane, or 6 when none rejects.
const int NoPlane = 6;

#ifdef UG2_BOX_NEON
// Out of line, off the NEON hot path.
[[gnu::noinline]]
#endif
int testScalar(x86::reg32 boxA, x86::reg32 boxB, x86::reg32 matrix, x86::reg32 planes)
{
    float a[3], b[3];
    for (int i = 0; i < 3; ++i)
    {
        a[i] = rc::ldf32(boxA + 4 * i);
        b[i] = rc::ldf32(boxB + 4 * i);
    }
    if (matrix != 0)
    {
        float m[16] = {};
        for (int k = 0; k < 3; ++k)
            for (int j = 0; j < 3; ++j)
                m[4 * k + j] = rc::ldf32(matrix + 16 * k + 4 * j);
        for (int j = 0; j < 3; ++j)
            m[12 + j] = rc::ldf32(matrix + 0x30 + 4 * j);
        boxcull::transform(m, a, b);
    }
    int rejected = -1;
    const int result = boxcull::test(a, b, ld(Half), ld(Zero), [&](int k) {
        const x86::reg32 p = planes + 16 * k;
        return boxcull::Plane{{rc::ldf32(p), rc::ldf32(p + 4), rc::ldf32(p + 8)}, rc::ldf32(p + 12)};
    }, rejected);
    return result == 0 ? rejected : NoPlane | result << 3;
}

#ifdef UG2_BOX_NEON

static_assert(sizeof(Real) == sizeof(float), "the NEON box test needs the float baseline");

const float* hostFloats(x86::reg32 address)
{
    return reinterpret_cast<const float*>(rc::host(address));
}

// Byte loads: no alignment assumed for guest pointers.
float32x4_t load4(x86::reg32 address)
{
    return vreinterpretq_f32_u8(vld1q_u8(rc::host(address)));
}

// boxcull::transform and test in NEON, same order; lane 3 unused.
int testNeon(x86::reg32 boxA, x86::reg32 boxB, x86::reg32 matrix, x86::reg32 planes)
{
    float32x4_t a = boxcull::load3(rc::host(boxA)), b = boxcull::load3(rc::host(boxB));
    if (matrix != 0)
    {
        float32x4_t lo = load4(matrix + 0x30), hi = lo;
        const auto step = [&](float32x4_t x, float32x4_t y) {
            const uint32x4_t less = vcltq_f32(x, y);
            lo = vaddq_f32(lo, vbslq_f32(less, x, y));
            hi = vaddq_f32(hi, vbslq_f32(less, y, x));
        };
        const float32x4_t m0 = load4(matrix), m1 = load4(matrix + 0x10), m2 = load4(matrix + 0x20);
        step(vmulq_lane_f32(m0, vget_low_f32(a), 0), vmulq_lane_f32(m0, vget_low_f32(b), 0));
        step(vmulq_lane_f32(m1, vget_low_f32(a), 1), vmulq_lane_f32(m1, vget_low_f32(b), 1));
        step(vmulq_lane_f32(m2, vget_high_f32(a), 0), vmulq_lane_f32(m2, vget_high_f32(b), 0));
        a = lo;
        b = hi;
    }
    boxcull::Frustum frustum;
    frustum.load(hostFloats(planes), hostFloats(Half), hostFloats(Zero));
    return frustum.test(a, b);
}

#endif

int mode()
{
    if (!NFSU_NATIVE_SETTING("box_cull_native"))
        return Guest;
#ifdef UG2_BOX_NEON
    if (NFSU_NATIVE_SETTING("box_neon"))
        return Neon;
#endif
    return Scalar;
}

int cachedMode()
{
    return pf::cachedStatic([] { return mode(); });
}

void body(win32::WinApplication* app, x86::CPU& cpu)
{
    const int use = cachedMode();
    if (use == Guest)
    {
        sub_5bc300_guest(app, cpu);
        return;
    }
    const x86::reg32 esp = cpu.esp;
    const x86::reg32 boxA = rc::ld32(esp + 4);
    const x86::reg32 boxB = rc::ld32(esp + 8);
    const x86::reg32 matrix = rc::ld32(esp + 12);
    const x86::reg32 self = rc::ld32(cpu.ecx);
    const x86::reg32 planes = self + 0xc0;
#ifdef UG2_BOX_NEON
    const int code = use == Neon ? testNeon(boxA, boxB, matrix, planes) : testScalar(boxA, boxB, matrix, planes);
#else
    const int code = testScalar(boxA, boxB, matrix, planes);
#endif
    const int plane = code & 7;
    cpu.ecx = self + 0xc4 + 16 * plane;
    cpu.edx = x86::reg32(plane + 1);
    cpu.eax = x86::reg32(code >> 3);
    cpu.esp = esp + 16;
}

void declare(x86::CPU&, shadow::Spans&) {}

// eax is read after every call site; ecx and edx are dead there but are set exactly as the guest sets them.
const shadow::Spec spec = {"sub_5bc300", shadow::Eax | shadow::Ecx | shadow::Edx | shadow::Ebx | shadow::Ebp | shadow::Esi | shadow::Edi, 0, false, false};

}

#ifdef UG2_BOX_NEON
bool boxcull::neonMode()
{
    return cachedMode() == Neon;
}
#endif

void sub_5bc300(win32::WinApplication* app, x86::CPU& cpu)
{
    shadow::call(spec, app, cpu, body, sub_5bc300_guest, declare);
}

}}
