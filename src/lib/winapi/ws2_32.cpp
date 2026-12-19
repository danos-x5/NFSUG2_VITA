// Winsock 2 for SPEED2.EXE's network library: handles 4, 8, ... over backend sockets, Windows structures in guest
// memory, Windows error codes. Blocking calls wait without the execution lock.
#include <winapi/ws2_32.h>
#include <winapi/netbackend.h>
#include <winapi/support.h>
#include <lib/heap.h>
#include <lib/teb.h>
#include <lib/winapp.h>
#include <platform/log.h>
#include <platform/sync.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <strings.h>

namespace win32 { namespace ws2_32
{

namespace
{

using x86::reg8;
using x86::reg16;
using x86::reg32;
using x86::sreg32;
using net::Address;
using net::Option;
namespace wsa = net::wsa;

const int SocketError = -1;
const SOCKET InvalidSocket = 0xffffffff;
const int MaxSockets = 64;              // FD_SETSIZE
const int SockaddrSize = 16;
const reg32 WsaDataSize = 400;
const reg32 HostentSize = 32 + 256;
const int WaitSliceUs = 100000;

enum : int { AfInet = 2, SockStream = 1, SockDgram = 2, SockRaw = 3, IpProtoIp = 0, IpProtoTcp = 6, IpProtoUdp = 17 };
enum : int { MsgOob = 1, MsgPeek = 2 };
enum : int
{
    SolSocket = 0xffff, SoAcceptConn = 2, SoReuseAddr = 4, SoKeepAlive = 8, SoBroadcast = 0x20, SoLinger = 0x80,
    SoSndBuf = 0x1001, SoRcvBuf = 0x1002, SoError = 0x1007, SoType = 0x1008, TcpNoDelay = 1, IpTtl = 4,
};
enum : reg32 { FionBio = 0x8004667e, FionRead = 0x4004667f, SioRoutingInterfaceQuery = 0xc8000014 };

struct Socket
{
    int  id = -1;               // backend socket; -1: free slot
    int  type = 0;
    bool blocking = true;
    bool bound = false;
    bool connected = false;
    bool connecting = false;    // non-blocking stream connect not yet seen by select
    bool listening = false;
    bool sendShut = false;
    bool recvShut = false;
    int  connectError = 0;      // failed connect, until SO_ERROR reads it
};

struct State
{
    Socket sockets[MaxSockets];
    reg32  hostent = 0;
};

pf::LwMutex& mutex()
{
    static pf::LwMutex s_mutex("winsock");
    return s_mutex;
}

net::Backend* s_chosen = nullptr;
net::Backend* s_backend = nullptr;
State* s_state = nullptr;
int s_starts = 0;

// The Winsock lock; always taken after the execution lock.
class Held
{
public:
    Held() { mutex().lock(); }
    ~Held() { if (m_held) mutex().unlock(); }
    void release() { mutex().unlock(); m_held = false; }
    void retake() { mutex().lock(); m_held = true; }
private:
    bool m_held = true;
};

int fail(WinApplication* app, const x86::CPU& cpu, int error)
{
    setLastError(app, cpu, reg32(error));
    return SocketError;
}

// A negated wsa code from the backend.
int failed(WinApplication* app, const x86::CPU& cpu, int result)
{
    return fail(app, cpu, -result);
}

SOCKET handleOf(int slot)
{
    return SOCKET(slot + 1) * 4;
}

Socket* find(SOCKET s)
{
    if (!s_state || s == 0 || (s & 3) || s > SOCKET(MaxSockets) * 4)
        return nullptr;
    Socket* so = &s_state->sockets[s / 4 - 1];
    return so->id >= 0 ? so : nullptr;
}

int freeSlot()
{
    for (int slot = 0; slot < MaxSockets; ++slot)
        if (s_state->sockets[slot].id < 0)
            return slot;
    return -1;
}

// The call's socket, or null with the error set.
Socket* use(WinApplication* app, const x86::CPU& cpu, SOCKET s)
{
    Socket* so = find(s);
    if (!so)
        fail(app, cpu, s_state ? wsa::NotSock : wsa::NotInitialised);
    return so;
}

bool readAddress(WinApplication* app, reg32 at, Address* out)
{
    if (app->getMemory<reg16>(at) != AfInet)
        return false;
    const reg8* b = &app->getMemory<reg8>(at);
    out->port = uint16_t((b[2] << 8) | b[3]);
    out->ip = (reg32(b[4]) << 24) | (reg32(b[5]) << 16) | (reg32(b[6]) << 8) | b[7];
    return true;
}

void writeAddress(WinApplication* app, reg32 at, const Address& a)
{
    reg8* b = &app->getMemory<reg8>(at);
    memset(b, 0, SockaddrSize);
    b[0] = AfInet;
    b[2] = reg8(a.port >> 8);
    b[3] = reg8(a.port);
    b[4] = reg8(a.ip >> 24);
    b[5] = reg8(a.ip >> 16);
    b[6] = reg8(a.ip >> 8);
    b[7] = reg8(a.ip);
}

// Reads a guest sockaddr_in: 0 or the error.
int takeAddress(WinApplication* app, reg32 name, int namelen, Address* out)
{
    if (!name || namelen < SockaddrSize)
        return wsa::Fault;
    return readAddress(app, name, out) ? 0 : wsa::AfNoSupport;
}

// Writes an address where the guest left room.
int giveAddress(WinApplication* app, reg32 name, reg32 namelen, const Address& a)
{
    if (!name || !namelen || sreg32(app->getMemory<reg32>(namelen)) < SockaddrSize)
        return wsa::Fault;
    writeAddress(app, name, a);
    app->getMemory<reg32>(namelen) = SockaddrSize;
    return 0;
}

// Polls in slices, without either lock, until ready or timeout.
int waitPoll(WinApplication* app, x86::CPU& cpu, Held& held, net::PollEntry* entries, int count, int64_t timeoutUs)
{
    typedef std::chrono::steady_clock Clock;
    net::Backend* backend = s_backend;
    held.release();
    app->unlockContext(cpu);
    const Clock::time_point start = Clock::now();
    int r = 0;
    while (!cpu.terminate)
    {
        int64_t slice = WaitSliceUs;
        if (timeoutUs >= 0)
        {
            const int64_t left = timeoutUs -
                std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
            if (left <= 0)
                break;
            slice = std::min(slice, left);
        }
        r = backend->poll(entries, count, int(slice));
        if (r != 0)
            break;
    }
    app->lockContext(cpu);
    held.retake();
    return r;
}

// Waits for one socket of a blocking call.
int waitSocket(WinApplication* app, x86::CPU& cpu, Held& held, SOCKET s, unsigned want)
{
    const int id = find(s)->id;
    net::PollEntry e = { id, want, 0 };
    const int r = waitPoll(app, cpu, held, &e, 1, -1);
    if (r < 0)
        return r;
    const Socket* so = find(s);
    return cpu.terminate || !so || so->id != id ? -wsa::Intr : 0;
}

void stopAll()
{
    for (Socket& so : s_state->sockets)
        if (so.id >= 0)
            s_backend->close(so.id);
    if (s_state->hostent)
        heap::release(s_state->hostent);
    net::release(*s_backend);
    delete s_state;
    s_state = nullptr;
    s_backend = nullptr;
    pf::logInfo("winsock: stopped");
}

// The local address a datagram connect would choose.
int route(const Address& to, Address* local)
{
    if ((to.ip >> 24) == 127)
    {
        local->ip = 0x7f000001;
        return 0;
    }
    const int id = s_backend->open(SockDgram, 0);
    if (id < 0)
        return id;
    Address probe = to;
    if (!probe.port)
        probe.port = 9;
    int r = s_backend->connect(id, probe);
    if (r >= 0)
        r = s_backend->localName(id, local);
    s_backend->close(id);
    if (r < 0 || !local->ip)
    {
        net::Interface i;
        if (s_backend->localInterface(&i) < 0)
            return r < 0 ? r : -wsa::NetUnreach;
        local->ip = i.ip;
    }
    return 0;
}

bool parseDotted(const char* text, reg32* ip)
{
    reg32 value = 0;
    for (int part = 0; part < 4; ++part)
    {
        if (*text < '0' || *text > '9')
            return false;
        reg32 n = 0;
        for (int digits = 0; *text >= '0' && *text <= '9'; ++text)
        {
            n = n * 10 + reg32(*text - '0');
            if (++digits > 3 || n > 255)
                return false;
        }
        value = (value << 8) | n;
        if (part < 3 && *text++ != '.')
            return false;
    }
    if (*text)
        return false;
    *ip = value;
    return true;
}

int sendTo(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags, reg32 to, int tolen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (flags & MsgOob)
        return fail(app, cpu, wsa::OpNotSupp);
    if (len < 0 || (len && !buf))
        return fail(app, cpu, wsa::Fault);
    if (so->sendShut)
        return fail(app, cpu, wsa::Shutdown);
    Address a;
    const bool addressed = so->type != SockStream && to;
    if (addressed)
    {
        if (const int e = takeAddress(app, to, tolen, &a))
            return fail(app, cpu, e);
        if (!a.ip || !a.port)
            return fail(app, cpu, wsa::AddrNotAvail);
    }
    else if (so->type != SockStream && !so->connected)
    {
        return fail(app, cpu, wsa::NotConn);
    }
    const void* data = &app->getMemory<const void>(buf);
    int r;
    while ((r = s_backend->send(so->id, data, len, addressed ? &a : nullptr)) == -wsa::WouldBlock && so->blocking)
    {
        if ((r = waitSocket(app, cpu, held, s, net::Writable)) < 0)
            return failed(app, cpu, r);
        so = find(s);
    }
    if (r < 0)
        return failed(app, cpu, r);
    so->bound = true;
    return r;
}

int recvFrom(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags, reg32 from,
             reg32 fromlen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (flags & ~MsgPeek)
        return fail(app, cpu, wsa::OpNotSupp);
    if (len < 0 || (len && !buf))
        return fail(app, cpu, wsa::Fault);
    if (so->recvShut)
        return fail(app, cpu, wsa::Shutdown);
    const bool datagram = so->type != SockStream;
    if (datagram && !so->bound)
        return fail(app, cpu, wsa::Inval);
    if (datagram && from && (!fromlen || sreg32(app->getMemory<reg32>(fromlen)) < SockaddrSize))
        return fail(app, cpu, wsa::Fault);
    void* data = &app->getMemory<void>(buf);
    Address a;
    bool truncated = false;
    int r;
    while ((r = s_backend->recv(so->id, data, len, &a, (flags & MsgPeek) != 0, &truncated)) == -wsa::WouldBlock &&
           so->blocking)
    {
        if ((r = waitSocket(app, cpu, held, s, net::Readable)) < 0)
            return failed(app, cpu, r);
        so = find(s);
    }
    // Windows reports ICMP port unreachable as a reset.
    if (datagram && r == -wsa::ConnRefused)
        r = -wsa::ConnReset;
    if (r < 0)
        return failed(app, cpu, r);
    if (datagram && from)
        giveAddress(app, from, fromlen, a);
    if (truncated)
        return fail(app, cpu, wsa::MsgSize);
    return r;
}

}

void setBackend(net::Backend* backend)
{
    Held held;
    if (!s_state)
        s_chosen = backend;
}

bool localInterface(net::Interface* out)
{
    Held held;
    return s_backend && s_backend->localInterface(out) >= 0;
}

int WSAStartup(WinApplication* app, x86::CPU& cpu, WORD wVersionRequested, reg32 lpWSAData)
{
    RC_USE(cpu);
    const unsigned major = wVersionRequested & 0xff, minor = wVersionRequested >> 8;
    if (major == 0)
        return wsa::VerNotSupported;
    if (!lpWSAData)
        return wsa::Fault;
    const WORD version = major > 2 || (major == 2 && minor > 2) ? 0x0202
                       : major == 1 && minor > 1 ? 0x0101 : wVersionRequested;
    {
        Held held;
        if (!s_state)
        {
            net::Backend* backend = s_chosen ? s_chosen : &net::platformBackend();
            const int r = net::acquire(*backend);
            if (r < 0)
            {
                pf::logInfo("winsock: WSAStartup fails with %d", -r);
                return -r;
            }
            s_backend = backend;
            s_state = new State();
            net::Interface i;
            if (backend->localInterface(&i) >= 0)
                pf::logInfo("winsock: started, version %u.%u, interface %u.%u.%u.%u netmask %u.%u.%u.%u",
                            version & 0xff, version >> 8, i.ip >> 24, (i.ip >> 16) & 0xff, (i.ip >> 8) & 0xff,
                            i.ip & 0xff, i.netmask >> 24, (i.netmask >> 16) & 0xff, (i.netmask >> 8) & 0xff,
                            i.netmask & 0xff);
        }
        ++s_starts;
    }
    reg8* d = &app->getMemory<reg8>(lpWSAData);
    memset(d, 0, WsaDataSize);
    app->getMemory<reg16>(lpWSAData) = version;
    app->getMemory<reg16>(lpWSAData + 2) = 0x0202;
    strcpy(reinterpret_cast<char*>(d + 4), "WinSock 2.0");
    strcpy(reinterpret_cast<char*>(d + 4 + 257), "Running");
    if (major == 1)
    {
        app->getMemory<reg16>(lpWSAData + 390) = 32767;
        app->getMemory<reg16>(lpWSAData + 392) = 65467;
    }
    return 0;
}

int WSACleanup(WinApplication* app, x86::CPU& cpu)
{
    Held held;
    if (!s_state)
        return fail(app, cpu, wsa::NotInitialised);
    if (--s_starts == 0)
        stopAll();
    return 0;
}

// The calling thread's last error, as GetLastError.
int WSAGetLastError(WinApplication* app, x86::CPU& cpu)
{
    return int(app->getMemory<reg32>(cpu.efs + teb::LastError));
}

// SIO_ROUTING_INTERFACE_QUERY only; it completes at once.
int WSAIoctl(WinApplication* app, x86::CPU& cpu, SOCKET s, DWORD dwIoControlCode, reg32 lpvInBuffer,
             DWORD cbInBuffer, reg32 lpvOutBuffer, DWORD cbOutBuffer, reg32 lpcbBytesReturned,
             reg32 lpOverlapped, reg32 lpCompletionRoutine)
{
    Held held;
    if (!use(app, cpu, s))
        return SocketError;
    if (dwIoControlCode != SioRoutingInterfaceQuery || lpOverlapped || lpCompletionRoutine)
    {
        pf::logInfo("WSAIoctl: control code 0x%08x (overlapped 0x%08x) not supported, called from 0x%08x",
                    dwIoControlCode, lpOverlapped, callerAddress(app, cpu));
        return fail(app, cpu, wsa::Inval);
    }
    Address to, local;
    if (const int e = takeAddress(app, lpvInBuffer, int(cbInBuffer), &to))
        return fail(app, cpu, e);
    if (!lpcbBytesReturned)
        return fail(app, cpu, wsa::Fault);
    app->getMemory<reg32>(lpcbBytesReturned) = SockaddrSize;
    if (!lpvOutBuffer || cbOutBuffer < DWORD(SockaddrSize))
        return fail(app, cpu, wsa::Fault);
    if (const int r = route(to, &local))
        return failed(app, cpu, r);
    local.port = 0;
    writeAddress(app, lpvOutBuffer, local);
    return 0;
}

SOCKET socket(WinApplication* app, x86::CPU& cpu, int af, int type, int protocol)
{
    Held held;
    int error = 0;
    if (!s_state)
        error = wsa::NotInitialised;
    else if (af != AfInet)
        error = wsa::AfNoSupport;
    else if ((type == SockStream && protocol && protocol != IpProtoTcp) ||
             (type == SockDgram && protocol && protocol != IpProtoUdp))
        error = wsa::ProtoNoSupport;
    else if (type != SockStream && type != SockDgram && type != SockRaw)
        error = wsa::SockTNoSupport;
    if (error)
    {
        fail(app, cpu, error);
        return InvalidSocket;
    }
    const int slot = freeSlot();
    if (slot < 0)
    {
        fail(app, cpu, wsa::MFile);
        return InvalidSocket;
    }
    const int id = s_backend->open(type, protocol);
    if (id < 0)
    {
        failed(app, cpu, id);
        return InvalidSocket;
    }
    Socket& so = s_state->sockets[slot];
    so = Socket();
    so.id = id;
    so.type = type;
    return handleOf(slot);
}

int closesocket(WinApplication* app, x86::CPU& cpu, SOCKET s)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    s_backend->close(so->id);
    *so = Socket();
    return 0;
}

int shutdown(WinApplication* app, x86::CPU& cpu, SOCKET s, int how)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (how < 0 || how > 2)
        return fail(app, cpu, wsa::Inval);
    if (const int r = s_backend->shutdown(so->id, how))
        return failed(app, cpu, r);
    so->recvShut |= how != 1;
    so->sendShut |= how != 0;
    return 0;
}

int bind(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 name, int namelen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    Address a;
    if (const int e = takeAddress(app, name, namelen, &a))
        return fail(app, cpu, e);
    if (so->bound)
        return fail(app, cpu, wsa::Inval);
    if (const int r = s_backend->bind(so->id, a))
        return failed(app, cpu, r);
    so->bound = true;
    return 0;
}

int connect(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 name, int namelen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    Address a;
    if (const int e = takeAddress(app, name, namelen, &a))
        return fail(app, cpu, e);
    if (so->listening)
        return fail(app, cpu, wsa::Inval);
    const bool stream = so->type == SockStream;
    if (stream && (!a.ip || !a.port))
        return fail(app, cpu, wsa::AddrNotAvail);
    int r = s_backend->connect(so->id, a);
    if (stream && r == -wsa::WouldBlock)
    {
        so->bound = true;
        if (!so->blocking)
        {
            so->connecting = true;
            return fail(app, cpu, wsa::WouldBlock);
        }
        if ((r = waitSocket(app, cpu, held, s, net::Writable)) < 0)
            return failed(app, cpu, r);
        so = find(s);
        int error = 0;
        s_backend->getOption(so->id, Option::Error, &error);
        if (error)
            return fail(app, cpu, error);
    }
    if (r < 0)
        return failed(app, cpu, r);
    so->bound = so->connected = true;
    return 0;
}

int listen(WinApplication* app, x86::CPU& cpu, SOCKET s, int backlog)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (so->type != SockStream)
        return fail(app, cpu, wsa::OpNotSupp);
    if (!so->bound || so->connected)
        return fail(app, cpu, so->connected ? wsa::IsConn : wsa::Inval);
    if (const int r = s_backend->listen(so->id, std::max(1, std::min(backlog, 128))))
        return failed(app, cpu, r);
    so->listening = true;
    return 0;
}

SOCKET accept(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 addr, reg32 addrlen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return InvalidSocket;
    int error = !so->listening ? wsa::Inval
              : addr && (!addrlen || sreg32(app->getMemory<reg32>(addrlen)) < SockaddrSize) ? wsa::Fault : 0;
    Address peer;
    int id = -1;
    while (!error && (id = s_backend->accept(so->id, &peer)) == -wsa::WouldBlock && so->blocking)
    {
        error = -waitSocket(app, cpu, held, s, net::Readable);
        so = find(s);
    }
    if (!error && id < 0)
        error = -id;
    const int slot = error ? -1 : freeSlot();
    if (!error && slot < 0)
    {
        s_backend->close(id);
        error = wsa::MFile;
    }
    if (error)
    {
        fail(app, cpu, error);
        return InvalidSocket;
    }
    Socket& added = s_state->sockets[slot];
    added = Socket();
    added.id = id;
    added.type = SockStream;
    added.blocking = so->blocking;
    added.bound = added.connected = true;
    if (addr)
        giveAddress(app, addr, addrlen, peer);
    return handleOf(slot);
}

// FIONBIO and FIONREAD.
int ioctlsocket(WinApplication* app, x86::CPU& cpu, SOCKET s, LONG cmd, reg32 argp)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (!argp)
        return fail(app, cpu, wsa::Fault);
    if (reg32(cmd) == FionBio)
    {
        so->blocking = app->getMemory<reg32>(argp) == 0;
        return 0;
    }
    if (reg32(cmd) == FionRead)
    {
        const int r = s_backend->pending(so->id);
        if (r < 0)
            return failed(app, cpu, r);
        app->getMemory<reg32>(argp) = reg32(r);
        return 0;
    }
    return fail(app, cpu, wsa::Inval);
}

// The backend option; false when the socket type lacks it.
static bool optionOf(const Socket& so, int level, int optname, Option* option, bool* flag)
{
    *flag = false;
    const bool stream = so.type == SockStream;
    if (level == IpProtoTcp)
    {
        *option = Option::NoDelay;
        *flag = true;
        return optname == TcpNoDelay && stream;
    }
    if (level == IpProtoIp)
    {
        *option = Option::Ttl;
        return optname == IpTtl;
    }
    switch (optname)
    {
    case SoBroadcast:   *option = Option::Broadcast; *flag = true; return !stream;
    case SoReuseAddr:   *option = Option::ReuseAddr; *flag = true; return true;
    case SoKeepAlive:   *option = Option::KeepAlive; *flag = true; return stream;
    case SoRcvBuf:      *option = Option::RcvBuf; return true;
    case SoSndBuf:      *option = Option::SndBuf; return true;
    case SoLinger:      *option = Option::Linger; return stream;
    default:            return false;
    }
}

// Values are 4 bytes; SO_LINGER is two WORDs.
int setsockopt(WinApplication* app, x86::CPU& cpu, SOCKET s, int level, int optname, reg32 optval, int optlen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (level != SolSocket && level != IpProtoTcp && level != IpProtoIp)
        return fail(app, cpu, wsa::Inval);
    Option option;
    bool flag;
    if (!optionOf(*so, level, optname, &option, &flag))
        return fail(app, cpu, wsa::NoProtoOpt);
    if (!optval || optlen < 4)
        return fail(app, cpu, wsa::Fault);
    int value = int(app->getMemory<reg32>(optval));
    if (option == Option::Linger)
        value = app->getMemory<reg16>(optval) ? int(app->getMemory<reg16>(optval + 2)) : -1;
    else if (flag)
        value = value != 0;
    if (const int r = s_backend->setOption(so->id, option, value))
        return failed(app, cpu, r);
    return 0;
}

int getsockopt(WinApplication* app, x86::CPU& cpu, SOCKET s, int level, int optname, reg32 optval, reg32 optlen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (level != SolSocket && level != IpProtoTcp && level != IpProtoIp)
        return fail(app, cpu, wsa::Inval);
    if (!optval || !optlen || sreg32(app->getMemory<reg32>(optlen)) < 4)
        return fail(app, cpu, wsa::Fault);
    int value = 0;
    Option option;
    bool flag;
    if (level == SolSocket && optname == SoType)
    {
        value = so->type;
    }
    else if (level == SolSocket && optname == SoAcceptConn)
    {
        value = so->listening;
    }
    else if (level == SolSocket && optname == SoError)
    {
        value = so->connectError;
        so->connectError = 0;
        if (!value)
            s_backend->getOption(so->id, Option::Error, &value);
    }
    else if (optionOf(*so, level, optname, &option, &flag))
    {
        if (const int r = s_backend->getOption(so->id, option, &value))
            return failed(app, cpu, r);
        if (flag)
            value = value != 0;
    }
    else
    {
        return fail(app, cpu, wsa::NoProtoOpt);
    }
    if (level == SolSocket && optname == SoLinger)
    {
        app->getMemory<reg16>(optval) = value >= 0;
        app->getMemory<reg16>(optval + 2) = reg16(value >= 0 ? value : 0);
    }
    else
    {
        app->getMemory<reg32>(optval) = reg32(value);
    }
    app->getMemory<reg32>(optlen) = 4;
    return 0;
}

int send(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags)
{
    return sendTo(app, cpu, s, buf, len, flags, 0, 0);
}

int sendto(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags, reg32 to, int tolen)
{
    return sendTo(app, cpu, s, buf, len, flags, to, tolen);
}

int recv(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags)
{
    return recvFrom(app, cpu, s, buf, len, flags, 0, 0);
}

int recvfrom(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 buf, int len, int flags, reg32 from,
             reg32 fromlen)
{
    return recvFrom(app, cpu, s, buf, len, flags, from, fromlen);
}

// Failed non-blocking connects land in the except set.
int select(WinApplication* app, x86::CPU& cpu, int nfds, reg32 readfds, reg32 writefds, reg32 exceptfds,
           reg32 timeout)
{
    RC_USE(nfds);
    Held held;
    if (!s_state)
        return fail(app, cpu, wsa::NotInitialised);
    const reg32 sets[3] = { readfds, writefds, exceptfds };
    reg32 counts[3] = {};
    reg32 total = 0;
    for (int k = 0; k < 3; ++k)
    {
        if (!sets[k])
            continue;
        counts[k] = app->getMemory<reg32>(sets[k]);
        if (counts[k] > reg32(MaxSockets))
            return fail(app, cpu, wsa::Inval);
        total += counts[k];
    }
    int64_t timeoutUs = -1;
    if (timeout)
    {
        const sreg32 seconds = sreg32(app->getMemory<reg32>(timeout));
        const sreg32 micros = sreg32(app->getMemory<reg32>(timeout + 4));
        if (seconds < 0 || micros < 0)
            return fail(app, cpu, wsa::Inval);
        timeoutUs = int64_t(seconds) * 1000000 + micros;
    }
    if (!total)
        return fail(app, cpu, wsa::Inval);
    net::PollEntry entries[MaxSockets];
    SOCKET handles[MaxSockets];
    int n = 0;
    for (int k = 0; k < 3; ++k)
    {
        for (reg32 i = 0; i < counts[k]; ++i)
        {
            const SOCKET h = app->getMemory<reg32>(sets[k] + 4 + 4 * i);
            const Socket* so = find(h);
            if (!so)
                return fail(app, cpu, wsa::NotSock);
            int j = 0;
            while (j < n && handles[j] != h)
                ++j;
            if (j == n)
            {
                handles[n] = h;
                entries[n++] = { so->id, 0, 0 };
            }
            entries[j].want |= k == 0 ? net::Readable : net::Writable;
        }
    }
    int r = s_backend->poll(entries, n, 0);
    if (r == 0 && timeoutUs != 0)
        r = waitPoll(app, cpu, held, entries, n, timeoutUs);
    if (r < 0)
        return failed(app, cpu, r);
    if (!s_state)
        return fail(app, cpu, wsa::Intr);
    unsigned found[MaxSockets];
    for (int j = 0; j < n; ++j)
    {
        found[j] = 0;
        Socket* so = find(handles[j]);
        const unsigned got = entries[j].ready;
        if (!so || so->id != entries[j].id)
            continue;
        if (so->connecting)
        {
            if (!(got & (net::Writable | net::Failed)))
                continue;
            int error = 0;
            s_backend->getOption(so->id, Option::Error, &error);
            so->connecting = false;
            so->connectError = error;
            so->connected = !error;
            found[j] = error ? 4 : 2 | ((got & net::Readable) ? 1 : 0);
            continue;
        }
        found[j] = ((got & (net::Readable | net::Failed)) ? 1 : 0) | ((got & net::Writable) ? 2 : 0);
    }
    int ready = 0;
    for (int k = 0; k < 3; ++k)
    {
        reg32 kept = 0;
        for (reg32 i = 0; i < counts[k]; ++i)
        {
            const SOCKET h = app->getMemory<reg32>(sets[k] + 4 + 4 * i);
            int j = 0;
            while (j < n && handles[j] != h)
                ++j;
            if (j < n && (found[j] & (1u << k)))
                app->getMemory<reg32>(sets[k] + 4 + 4 * kept++) = h;
        }
        if (sets[k])
            app->getMemory<reg32>(sets[k]) = kept;
        ready += int(kept);
    }
    return ready;
}

int getpeername(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 name, reg32 namelen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (!name || !namelen || sreg32(app->getMemory<reg32>(namelen)) < SockaddrSize)
        return fail(app, cpu, wsa::Fault);
    Address a;
    if (const int r = s_backend->peerName(so->id, &a))
        return failed(app, cpu, r);
    giveAddress(app, name, namelen, a);
    return 0;
}

int getsockname(WinApplication* app, x86::CPU& cpu, SOCKET s, reg32 name, reg32 namelen)
{
    Held held;
    Socket* so = use(app, cpu, s);
    if (!so)
        return SocketError;
    if (!name || !namelen || sreg32(app->getMemory<reg32>(namelen)) < SockaddrSize)
        return fail(app, cpu, wsa::Fault);
    if (!so->bound)
        return fail(app, cpu, wsa::Inval);
    Address a;
    if (const int r = s_backend->localName(so->id, &a))
        return failed(app, cpu, r);
    giveAddress(app, name, namelen, a);
    return 0;
}

// Local host name, localhost and dotted quads; no DNS.
reg32 gethostbyname(WinApplication* app, x86::CPU& cpu, LPCSTR name)
{
    Held held;
    if (!s_state)
    {
        fail(app, cpu, wsa::NotInitialised);
        return 0;
    }
    char host[256] = {};
    s_backend->hostName(host, sizeof(host) - 1);
    reg32 ip = 0;
    const char* label = name;
    if (!name || !*name || !strcasecmp(name, host))
    {
        net::Interface i;
        ip = s_backend->localInterface(&i) >= 0 ? i.ip : 0x7f000001;
        label = host;
    }
    else if (!strcasecmp(name, "localhost"))
    {
        ip = 0x7f000001;
    }
    else if (!parseDotted(name, &ip))
    {
        fail(app, cpu, wsa::HostNotFound);
        return 0;
    }
    if (!s_state->hostent && !(s_state->hostent = heap::allocate(HostentSize, true)))
    {
        fail(app, cpu, wsa::NoBufs);
        return 0;
    }
    const reg32 h = s_state->hostent;
    app->getMemory<reg32>(h) = h + 32;
    app->getMemory<reg32>(h + 4) = h + 16;
    app->getMemory<reg16>(h + 8) = AfInet;
    app->getMemory<reg16>(h + 10) = 4;
    app->getMemory<reg32>(h + 12) = h + 20;
    app->getMemory<reg32>(h + 16) = 0;
    app->getMemory<reg32>(h + 20) = h + 28;
    app->getMemory<reg32>(h + 24) = 0;
    reg8* address = &app->getMemory<reg8>(h + 28);
    address[0] = reg8(ip >> 24);
    address[1] = reg8(ip >> 16);
    address[2] = reg8(ip >> 8);
    address[3] = reg8(ip);
    char copy[256];
    strncpy(copy, label, 255);
    copy[255] = 0;
    strcpy(&app->getMemory<char>(h + 32), copy);
    return h;
}

int gethostname(WinApplication* app, x86::CPU& cpu, reg32 name, int namelen)
{
    Held held;
    if (!s_state)
        return fail(app, cpu, wsa::NotInitialised);
    char host[256] = {};
    if (const int r = s_backend->hostName(host, sizeof(host) - 1))
        return failed(app, cpu, r);
    if (!name || namelen < int(strlen(host)) + 1)
        return fail(app, cpu, wsa::Fault);
    strcpy(&app->getMemory<char>(name), host);
    return 0;
}

reg32 (htonl)(WinApplication*, x86::CPU&, reg32 hostlong)
{
    return __builtin_bswap32(hostlong);
}

reg32 (htons)(WinApplication*, x86::CPU&, reg32 hostshort)
{
    return __builtin_bswap16(uint16_t(hostshort));
}

reg32 (ntohl)(WinApplication*, x86::CPU&, reg32 netlong)
{
    return __builtin_bswap32(netlong);
}

reg32 (ntohs)(WinApplication*, x86::CPU&, reg32 netshort)
{
    return __builtin_bswap16(uint16_t(netshort));
}

}}
