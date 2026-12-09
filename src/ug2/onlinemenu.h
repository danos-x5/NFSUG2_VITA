// Online menu (online_menu): the overlay's game side.
#ifndef UG2_ONLINEMENU_H_
#define UG2_ONLINEMENU_H_

namespace win32 { class WinApplication; }

namespace ug2 { namespace onlinemenu {

#ifdef DEV_SETTINGS
// Once at start, after padbind: installs the hooks when wanted.
void configure(win32::WinApplication& app);
#else
inline void configure(win32::WinApplication&) {}
#endif

}}

#endif
