#ifndef UG2_NATIVE_PROBE_CHECK_H_
#define UG2_NATIVE_PROBE_CHECK_H_
// file_probe_native_check (DEV_TOOLS): a native of the file probes runs after its guest body on the same input; the
// registers callers read and the bytes it writes are compared, the native's result stays.

#include <x86.h>
#include <platform/log.h>
#include <platform/switches.h>

#include <atomic>
#include <cstring>

namespace ug2 { namespace native { namespace probecheck {

#ifdef DEV_TOOLS
inline bool on()
{
    return NFSU_DEV_BOOL_CACHED("file_probe_native_check", false);
}

struct Counts
{
    std::atomic<uint64_t> compared{0}, mismatches{0};
};

// Counts one compared call; logs counts and the first mismatches.
inline void note(Counts& counts, const char* name, bool same, x86::reg32 input, const x86::CPU& guest, const x86::CPU& native)
{
    const uint64_t n = ++counts.compared, bad = same ? counts.mismatches.load() : ++counts.mismatches;
    if (!same && bad <= 5)
        pf::logInfo("check %s: mismatch for 0x%08x: guest eax %08x ecx %08x edx %08x, native eax %08x ecx %08x edx %08x", name,
                    unsigned(input), unsigned(guest.eax), unsigned(guest.ecx), unsigned(guest.edx), unsigned(native.eax),
                    unsigned(native.ecx), unsigned(native.edx));
    if (n == 1000 || n % 20000 == 0)
        pf::logInfo("check %s: %llu compared, %llu mismatches", name, (unsigned long long)n, (unsigned long long)bad);
}
#else
inline bool on() { return false; }
#endif

}}}

#endif
