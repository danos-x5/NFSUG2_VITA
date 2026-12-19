// A merged read's end 0x57C3F0 (sub_57c3f0.cpp): hooks for online free roam's cars, null where unused. Game thread.
#ifndef UG2_NATIVE_MERGED_READ_H_
#define UG2_NATIVE_MERGED_READ_H_

#include <cstdint>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace ug2 { namespace native { namespace merged
{

struct Hooks
{
    void (*enter)(uint32_t merged);                                                 // before its first copy
    bool (*copied)(uint32_t merged, uint32_t index, uint32_t to, uint32_t from, uint32_t bytes);
    uint64_t (*begin)();
    void (*end)(uint64_t token, uint32_t bytes);
    bool (*early)(uint32_t merged, uint32_t index);                                 // ended already (endOne): skipped
    void (*over)(uint32_t merged);                                                  // after its last read
};

extern Hooks g_hooks;

// Read index ended now, as 0x57C3F0 ends each; false: game stopped.
// The native 0x57C3F0 is on (sub_57c3f0_native).
bool native();
bool endOne(win32::WinApplication* app, x86::CPU& cpu, uint32_t merged, uint32_t index);

}}}

#endif
