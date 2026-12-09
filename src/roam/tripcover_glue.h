#ifndef ROAM_TRIPCOVER_GLUE_H
#define ROAM_TRIPCOVER_GLUE_H

// The trip cover's hooks: its package at boot, its rule each frame.

#include <lib/winapp.h>

namespace roam { namespace tripcover {

void install();
void frame(win32::WinApplication* app, x86::CPU& cpu);
// The cover is on the screen.
bool up();
// The game's own loading screen is.
bool loading(win32::WinApplication* app, x86::CPU& cpu);
// Around the packages' draw.
void beforeDraw(bool last);
void afterDraw();
// Ends an EA Trax pop-up already up.
void hidePopup(win32::WinApplication* app, x86::CPU& cpu);

}}

#endif
