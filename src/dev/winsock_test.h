#ifndef DEV_WINSOCK_TEST_H_
#define DEV_WINSOCK_TEST_H_

namespace win32 { class WinApplication; }

// Winsock self-test (winsock_test=on), DEV_TOOLS only: UDP broadcasts on a port, an optional TCP connect, then exit.

namespace ug2 { namespace dev {

// Logs what it sends and receives, then ends the process.
[[noreturn]] void winsockTest(win32::WinApplication& app);

}}

#endif /* !DEV_WINSOCK_TEST_H_ */
