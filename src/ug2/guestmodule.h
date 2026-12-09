#ifndef UG2_GUESTMODULE_H_
#define UG2_GUESTMODULE_H_

// server.dll, EA's LAN server, as a second guest module: the user's file mapped at its translated base when the game
// loads it (LoadLibraryA), checked, relocated and bound; after th0mk's nfsu2-web runtime/module.c (MIT).

#include <string>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace ug2 { namespace guestmodule
{

// Registers the translated functions and the kernel32 hooks; gameFolder holds server.dll. Before guest code runs.
// A release build: nothing.
void install(win32::WinApplication* app, const std::string& gameFolder);

// The translated module's state, for logs and tests.
bool translated();
// Translated and the same file in the game folder (checked once).
bool available();
bool mapped();
int loads();

}}

#endif
