#ifndef LAUNCHER_SAVE_H_
#define LAUNCHER_SAVE_H_

// What the manager's Save writes: the cfg, the mods' ini files and registry.txt.

#include "cfgui.h"
#include <string>

namespace ug2 { namespace launcher {

// Writes changed and unreadable files; *error: the first failure.
bool save(const cfgui::Configurator& ui, const std::string& configPath, pf::cfgfile::FileState configState,
          const std::string& gameFolder, std::string* error = nullptr);

}}

#endif
