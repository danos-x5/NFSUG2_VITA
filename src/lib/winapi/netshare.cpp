// Shared start and stop of the socket backends, so Winsock and free roam never stop each other's network.
#include <winapi/netbackend.h>
#include <platform/sync.h>

namespace win32 { namespace net
{

namespace
{

struct Holder
{
    const Backend* backend;
    int            count;
};

const int MaxBackends = 4;
Holder s_holders[MaxBackends];

pf::Mutex& lock()
{
    static pf::Mutex mutex("net_share");
    return mutex;
}

Holder* find(const Backend* backend)
{
    for (Holder& h : s_holders)
        if (h.backend == backend && h.count > 0)
            return &h;
    return nullptr;
}

}

int acquire(Backend& backend)
{
    pf::LockGuard guard(lock());
    if (Holder* h = find(&backend))
    {
        ++h->count;
        return 0;
    }
    for (Holder& h : s_holders)
    {
        if (h.count > 0)
            continue;
        const int r = backend.start();
        if (r < 0)
            return r;
        h.backend = &backend;
        h.count = 1;
        return 0;
    }
    return -wsa::NoBufs;
}

void release(Backend& backend)
{
    pf::LockGuard guard(lock());
    Holder* h = find(&backend);
    if (!h)
        return;
    if (--h->count == 0)
    {
        h->backend = nullptr;
        backend.stop();
    }
}

int users(const Backend& backend)
{
    pf::LockGuard guard(lock());
    const Holder* h = find(&backend);
    return h ? h->count : 0;
}

}}
