// Native sub_48cf40 (thiscall; name hash; ret 4): a streaming pack loader's entry by hash, the first unflagged pack
// whose table has it (pack_index.h).

#include <native/pack_index.h>

namespace ug2
{

void sub_48cf40_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void sub_48cf40(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!packs::enabled() || !packs::owner() || !packs::streamingSearch(cpu, false))
        sub_48cf40_guest(app, cpu);
}

}}
