#ifndef LAUNCHER_REMOTE_H_
#define LAUNCHER_REMOTE_H_

// Remote test console in the launcher (remote_console in the cfg), a development tool: DEV_TOOLS builds with the
// network only. Buttons, touch, state, texts, shots and the log; docs/remote-console.md.

#include "cfgui.h"
#include <cstdint>
#include <functional>
#include <string>

namespace ug2 { namespace launcher { namespace remote {

// Starts listening when the cfg text asks for it.
void start(const std::string& cfgText);
// Before the game replaces the process.
void stop();
// Adds the client's buttons and touch to one reading.
void merge(cfgui::Input* input, uint64_t nowUs);
// The screen now, and its state's JSON fields; main thread.
void setScreen(const char* name, std::function<std::string()> describe = nullptr);
// After each drawn frame, before it is shown; main thread.
void presented(const cfgui::Canvas& canvas);
// Settings' state as JSON fields.
std::string settingsFields(const cfgui::Configurator& ui);

}}}

#endif
