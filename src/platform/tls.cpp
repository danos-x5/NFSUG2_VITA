// Client streams (include/platform/tls.h): non-blocking sockets whose connect, handshake and writes wait with a
// deadline; Mbed TLS (NFSU_TLS) reads and writes through two callbacks that turn EAGAIN into WANT_READ / WANT_WRITE.
#include <platform/tls.h>
#include <platform/log.h>
#include <platform/time.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef __vita__
#include <psp2/kernel/rng.h>
#include <psp2/net/net.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifdef NFSU_TLS
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#ifdef MBEDTLS_PSA_CRYPTO_C
#include <psa/crypto.h>
#endif
#endif

namespace pf { namespace tls
{

namespace
{

uint64_t nowMs()
{
    return pf::ticksUs() / 1000;
}

const uint32_t AbortSliceMs = 25;

// Socket results: bytes, -1 would block, -2 failed (*error set).
#ifdef __vita__
bool wouldBlock(int r) { return r < 0 && ((r & 0xff) == SCE_NET_EAGAIN || (r & 0xff) == SCE_NET_EINPROGRESS); }

int sockSend(int s, const void* p, size_t n, int* error)
{
    const int r = sceNetSend(s, p, n, 0);
    if (r < 0 && !wouldBlock(r))
        *error = r;
    return r >= 0 ? r : wouldBlock(r) ? -1 : -2;
}

int sockRecv(int s, void* p, size_t n, int* error)
{
    const int r = sceNetRecv(s, p, n, 0);
    if (r < 0 && !wouldBlock(r))
        *error = r;
    return r >= 0 ? r : wouldBlock(r) ? -1 : -2;
}

std::string sockErrorText(int error)
{
    static const struct { int code; const char* name; } names[] = {
        { SCE_NET_EPIPE, "EPIPE" }, { SCE_NET_ENOMEM, "ENOMEM" }, { SCE_NET_ENETDOWN, "ENETDOWN" },
        { SCE_NET_ENETUNREACH, "ENETUNREACH" }, { SCE_NET_ENETRESET, "ENETRESET" }, { SCE_NET_ECONNABORTED, "ECONNABORTED" },
        { SCE_NET_ECONNRESET, "ECONNRESET" }, { SCE_NET_ENOBUFS, "ENOBUFS" }, { SCE_NET_ENOTCONN, "ENOTCONN" },
        { SCE_NET_ETIMEDOUT, "ETIMEDOUT" }, { SCE_NET_ECONNREFUSED, "ECONNREFUSED" }, { SCE_NET_EHOSTDOWN, "EHOSTDOWN" },
        { SCE_NET_EHOSTUNREACH, "EHOSTUNREACH" },
    };
    const char* name = "";
    for (const auto& n : names)
        if ((error & 0xff) == n.code && (uint32_t(error) & 0xffffff00u) == 0x80410100u)
            name = n.name;
    char t[48];
    snprintf(t, sizeof(t), "socket error 0x%08X%s%s%s", unsigned(error), *name ? " (" : "", name, *name ? ")" : "");
    return t;
}

bool resolve(const char* host, uint32_t timeoutMs, uint32_t* ip, std::string& why, std::atomic<int>* active)
{
    SceNetInAddr a;
    a.s_addr = 0;
    if (sceNetInetPton(SCE_NET_AF_INET, host, &a) != 1)
    {
        const int resolver = sceNetResolverCreate("tls", nullptr, 0);
        if (resolver < 0)
        {
            why = "no DNS resolver";
            return false;
        }
        active->store(resolver);
        const int r = sceNetResolverStartNtoa(resolver, host, &a, int(timeoutMs) * 1000 / 2, 2, 0);
        active->store(-1);
        sceNetResolverDestroy(resolver);
        if (r < 0 || !a.s_addr)
        {
            char t[96];
            snprintf(t, sizeof(t), "the name %s did not resolve (0x%08X)", host, unsigned(r));
            why = t;
            return false;
        }
    }
    *ip = a.s_addr;
    return true;
}

int sockOpen(uint32_t ip, uint16_t port, std::string& why)
{
    const int s = sceNetSocket("stream", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (s < 0)
    {
        why = "no socket";
        return -1;
    }
    int on = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &on, sizeof(on));
    sceNetSetsockopt(s, SCE_NET_IPPROTO_TCP, SCE_NET_TCP_NODELAY, &on, sizeof(on));
    SceNetSockaddrIn to;
    memset(&to, 0, sizeof(to));
    to.sin_len = sizeof(to);
    to.sin_family = SCE_NET_AF_INET;
    to.sin_port = sceNetHtons(port);
    to.sin_addr.s_addr = ip;
    const int r = sceNetConnect(s, reinterpret_cast<SceNetSockaddr*>(&to), sizeof(to));
    if (r < 0 && !wouldBlock(r))
    {
        char t[64];
        snprintf(t, sizeof(t), "connect failed (0x%08X)", unsigned(r));
        why = t;
        sceNetSocketClose(s);
        return -1;
    }
    return s;
}

int sockError(int s)
{
    int error = 0;
    unsigned length = sizeof(error);
    sceNetGetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_ERROR, &error, &length);
    return error;
}

void sockClose(int s)
{
    sceNetSocketClose(s);
}
#else
int sockResult(ssize_t r, int* error)
{
    if (r >= 0)
        return int(r);
    if (errno == EAGAIN || errno == EWOULDBLOCK)
        return -1;
    *error = errno;
    return -2;
}

int sockSend(int s, const void* p, size_t n, int* error)
{
    return sockResult(::send(s, p, n, 0), error);
}

int sockRecv(int s, void* p, size_t n, int* error)
{
    return sockResult(::recv(s, p, n, 0), error);
}

std::string sockErrorText(int error)
{
    return "socket error " + std::to_string(error) + " (" + strerror(error) + ")";
}

bool resolve(const char* host, uint32_t, uint32_t* ip, std::string& why, std::atomic<int>*)
{
    in_addr a;
    if (inet_pton(AF_INET, host, &a) == 1)
    {
        *ip = a.s_addr;
        return true;
    }
    addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* list = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &list) != 0 || !list)
    {
        why = std::string("the name ") + host + " did not resolve";
        return false;
    }
    *ip = reinterpret_cast<sockaddr_in*>(list->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(list);
    return true;
}

int sockOpen(uint32_t ip, uint16_t port, std::string& why)
{
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
    {
        why = "no socket";
        return -1;
    }
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    int on = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
#ifdef SO_NOSIGPIPE
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr.s_addr = ip;
    if (::connect(s, reinterpret_cast<sockaddr*>(&to), sizeof(to)) < 0 && errno != EINPROGRESS)
    {
        why = std::string("connect failed (") + strerror(errno) + ")";
        ::close(s);
        return -1;
    }
    return s;
}

int sockError(int s)
{
    int error = 0;
    socklen_t length = sizeof(error);
    getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &length);
    return error;
}

void sockClose(int s)
{
    ::close(s);
}
#endif

#ifdef NFSU_TLS
// The kernel's random numbers, a second strong source.
int entropy(void*, unsigned char* out, size_t len, size_t* olen)
{
#ifdef __vita__
    size_t done = 0;
    while (done < len)
    {
        const size_t n = len - done < 64 ? len - done : 64;
        if (sceKernelGetRandomNumber(out + done, n) < 0)
            break;
        done += n;
    }
    *olen = done;
#else
    arc4random_buf(out, len);
    *olen = len;
#endif
    return 0;
}

const char* caPath()
{
#ifdef __vita__
    return "app0:launcher/cacert.pem";
#else
    return "/etc/ssl/cert.pem";
#endif
}

// The random generator and the CA list, made once (the list takes a while to parse).
struct Shared
{
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_x509_crt ca;
    bool ok = false;
    std::string why;
};

Shared* makeShared()
{
    Shared* s = new Shared;
    mbedtls_entropy_init(&s->entropy);
    mbedtls_ctr_drbg_init(&s->drbg);
    mbedtls_x509_crt_init(&s->ca);
    const uint64_t t0 = nowMs();
    int psa = 0;
#ifdef MBEDTLS_PSA_CRYPTO_C
    psa = psa_crypto_init() == PSA_SUCCESS ? 0 : -1;
#endif
    mbedtls_entropy_add_source(&s->entropy, &entropy, nullptr, 32, MBEDTLS_ENTROPY_SOURCE_STRONG);
    static const char personal[] = "nfsu2vita-tls";
    const int r = mbedtls_ctr_drbg_seed(&s->drbg, mbedtls_entropy_func, &s->entropy,
                                        reinterpret_cast<const unsigned char*>(personal), sizeof(personal) - 1);
    std::string pem;
    if (FILE* f = fopen(caPath(), "rb"))
    {
        char buffer[16384];
        size_t n;
        while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
            pem.append(buffer, n);
        fclose(f);
    }
    int count = 0;
    if (!pem.empty())
    {
        mbedtls_x509_crt_parse(&s->ca, reinterpret_cast<const unsigned char*>(pem.c_str()), pem.size() + 1);
        for (const mbedtls_x509_crt* c = &s->ca; c && c->raw.len; c = c->next)
            ++count;
    }
    s->ok = psa == 0 && r == 0 && count > 0;
    if (!s->ok)
        s->why = count ? "no random generator" : std::string("no CA list at ") + caPath();
    pf::logInfo("tls: %d CA certificates from %s, random generator %s, %u ms", count, caPath(),
                r == 0 && psa == 0 ? "ready" : "FAILED", unsigned(nowMs() - t0));
    return s;
}

Shared* shared()
{
    static Shared* s_shared = makeShared();
    return s_shared;
}

std::string tlsError(int code)
{
    char text[128];
    mbedtls_strerror(code, text, sizeof(text));
    char line[160];
    snprintf(line, sizeof(line), "%s (-0x%04X)", text, unsigned(-code));
    return line;
}

// Bytes the socket gave that Mbed TLS has not taken yet: one recv serves many records.
struct Received
{
    const int* socket;
    unsigned char bytes[16384];
    size_t at = 0, end = 0;
    int error = 0;          // the socket's, when a send or recv failed
};

int bioSend(void* context, const unsigned char* data, size_t size)
{
    Received* in = static_cast<Received*>(context);
    const int r = sockSend(*in->socket, data, size, &in->error);
    return r >= 0 ? r : r == -1 ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

int bioRecv(void* context, unsigned char* data, size_t size)
{
    Received* in = static_cast<Received*>(context);
    if (in->at == in->end)
    {
        const int r = sockRecv(*in->socket, in->bytes, sizeof(in->bytes), &in->error);
        if (r <= 0)
            return r == 0 ? 0 : r == -1 ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
        in->at = 0;
        in->end = size_t(r);
    }
    const size_t n = size < in->end - in->at ? size : in->end - in->at;
    memcpy(data, in->bytes + in->at, n);
    in->at += n;
    return int(n);
}

// The suites, ChaCha20 first: the Vita has no AES instructions.
const int* chachaFirst()
{
    static std::vector<int> order;
    if (order.empty())
    {
        const int* all = mbedtls_ssl_list_ciphersuites();
        for (int pass = 0; pass < 2; ++pass)
            for (const int* id = all; *id; ++id)
            {
                const char* name = mbedtls_ssl_get_ciphersuite_name(*id);
                if ((name && strstr(name, "CHACHA20")) == (pass == 0))
                    order.push_back(*id);
            }
        order.push_back(0);
    }
    return order.data();
}

// A failed TLS call: what Mbed TLS and the socket said.
std::string tlsFailure(int code, const Received& in)
{
    std::string s;
    if (code == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
        s = "the server's TLS close_notify";
    else if (code == 0 || code == MBEDTLS_ERR_SSL_CONN_EOF)
        s = "the TCP end (FIN) without a TLS close_notify";
    else
        s = "Mbed TLS " + tlsError(code);
    if (in.error)
        s += ", " + sockErrorText(in.error);
    return s;
}
#endif

}

#ifdef NFSU_TLS
struct Stream::Impl
{
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    Received in;
};

bool available()
{
    return true;
}
#else
struct Stream::Impl
{
};

bool available()
{
    return false;
}
#endif

Stream::Stream() : m_impl(nullptr), m_socket(-1), m_epoll(-1)
{
}

Stream::~Stream()
{
    close();
}

bool Stream::waitFor(bool readable, uint32_t timeoutMs)
{
    const uint64_t deadline = nowMs() + timeoutMs;
    for (;;)
    {
        if (aborted())
            return false;
        const uint64_t now = nowMs();
        const uint32_t left = now >= deadline ? 0 : uint32_t(deadline - now);
        const uint32_t slice = m_abort && left > AbortSliceMs ? AbortSliceMs : left;
        if (waitOnce(readable, slice))
            return true;
        if (slice >= left)
            return false;
    }
}

bool Stream::waitOnce(bool readable, uint32_t timeoutMs)
{
#ifdef __vita__
    if (m_epoll < 0)
    {
        m_epoll = sceNetEpollCreate("stream", 0);
        if (m_epoll < 0)
            return false;
        SceNetEpollEvent event;
        memset(&event, 0, sizeof(event));
        event.events = SCE_NET_EPOLLIN | SCE_NET_EPOLLERR | SCE_NET_EPOLLHUP;
        event.data.fd = m_socket;
        sceNetEpollControl(m_epoll, SCE_NET_EPOLL_CTL_ADD, m_socket, &event);
        m_waiting = 1;
    }
    if (m_waiting != int(readable))
    {
        SceNetEpollEvent event;
        memset(&event, 0, sizeof(event));
        event.events = (readable ? SCE_NET_EPOLLIN : SCE_NET_EPOLLOUT) | SCE_NET_EPOLLERR | SCE_NET_EPOLLHUP;
        event.data.fd = m_socket;
        sceNetEpollControl(m_epoll, SCE_NET_EPOLL_CTL_MOD, m_socket, &event);
        m_waiting = int(readable);
    }
    SceNetEpollEvent out;
    return sceNetEpollWait(m_epoll, &out, 1, int(timeoutMs) * 1000) > 0;
#else
    pollfd p = { m_socket, short(readable ? POLLIN : POLLOUT), 0 };
    return ::poll(&p, 1, int(timeoutMs)) > 0;
#endif
}

void Stream::interrupt()
{
#ifdef __vita__
    const int resolver = m_resolver.load();
    if (resolver >= 0)
        sceNetResolverAbort(resolver, 0);
#endif
}

bool Stream::open(const char* host, uint16_t port, bool secure, uint32_t timeoutMs, std::string& why)
{
    close();
    m_error.clear();
    if (!openStream(host, port, secure, timeoutMs, why))
    {
        m_error = why;
        close();
        return false;
    }
    return true;
}

bool Stream::openStream(const char* host, uint16_t port, bool secure, uint32_t timeoutMs, std::string& why)
{
    const uint64_t deadline = nowMs() + timeoutMs;
#ifdef NFSU_TLS
    Shared* s = secure ? shared() : nullptr;
    if (s && !s->ok)
    {
        why = "TLS is not available: " + s->why;
        return false;
    }
#else
    if (secure)
    {
        why = "this build has no TLS";
        return false;
    }
#endif
    uint32_t ip = 0;
    if (!resolve(host, timeoutMs, &ip, why, &m_resolver))
        return false;
    if (aborted())
    {
        why = "stopped";
        return false;
    }
    m_socket = sockOpen(ip, port, why);
    if (m_socket < 0)
        return false;
    const uint64_t now = nowMs();
    if (now >= deadline || !waitFor(false, uint32_t(deadline - now)))
    {
        why = aborted() ? "stopped" : "the server did not answer";
        return false;
    }
    if (const int error = sockError(m_socket))
    {
        char t[64];
        snprintf(t, sizeof(t), "connect failed (error %d)", error);
        why = t;
        return false;
    }
    if (!secure)
        return true;
#ifdef NFSU_TLS
    m_impl = new Impl;
    mbedtls_ssl_init(&m_impl->ssl);
    mbedtls_ssl_config_init(&m_impl->config);
    int r = mbedtls_ssl_config_defaults(&m_impl->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT);
    if (r == 0)
    {
        mbedtls_ssl_conf_authmode(&m_impl->config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&m_impl->config, &s->ca, nullptr);
        mbedtls_ssl_conf_rng(&m_impl->config, mbedtls_ctr_drbg_random, &s->drbg);
        mbedtls_ssl_conf_ciphersuites(&m_impl->config, chachaFirst());
        r = mbedtls_ssl_setup(&m_impl->ssl, &m_impl->config);
    }
    if (r == 0)
        r = mbedtls_ssl_set_hostname(&m_impl->ssl, host);
    if (r != 0)
    {
        why = "TLS setup failed: " + tlsError(r);
        return false;
    }
    m_impl->in.socket = &m_socket;
    mbedtls_ssl_set_bio(&m_impl->ssl, &m_impl->in, bioSend, bioRecv, nullptr);
    for (;;)
    {
        r = mbedtls_ssl_handshake(&m_impl->ssl);
        if (r == 0)
            break;
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            const uint32_t flags = mbedtls_ssl_get_verify_result(&m_impl->ssl);
            why = "TLS handshake failed: " + tlsFailure(r, m_impl->in);
            if (flags && flags != uint32_t(-1))
            {
                char text[512];
                mbedtls_x509_crt_verify_info(text, sizeof(text), "", flags);
                why += std::string("; certificate: ") + text;
            }
            return false;
        }
        const uint64_t t = nowMs();
        if (t >= deadline || !waitFor(r == MBEDTLS_ERR_SSL_WANT_READ, uint32_t(deadline - t)))
        {
            why = aborted() ? "stopped" : "the TLS handshake timed out";
            return false;
        }
    }
#endif
    return true;
}

bool Stream::write(const void* data, size_t size, uint32_t timeoutMs)
{
    if (m_socket < 0)
        return false;
    const unsigned char* p = static_cast<const unsigned char*>(data);
    const uint64_t deadline = nowMs() + timeoutMs;
    while (size)
    {
        bool wantRead = false;
        int r;
#ifdef NFSU_TLS
        if (m_impl)
        {
            r = mbedtls_ssl_write(&m_impl->ssl, p, size);
            if (r < 0 && r != MBEDTLS_ERR_SSL_WANT_WRITE && r != MBEDTLS_ERR_SSL_WANT_READ)
            {
                m_error = "TLS write failed: " + tlsFailure(r, m_impl->in);
                return false;
            }
            wantRead = r == MBEDTLS_ERR_SSL_WANT_READ;
        }
        else
#endif
        {
            int error = 0;
            r = sockSend(m_socket, p, size, &error);
            if (r == -2)
            {
                m_error = sockErrorText(error);
                return false;
            }
        }
        if (r > 0)
        {
            p += r;
            size -= size_t(r);
            continue;
        }
        const uint64_t now = nowMs();
        if (now >= deadline || !waitFor(wantRead, uint32_t(deadline - now)))
        {
            m_error = aborted() ? std::string("stopped") : "no room to send for " + std::to_string(timeoutMs) + " ms";
            return false;
        }
    }
    return true;
}

int Stream::read(void* data, size_t size)
{
    if (m_socket < 0)
        return -1;
#ifdef NFSU_TLS
    if (m_impl)
    {
        for (int tries = 0; tries < 4; ++tries)
        {
            const int r = mbedtls_ssl_read(&m_impl->ssl, static_cast<unsigned char*>(data), size);
            if (r > 0)
                return r;
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
                return 0;
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
            if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
                continue;
#endif
            m_error = tlsFailure(r, m_impl->in);
            return -1;
        }
        return 0;
    }
#endif
    int error = 0;
    const int r = sockRecv(m_socket, data, size, &error);
    if (r == 0)
        m_error = "the TCP end (FIN)";
    else if (r == -2)
        m_error = sockErrorText(error);
    return r > 0 ? r : r == -1 ? 0 : -1;
}

bool Stream::waitReadable(uint32_t timeoutMs)
{
    if (m_socket < 0)
        return false;
#ifdef NFSU_TLS
    if (m_impl && (mbedtls_ssl_get_bytes_avail(&m_impl->ssl) || mbedtls_ssl_check_pending(&m_impl->ssl) || m_impl->in.at < m_impl->in.end))
        return true;
#endif
    return waitFor(true, timeoutMs);
}

void Stream::close()
{
#ifdef NFSU_TLS
    if (m_impl)
    {
        if (m_socket >= 0)
            mbedtls_ssl_close_notify(&m_impl->ssl);
        mbedtls_ssl_free(&m_impl->ssl);
        mbedtls_ssl_config_free(&m_impl->config);
    }
#endif
    delete m_impl;
    m_impl = nullptr;
#ifdef __vita__
    if (m_epoll >= 0)
        sceNetEpollDestroy(m_epoll);
#endif
    m_epoll = -1;
    m_waiting = -1;
    if (m_socket >= 0)
        sockClose(m_socket);
    m_socket = -1;
}

}}
