// SceNet backend of the Winsock layer. The module, a small libnet pool and NetCtl exist only between start and
// stop.
#include <winapi/netbackend.h>
#include <platform/log.h>

#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

#include <cstdlib>
#include <cstring>

namespace win32 { namespace net
{

namespace
{

const int PoolBytes = 64 * 1024;
const int MaxPoll = 64;

int wsaError(int r)
{
    if ((uint32_t(r) & 0xffffff00u) != 0x80410100u)
        return -wsa::SysCallFailure;
    const int e = r & 0xff;
    switch (e)
    {
    case SCE_NET_EBADF:         return -wsa::NotSock;
    case SCE_NET_EAGAIN:
    case SCE_NET_EINPROGRESS:   return -wsa::WouldBlock;
    case SCE_NET_EPIPE:         return -wsa::ConnReset;
    case SCE_NET_ENOMEM:
    case SCE_NET_ENOTINIT:
    case SCE_NET_ENOLIBMEM:     return -wsa::NoBufs;
    case SCE_NET_EINTR:
    case SCE_NET_EACCES:
    case SCE_NET_EFAULT:
    case SCE_NET_EINVAL:
    case SCE_NET_EMFILE:        return -(10000 + e);
    default:
        // Winsock numbers these BSD errnos 10000 higher.
        return e >= SCE_NET_EALREADY && e <= SCE_NET_EHOSTUNREACH ? -(10000 + e) : -wsa::SysCallFailure;
    }
}

int result(int r)
{
    return r < 0 ? wsaError(r) : r;
}

SceNetSockaddrIn toNative(const Address& a)
{
    SceNetSockaddrIn s;
    memset(&s, 0, sizeof(s));
    s.sin_len = sizeof(s);
    s.sin_family = SCE_NET_AF_INET;
    s.sin_port = sceNetHtons(a.port);
    s.sin_addr.s_addr = sceNetHtonl(a.ip);
    return s;
}

Address fromNative(const SceNetSockaddrIn& s)
{
    Address a;
    a.ip = sceNetNtohl(s.sin_addr.s_addr);
    a.port = sceNetNtohs(s.sin_port);
    return a;
}

bool optionName(Option option, int* level, int* name)
{
    *level = SCE_NET_SOL_SOCKET;
    switch (option)
    {
    case Option::Broadcast: *name = SCE_NET_SO_BROADCAST; return true;
    case Option::ReuseAddr: *name = SCE_NET_SO_REUSEADDR; return true;
    case Option::KeepAlive: *name = SCE_NET_SO_KEEPALIVE; return true;
    case Option::RcvBuf:    *name = SCE_NET_SO_RCVBUF; return true;
    case Option::SndBuf:    *name = SCE_NET_SO_SNDBUF; return true;
    case Option::Error:     *name = SCE_NET_SO_ERROR; return true;
    case Option::NoDelay:   *level = SCE_NET_IPPROTO_TCP; *name = SCE_NET_TCP_NODELAY; return true;
    case Option::Ttl:       *level = SCE_NET_IPPROTO_IP; *name = SCE_NET_IP_TTL; return true;
    default:                return false;
    }
}

bool parseIp(const char* text, uint32_t* ip)
{
    SceNetInAddr a;
    if (sceNetInetPton(SCE_NET_AF_INET, text, &a) != 1)
        return false;
    *ip = sceNetNtohl(a.s_addr);
    return true;
}

class SceNetBackend : public Backend
{
public:
    int start() override
    {
        if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NET) != SCE_SYSMODULE_LOADED)
        {
            const int r = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
            if (r < 0)
            {
                pf::logError("winsock: SceNet module load failed (0x%08x)", unsigned(r));
                return -wsa::SysNotReady;
            }
            m_module = true;
        }
        m_pool = malloc(PoolBytes);
        SceNetInitParam param = { m_pool, PoolBytes, 0 };
        const int net = m_pool ? sceNetInit(&param) : -1;
        if (net < 0)
        {
            free(m_pool);
            m_pool = nullptr;
            // Someone else's libnet is fine; anything else is not.
            if (net != int(SCE_NET_ERROR_EBUSY))
            {
                pf::logError("winsock: sceNetInit failed (0x%08x)", unsigned(net));
                stop();
                return -wsa::SysNotReady;
            }
        }
        else
        {
            m_net = true;
        }
        const int ctl = sceNetCtlInit();
        m_ctl = ctl >= 0;
        int state = 0;
        if (sceNetCtlInetGetState(&state) < 0 || state != SCE_NETCTL_STATE_CONNECTED)
        {
            pf::logInfo("winsock: no network connection (NetCtl state %d)", state);
            stop();
            return -wsa::SysNotReady;
        }
        return 0;
    }

    void stop() override
    {
        if (m_ctl)
            sceNetCtlTerm();
        if (m_net)
            sceNetTerm();
        if (m_module)
            sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        free(m_pool);
        m_pool = nullptr;
        m_ctl = m_net = m_module = false;
    }

    int open(int type, int protocol) override
    {
        const int kind = type == 1 ? SCE_NET_SOCK_STREAM : type == 2 ? SCE_NET_SOCK_DGRAM : SCE_NET_SOCK_RAW;
        const int id = sceNetSocket("winsock", SCE_NET_AF_INET, kind, protocol);
        if (id < 0)
            return wsaError(id);
        const int one = 1;
        sceNetSetsockopt(id, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
        return id;
    }

    int close(int id) override { return result(sceNetSocketClose(id)); }

    int bind(int id, const Address& address) override
    {
        const SceNetSockaddrIn s = toNative(address);
        return result(sceNetBind(id, reinterpret_cast<const SceNetSockaddr*>(&s), sizeof(s)));
    }

    int connect(int id, const Address& address) override
    {
        const SceNetSockaddrIn s = toNative(address);
        return result(sceNetConnect(id, reinterpret_cast<const SceNetSockaddr*>(&s), sizeof(s)));
    }

    int listen(int id, int backlog) override { return result(sceNetListen(id, backlog)); }

    int accept(int id, Address* peer) override
    {
        SceNetSockaddrIn s;
        unsigned int length = sizeof(s);
        const int r = sceNetAccept(id, reinterpret_cast<SceNetSockaddr*>(&s), &length);
        if (r < 0)
            return wsaError(r);
        const int one = 1;
        sceNetSetsockopt(r, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
        if (peer)
            *peer = fromNative(s);
        return r;
    }

    int send(int id, const void* data, int size, const Address* to) override
    {
        if (!to)
            return result(sceNetSend(id, data, unsigned(size), 0));
        const SceNetSockaddrIn s = toNative(*to);
        return result(sceNetSendto(id, data, unsigned(size), 0, reinterpret_cast<const SceNetSockaddr*>(&s),
                                   sizeof(s)));
    }

    // SceNet does not report truncated datagrams.
    int recv(int id, void* data, int size, Address* from, bool peek, bool* truncated) override
    {
        SceNetSockaddrIn s;
        memset(&s, 0, sizeof(s));
        unsigned int length = sizeof(s);
        const int r = sceNetRecvfrom(id, data, unsigned(size), peek ? SCE_NET_MSG_PEEK : 0,
                                     reinterpret_cast<SceNetSockaddr*>(&s), &length);
        if (r < 0)
            return wsaError(r);
        if (from)
            *from = fromNative(s);
        if (truncated)
            *truncated = false;
        return r;
    }

    int shutdown(int id, int how) override
    {
        return result(sceNetShutdown(id, how == 0 ? SCE_NET_SHUT_RD : how == 1 ? SCE_NET_SHUT_WR : SCE_NET_SHUT_RDWR));
    }

    int setOption(int id, Option option, int value) override
    {
        if (option == Option::Linger)
        {
            const SceNetLinger l = { value >= 0, value >= 0 ? value : 0 };
            return result(sceNetSetsockopt(id, SCE_NET_SOL_SOCKET, SCE_NET_SO_LINGER, &l, sizeof(l)));
        }
        int level, name;
        if (!optionName(option, &level, &name))
            return -wsa::NoProtoOpt;
        if (option == Option::ReuseAddr)
        {
            const int r = sceNetSetsockopt(id, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEPORT, &value, sizeof(value));
            if (r < 0)
                return wsaError(r);
        }
        return result(sceNetSetsockopt(id, level, name, &value, sizeof(value)));
    }

    int getOption(int id, Option option, int* value) override
    {
        if (option == Option::Linger)
        {
            SceNetLinger l;
            unsigned int length = sizeof(l);
            const int r = sceNetGetsockopt(id, SCE_NET_SOL_SOCKET, SCE_NET_SO_LINGER, &l, &length);
            if (r < 0)
                return wsaError(r);
            *value = l.l_onoff ? l.l_linger : -1;
            return 0;
        }
        int level, name;
        if (!optionName(option, &level, &name))
            return -wsa::NoProtoOpt;
        unsigned int length = sizeof(*value);
        const int r = sceNetGetsockopt(id, level, name, value, &length);
        if (r < 0)
            return wsaError(r);
        if (option == Option::Error)
            *value = *value ? -wsaError(int(0x80410100u | unsigned(*value & 0xff))) : 0;
        return 0;
    }

    int localName(int id, Address* address) override
    {
        SceNetSockaddrIn s;
        unsigned int length = sizeof(s);
        const int r = sceNetGetsockname(id, reinterpret_cast<SceNetSockaddr*>(&s), &length);
        if (r < 0)
            return wsaError(r);
        *address = fromNative(s);
        return 0;
    }

    int peerName(int id, Address* address) override
    {
        SceNetSockaddrIn s;
        unsigned int length = sizeof(s);
        const int r = sceNetGetpeername(id, reinterpret_cast<SceNetSockaddr*>(&s), &length);
        if (r < 0)
            return wsaError(r);
        *address = fromNative(s);
        return 0;
    }

    int pending(int id) override
    {
        SceNetSockInfo info;
        memset(&info, 0, sizeof(info));
        const int r = sceNetGetSockInfo(id, &info, 1, 0);
        return r < 0 ? wsaError(r) : info.recv_queue_length;
    }

    // A fresh epoll set per call keeps callers apart.
    int poll(PollEntry* entries, int count, int timeoutUs) override
    {
        if (count > MaxPoll)
            return -wsa::Inval;
        const int eid = sceNetEpollCreate("winsock", 0);
        if (eid < 0)
            return wsaError(eid);
        for (int i = 0; i < count; ++i)
        {
            SceNetEpollEvent e;
            memset(&e, 0, sizeof(e));
            e.events = ((entries[i].want & Readable) ? SCE_NET_EPOLLIN : 0) |
                       ((entries[i].want & Writable) ? SCE_NET_EPOLLOUT : 0);
            e.data.u32 = unsigned(i);
            entries[i].ready = 0;
            const int r = sceNetEpollControl(eid, SCE_NET_EPOLL_CTL_ADD, entries[i].id, &e);
            if (r < 0)
            {
                sceNetEpollDestroy(eid);
                return wsaError(r);
            }
        }
        SceNetEpollEvent events[MaxPoll];
        const int n = sceNetEpollWait(eid, events, count, timeoutUs);
        sceNetEpollDestroy(eid);
        if (n < 0)
            return int(n) == int(SCE_NET_ERROR_ETIMEDOUT) ? 0 : wsaError(n);
        int ready = 0;
        for (int i = 0; i < n; ++i)
        {
            const unsigned index = events[i].data.u32;
            if (index >= unsigned(count))
                continue;
            const unsigned e = events[i].events;
            entries[index].ready = ((e & SCE_NET_EPOLLIN) ? Readable : 0) | ((e & SCE_NET_EPOLLOUT) ? Writable : 0) |
                                   ((e & (SCE_NET_EPOLLERR | SCE_NET_EPOLLHUP)) ? Failed : 0);
            ready += entries[index].ready != 0;
        }
        return ready;
    }

    int hostName(char* name, int size) override
    {
        static const char Name[] = "PSVita";
        if (size < int(sizeof(Name)))
            return -wsa::Fault;
        memcpy(name, Name, sizeof(Name));
        return 0;
    }

    int localInterface(Interface* out) override
    {
        SceNetCtlInfo ip, mask;
        if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &ip) < 0 ||
            sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask) < 0 ||
            !parseIp(ip.ip_address, &out->ip) || !parseIp(mask.netmask, &out->netmask))
            return -wsa::NetDown;
        return 0;
    }

private:
    void* m_pool = nullptr;
    bool  m_module = false;
    bool  m_net = false;
    bool  m_ctl = false;
};

}

Backend& platformBackend()
{
    static SceNetBackend s_backend;
    return s_backend;
}

}}
