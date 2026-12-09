// Native sub_48ced0 (thiscall; name hash; ret 4): a streaming pack loader's first unflagged pack whose table has the
// hash, moved to the list's front (pack_index.h).

#include <native/pack_index.h>

namespace ug2
{

void sub_48ced0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void sub_48ced0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!packs::enabled() || !packs::owner() || !packs::streamingSearch(cpu, true))
        sub_48ced0_guest(app, cpu);
}

}}
