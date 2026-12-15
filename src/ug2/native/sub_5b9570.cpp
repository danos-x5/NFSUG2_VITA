// Profile control load (sub_5b9570, cdecl, one argument), last step of the profile load 0x5344D0: the stored layout
// takes the pad slots; the cars follow the car types in play.

#include "../bvf_link.h"
#include "../carsavelink.h"
#include "../controlslink.h"
#include <native/common.h>

namespace ug2
{

void sub_5b9570_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{

void sub_5b9570(win32::WinApplication* app, x86::CPU& cpu)
{
    sub_5b9570_guest(app, cpu);
    if (cpu.terminate)
        return;
    carsavelink::afterProfileLoad(app, cpu);
    bvf::afterProfileLoad();
    controlslink::afterProfileLoad();
}

}

}
