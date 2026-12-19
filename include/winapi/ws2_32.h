#ifndef ws2_32_H_
#define ws2_32_H_

#include <x86.h>
#include <winapi/types.h>

namespace win32 { class WinApplication; }
namespace win32 { namespace net { class Backend; struct Interface; } }

// Winsock 2 over a socket backend (winapi/netbackend.h): IPv4 stream, datagram and raw sockets, select, local names.
// Only the calls SPEED2.EXE imports.
namespace win32 { namespace ws2_32
{

typedef x86::reg32 SOCKET;

// Backend for the next first WSAStartup; null: the platform's.
void setBackend(net::Backend* backend);
// The LAN interface while Winsock runs.
bool localInterface(net::Interface* out);

int WSAStartup(WinApplication* app, x86::CPU& cpu, WORD wVersionRequested, x86::reg32 lpWSAData);
int WSACleanup(WinApplication* app, x86::CPU& cpu);
int WSAGetLastError(WinApplication* app, x86::CPU& cpu);
int WSAIoctl(WinApplication* app, x86::CPU& cpu, SOCKET s, DWORD dwIoControlCode, x86::reg32 lpvInBuffer,
             DWORD cbInBuffer, x86::reg32 lpvOutBuffer, DWORD cbOutBuffer, x86::reg32 lpcbBytesReturned,
             x86::reg32 lpOverlapped, x86::reg32 lpCompletionRoutine);
SOCKET socket(WinApplication* app, x86::CPU& cpu, int af, int type, int protocol);
int closesocket(WinApplication* app, x86::CPU& cpu, SOCKET s);
int shutdown(WinApplication* app, x86::CPU& cpu, SOCKET s, int how);
int bind(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 name, int namelen);
int connect(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 name, int namelen);
int listen(WinApplication* app, x86::CPU& cpu, SOCKET s, int backlog);
SOCKET accept(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 addr, x86::reg32 addrlen);
int ioctlsocket(WinApplication* app, x86::CPU& cpu, SOCKET s, LONG cmd, x86::reg32 argp);
int setsockopt(WinApplication* app, x86::CPU& cpu, SOCKET s, int level, int optname, x86::reg32 optval,
               int optlen);
int getsockopt(WinApplication* app, x86::CPU& cpu, SOCKET s, int level, int optname, x86::reg32 optval,
               x86::reg32 optlen);
int send(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 buf, int len, int flags);
int sendto(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 buf, int len, int flags, x86::reg32 to,
           int tolen);
int recv(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 buf, int len, int flags);
int recvfrom(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 buf, int len, int flags, x86::reg32 from,
             x86::reg32 fromlen);
int select(WinApplication* app, x86::CPU& cpu, int nfds, x86::reg32 readfds, x86::reg32 writefds,
           x86::reg32 exceptfds, x86::reg32 timeout);
int getpeername(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 name, x86::reg32 namelen);
int getsockname(WinApplication* app, x86::CPU& cpu, SOCKET s, x86::reg32 name, x86::reg32 namelen);
x86::reg32 gethostbyname(WinApplication* app, x86::CPU& cpu, LPCSTR name);
int gethostname(WinApplication* app, x86::CPU& cpu, x86::reg32 name, int namelen);

// Byte order, imported by server.dll: a short in the low 16 bits. In parentheses: the host has them as macros.
x86::reg32 (htonl)(WinApplication* app, x86::CPU& cpu, x86::reg32 hostlong);
x86::reg32 (htons)(WinApplication* app, x86::CPU& cpu, x86::reg32 hostshort);
x86::reg32 (ntohl)(WinApplication* app, x86::CPU& cpu, x86::reg32 netlong);
x86::reg32 (ntohs)(WinApplication* app, x86::CPU& cpu, x86::reg32 netshort);

}}

#endif
