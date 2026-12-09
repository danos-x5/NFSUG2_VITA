#ifndef WINAPI_NETBACKEND_H_
#define WINAPI_NETBACKEND_H_

#include <cstdint>

// IPv4 sockets under the Winsock layer: SceNet on the Vita, BSD sockets on the host. A virtual LAN can replace either.
namespace win32 { namespace net
{

// Winsock error codes; backends return them negated.
namespace wsa
{
enum : int
{
    Intr            = 10004,
    BadF            = 10009,
    Access          = 10013,
    Fault           = 10014,
    Inval           = 10022,
    MFile           = 10024,
    WouldBlock      = 10035,
    InProgress      = 10036,
    Already         = 10037,
    NotSock         = 10038,
    DestAddrReq     = 10039,
    MsgSize         = 10040,
    ProtoType       = 10041,
    NoProtoOpt      = 10042,
    ProtoNoSupport  = 10043,
    SockTNoSupport  = 10044,
    OpNotSupp       = 10045,
    PfNoSupport     = 10046,
    AfNoSupport     = 10047,
    AddrInUse       = 10048,
    AddrNotAvail    = 10049,
    NetDown         = 10050,
    NetUnreach      = 10051,
    NetReset        = 10052,
    ConnAborted     = 10053,
    ConnReset       = 10054,
    NoBufs          = 10055,
    IsConn          = 10056,
    NotConn         = 10057,
    Shutdown        = 10058,
    TimedOut        = 10060,
    ConnRefused     = 10061,
    HostDown        = 10064,
    HostUnreach     = 10065,
    SysNotReady     = 10091,
    VerNotSupported = 10092,
    NotInitialised  = 10093,
    SysCallFailure  = 10107,
    HostNotFound    = 11001,
};
}

// Host byte order.
struct Address
{
    uint32_t ip = 0;
    uint16_t port = 0;
};

struct Interface
{
    uint32_t ip = 0;
    uint32_t netmask = 0;
};

enum class Option
{
    Broadcast,
    ReuseAddr,
    KeepAlive,
    RcvBuf,
    SndBuf,
    Error,
    Linger,     // seconds, or -1 when off
    NoDelay,
    Ttl,
};

enum Ready : unsigned
{
    Readable        = 1,
    Writable        = 2,
    Failed          = 4,   // error or hang-up
};

struct PollEntry
{
    int      id;
    unsigned want;
    unsigned ready;
};

// Results: 0, a count or an id on success, a negated wsa code on failure. Sockets never block; callers wait in poll.
class Backend
{
public:
    virtual ~Backend() {}

    // -SysNotReady when there is no network.
    virtual int start() = 0;
    virtual void stop() = 0;

    // Winsock type: 1 stream, 2 datagram, 3 raw.
    virtual int open(int type, int protocol) = 0;
    virtual int close(int id) = 0;
    virtual int bind(int id, const Address& address) = 0;
    // -WouldBlock while a stream connects.
    virtual int connect(int id, const Address& address) = 0;
    virtual int listen(int id, int backlog) = 0;
    virtual int accept(int id, Address* peer) = 0;
    // to: null for the connected peer.
    virtual int send(int id, const void* data, int size, const Address* to) = 0;
    // truncated: the datagram was longer, where the backend knows.
    virtual int recv(int id, void* data, int size, Address* from, bool peek, bool* truncated) = 0;
    virtual int shutdown(int id, int how) = 0;
    virtual int setOption(int id, Option option, int value) = 0;
    virtual int getOption(int id, Option option, int* value) = 0;
    virtual int localName(int id, Address* address) = 0;
    virtual int peerName(int id, Address* address) = 0;
    // Bytes waiting to be read.
    virtual int pending(int id) = 0;
    // Sets ready flags; returns how many entries are ready.
    virtual int poll(PollEntry* entries, int count, int timeoutUs) = 0;
    virtual int hostName(char* name, int size) = 0;
    virtual int localInterface(Interface* out) = 0;
};

// SceNet (src/platform/netbackend.cpp) or BSD sockets (src/host/netbackend.cpp).
Backend& platformBackend();

// Shared start and stop (Winsock, free roam): start at the first acquire, stop at the last release.
int acquire(Backend& backend);
void release(Backend& backend);
// Holders of a backend now.
int users(const Backend& backend);

}}

#endif
