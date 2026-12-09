#ifndef DEV_CONSOLE_H_
#define DEV_CONSOLE_H_

// Remote test console in the game (remote_console=PORT), a development tool: DEV_TOOLS only. docs/remote-console.md.

#include <string>
#include <vector>

namespace win32 { class WinApplication; }

namespace ug2 { namespace console {

// Before guest code runs, on the game thread.
void configure(win32::WinApplication& app);

// Free roam's frame: runs a queued cmd with run, as roam_game_cmd.
typedef int (*RoamRun)(void* cpu, const char* command, long* wait);
void roamFrame(void* cpu, RoamRun run);

// The online menu's texts as drawn, display pixels.
struct Label
{
    std::string text;
    float x0, y0, x1, y1;
};
struct MenuView
{
    bool visible = false, open = false;
    const char* page = "";
    float icon[4] = {};             // the menu's icon touch area
    std::vector<Label> labels;
};
// Game thread; set once before the game starts.
typedef MenuView (*MenuSource)();
void setMenuSource(MenuSource source);

}}

#endif
