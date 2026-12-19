#ifndef ROAM_WSCLIENT_H_
#define ROAM_WSCLIENT_H_

// A WebSocket client's bytes (RFC 6455) and the little JSON the nfsu2.xyz switch speaks; no sockets here.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace roam { namespace ws
{

enum Opcode : uint8_t { Continuation = 0, Text = 1, Binary = 2, CloseOp = 8, Ping = 9, Pong = 10 };

std::string base64(const uint8_t* data, size_t size);
void sha1(const void* data, size_t size, uint8_t out[20]);
std::string acceptFor(const std::string& key);

// The upgrade request for wss://host/path.
std::string request(const std::string& host, const std::string& path, const std::string& key, const std::string& userAgent);

// True once the head is in; sets ok, why, headEnd.
bool answer(const std::string& bytes, const std::string& key, bool* ok, std::string* why, size_t* headEnd);

// A masked client frame appended to out.
void frame(std::vector<uint8_t>& out, uint8_t opcode, const void* data, size_t size, const uint8_t mask[4]);

// Whole messages from a byte stream; control frames come as their own.
class Reader
{
public:
    explicit Reader(size_t maxMessage = 1u << 20) : m_max(maxMessage) {}
    void feed(const uint8_t* data, size_t size) { m_in.insert(m_in.end(), data, data + size); }
    // 1 a message, 0 none yet, -1 a broken stream.
    int next(uint8_t* opcode, std::vector<uint8_t>* payload);
    void clear();

private:
    std::vector<uint8_t> m_in, m_message;
    size_t m_at = 0, m_max;
    uint8_t m_opcode = 0;
};

}

namespace json
{

struct Value
{
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0;
    bool boolean = false;
    std::string text;
    std::vector<Value> items;
    std::vector<std::pair<std::string, Value>> fields;

    const Value* get(const char* key) const;
    std::string str(const char* key) const;
    bool num(const char* key, double* out) const;
    bool truthy(const char* key) const;
};

bool parse(const char* text, size_t size, Value* out);
std::string quote(const std::string& s);

}}

#endif
