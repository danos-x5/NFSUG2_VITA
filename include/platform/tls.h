#ifndef PLATFORM_TLS_H_
#define PLATFORM_TLS_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

// A client byte stream: TCP, with TLS (Mbed TLS) when secure. SceNet on the Vita, BSD sockets on the host; the
// network must be up. The server's certificate is checked against the CA list and its host name. One thread a stream.
namespace pf { namespace tls
{

// Whether this build has TLS at all.
bool available();

class Stream
{
public:
    Stream();
    ~Stream();

    // DNS, TCP and TLS within timeoutMs; false with why set.
    bool open(const char* host, uint16_t port, bool secure, uint32_t timeoutMs, std::string& why);
    // Every byte, waiting at most timeoutMs; false: the link is gone.
    bool write(const void* data, size_t size, uint32_t timeoutMs = 5000);
    // Without waiting: bytes read, 0 nothing yet, < 0 gone.
    int read(void* data, size_t size);
    bool waitReadable(uint32_t timeoutMs);
    void close();
    bool isOpen() const { return m_socket >= 0; }
    // Waits end early once *flag is set; null never.
    void setAbort(const std::atomic<bool>* flag) { m_abort = flag; }
    // Any thread: ends a DNS lookup under way.
    void interrupt();
    // Why the last open, read or write failed.
    const std::string& error() const { return m_error; }

private:
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    bool openStream(const char* host, uint16_t port, bool secure, uint32_t timeoutMs, std::string& why);
    bool waitFor(bool readable, uint32_t timeoutMs);
    bool waitOnce(bool readable, uint32_t timeoutMs);
    bool aborted() const { return m_abort && m_abort->load(); }
    struct Impl;
    Impl* m_impl;
    int m_socket;
    int m_epoll;
    int m_waiting = -1;     // the epoll's direction now: 1 readable, 0 writable, -1 none
    const std::atomic<bool>* m_abort = nullptr;
    std::atomic<int> m_resolver{-1};
    std::string m_error;
};

}}

#endif
