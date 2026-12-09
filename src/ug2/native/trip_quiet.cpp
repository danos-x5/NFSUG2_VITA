// A race trip's cover over every draw of the front end and no EA Trax pop-up meanwhile, where MOD_SWITCHES redirects the
// game's calls.

#include "../tripquiet.h"
#include "../../roam/game.h"
#include <native/common.h>

namespace ug2
{

void sub_4ac950(win32::WinApplication* app, x86::CPU& cpu);
void sub_536520(win32::WinApplication* app, x86::CPU& cpu);

namespace tripquiet { bool on = false; }

#ifdef DEV_SETTINGS

namespace tripquiet { void set(bool trip) { on = trip; } }

namespace native
{

// For 0x536520, the packages' draw, in 0x5378C0.
void tripDraw(win32::WinApplication* app, x86::CPU& cpu)
{
    roam::game::tripDraw(app, cpu);
    sub_536520(app, cpu);
    if (cpu.terminate)
        return;
    roam::game::tripDrawn();
}

// For 0x4AC950, the EA Trax pop-up, in 0x4AC9F0 and 0x4ACA40.
void tripPopup(win32::WinApplication* app, x86::CPU& cpu)
{
    if (roam::game::tripPopup(app, cpu))
        cpu.esp += 4;
    else
        sub_4ac950(app, cpu);
}

}

#else

namespace tripquiet { void set(bool) {} }

namespace native
{

void tripDraw(win32::WinApplication*, x86::CPU&) {}
void tripPopup(win32::WinApplication*, x86::CPU&) {}

}

#endif

}
