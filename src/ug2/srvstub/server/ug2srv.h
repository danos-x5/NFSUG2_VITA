// Stand-in for the translated server.dll (tools/recompiler/games/ug2_server.py) when the game folder had none.
#ifndef UG2SRV_H_
#define UG2SRV_H_
#include <x86.h>
#include <lib/winapp.h>

namespace ug2srv
{

// Nothing to register: LoadLibraryA("server") fails, and hosting a LAN game shows the game's own error.
void registerMethods(win32::WinApplication* app);

}

#endif /* !UG2SRV_H_ */
