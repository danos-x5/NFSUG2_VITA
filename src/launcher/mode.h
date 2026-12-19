#ifndef LAUNCHER_MODE_H_
#define LAUNCHER_MODE_H_

// What eboot.bin was started for: the game, or one of the LiveArea's tools.

#include "cfgui.h"
#include <string>

namespace ug2 { namespace launcher {

enum class Mode { Game, Config, Mods, Update, Updated, Unknown };

// From the LiveArea event ("-config", "-mods") or the launch URI ("param=config"); update modes need NFSU_UPDATER.
Mode parseMode(const std::string& liveArea, const std::string& appParam);
const char* modeName(Mode mode);
// The tab a LiveArea item opens on.
cfgui::Tab settingsTab(Mode mode);

}}

#endif
