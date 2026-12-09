// The game's cloud uploads (uploader.h).

#include "uploader.h"
#include "stream_http.h"
#include <platform/log.h>
#include <algorithm>

namespace ug2 { namespace cloud {

Uploader::Uploader(Options options) : m_o(std::move(options)), m_wake("cloud_upload", 0)
{
    if (!m_o.transport)
        m_o.transport.reset(new StreamTransport(m_o.server, m_o.userAgent.c_str()));
}

Uploader::~Uploader()
{
    stop();
    if (!m_o.passphrase.empty())
        std::fill(m_o.passphrase.begin(), m_o.passphrase.end(), '\0');
}

void Uploader::start()
{
    if (readState(m_o.folder).pending)
        m_retryMs = m_o.startRetryMs;
    m_thread.reset(new pf::Thread("cloud_upload", &Uploader::entry, this, m_o.priority, 256 * 1024, m_o.cpuMask));
    m_thread->start();
}

void Uploader::saved()
{
    m_wake.post();
}

void Uploader::stop()
{
    if (!m_thread)
        return;
    m_stop.store(true);
    m_wake.post();
    m_thread->join();
    m_thread.reset();
}

int Uploader::entry(void* self)
{
    return static_cast<Uploader*>(self)->run();
}

bool Uploader::drain()
{
    bool any = false;
    while (m_wake.tryWait())
        any = true;
    return any;
}

int Uploader::run()
{
    for (;;)
    {
        bool saved = m_retryMs ? m_wake.waitFor(m_retryMs) : (m_wake.wait(), true);
        if (m_stop.load())
            return 0;
        saved = drain() || saved;
        if (saved && !markPending(m_o.folder))
            pf::logError("cloud saves: %s/%s not written: the pending upload is not marked", m_o.folder.c_str(), StateName);
        while (m_wake.waitFor(m_o.quietMs))
        {
            if (m_stop.load())
                return 0;
            drain();
        }
        if (m_stop.load())
            return 0;
        if (m_blocked.load())
        {
            m_retryMs = 0;
            continue;
        }
        attempt();
    }
}

void Uploader::attempt()
{
    if (!m_keys)
    {
        std::unique_ptr<Keys> keys(new Keys());
        const bool made = makeKeys(m_o.passphrase, keys.get());
        std::fill(m_o.passphrase.begin(), m_o.passphrase.end(), '\0');
        m_o.passphrase.clear();
        if (!made)
        {
            pf::logError("cloud saves: no key from revived_passphrase: nothing is uploaded this run");
            m_blocked.store(true);
            m_last.store(int(Result::Failed));
            return;
        }
        m_keys = std::move(keys);
    }
    ++m_attempts;
    if (m_o.netUp && !m_o.netUp())
    {
        pf::logInfo("cloud saves (after a save): no network: upload pending");
        m_last.store(int(Result::Offline));
    }
    else
    {
        Vault vault(m_o.folder, *m_keys, *m_o.transport, m_o.random, "after a save", &m_stop);
        m_last.store(int(vault.upload().result));
        if (m_o.netDown)
            m_o.netDown();
    }
    switch (Result(m_last.load()))
    {
    case Result::Offline:
    case Result::Failed:
        m_backoffMs = m_backoffMs ? std::min(m_backoffMs * 2, m_o.maxRetryMs) : m_o.firstRetryMs;
        m_retryMs = m_backoffMs;
        break;
    case Result::Conflict:
        m_blocked.store(true);
        m_retryMs = 0;
        break;
    default:
        m_backoffMs = 0;
        m_retryMs = 0;
        break;
    }
}

}}
