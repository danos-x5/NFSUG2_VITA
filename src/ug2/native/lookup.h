// The game's lookups by name hash (sub_488bc0.cpp, sub_48fe00.cpp; the pack lists' kept index: pack_index.h).
#ifndef UG2_NATIVE_LOOKUP_H_
#define UG2_NATIVE_LOOKUP_H_

#include <x86.h>

namespace ug2 { namespace native { namespace lookup
{

// 0x488BC0's body, its return address at "at".
void search(x86::CPU& cpu, x86::reg32 at);

}}}

#endif
