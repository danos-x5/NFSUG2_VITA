// WebSocket client framing and a small JSON reader for the nfsu2.xyz link (src/roam/xyzlink.cpp).
#include "wsclient.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace roam { namespace ws
{

namespace
{

uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

void sha1Block(uint32_t h[5], const uint8_t* p)
{
    uint32_t w[80];
    for (int i = 0; i < 16; ++i)
        w[i] = uint32_t(p[4 * i]) << 24 | uint32_t(p[4 * i + 1]) << 16 | uint32_t(p[4 * i + 2]) << 8 | p[4 * i + 3];
    for (int i = 16; i < 80; ++i)
        w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i)
    {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        const uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

}

std::string base64(const uint8_t* data, size_t size)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < size; i += 3)
    {
        const uint32_t v = uint32_t(data[i]) << 16 | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0) |
                           (i + 2 < size ? data[i + 2] : 0);
        out += t[v >> 18 & 63];
        out += t[v >> 12 & 63];
        out += i + 1 < size ? t[v >> 6 & 63] : '=';
        out += i + 2 < size ? t[v & 63] : '=';
    }
    return out;
}

void sha1(const void* data, size_t size, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t at = 0;
    for (; at + 64 <= size; at += 64)
        sha1Block(h, p + at);
    uint8_t tail[128] = {};
    const size_t rest = size - at;
    memcpy(tail, p + at, rest);
    tail[rest] = 0x80;
    const size_t n = rest < 56 ? 64 : 128;
    const uint64_t bits = uint64_t(size) * 8;
    for (int i = 0; i < 8; ++i)
        tail[n - 1 - i] = uint8_t(bits >> (8 * i));
    sha1Block(h, tail);
    if (n == 128)
        sha1Block(h, tail + 64);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j)
            out[4 * i + j] = uint8_t(h[i] >> (24 - 8 * j));
}

std::string acceptFor(const std::string& key)
{
    const std::string text = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint8_t digest[20];
    sha1(text.data(), text.size(), digest);
    return base64(digest, sizeof(digest));
}

std::string request(const std::string& host, const std::string& path, const std::string& key, const std::string& userAgent)
{
    return "GET " + path + " HTTP/1.1\r\n"
           "Host: " + host + "\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Key: " + key + "\r\n"
           "Sec-WebSocket-Version: 13\r\n"
           "User-Agent: " + userAgent + "\r\n"
           "\r\n";
}

bool answer(const std::string& bytes, const std::string& key, bool* ok, std::string* why, size_t* headEnd)
{
    const size_t end = bytes.find("\r\n\r\n");
    if (end == std::string::npos)
        return false;
    *headEnd = end + 4;
    *ok = false;
    const std::string head = bytes.substr(0, end);
    if (head.compare(0, 12, "HTTP/1.1 101") != 0)
    {
        *why = "the server refused the WebSocket: " + head.substr(0, head.find("\r\n"));
        return true;
    }
    const std::string low = lower(head);
    const size_t at = low.find("\r\nsec-websocket-accept:");
    std::string got;
    if (at != std::string::npos)
    {
        size_t p = at + 23;
        while (p < head.size() && head[p] == ' ')
            ++p;
        const size_t q = head.find("\r\n", p);
        got = head.substr(p, q == std::string::npos ? std::string::npos : q - p);
        while (!got.empty() && got.back() == ' ')
            got.pop_back();
    }
    if (got != acceptFor(key))
    {
        *why = "the server's WebSocket answer does not match";
        return true;
    }
    *ok = true;
    return true;
}

void frame(std::vector<uint8_t>& out, uint8_t opcode, const void* data, size_t size, const uint8_t mask[4])
{
    out.push_back(uint8_t(0x80 | opcode));
    if (size < 126)
        out.push_back(uint8_t(0x80 | size));
    else if (size < 65536)
    {
        out.push_back(0x80 | 126);
        out.push_back(uint8_t(size >> 8));
        out.push_back(uint8_t(size));
    }
    else
    {
        out.push_back(0x80 | 127);
        for (int i = 7; i >= 0; --i)
            out.push_back(uint8_t(uint64_t(size) >> (8 * i)));
    }
    out.insert(out.end(), mask, mask + 4);
    const size_t at = out.size();
    out.resize(at + size);
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i)
        out[at + i] = p[i] ^ mask[i & 3];
}

int Reader::next(uint8_t* opcode, std::vector<uint8_t>* payload)
{
    for (;;)
    {
        const size_t have = m_in.size() - m_at;
        if (have < 2)
            break;
        const uint8_t* f = m_in.data() + m_at;
        size_t head = 2;
        uint64_t length = f[1] & 0x7F;
        if (length == 126)
        {
            if (have < 4)
                break;
            length = uint64_t(f[2]) << 8 | f[3];
            head = 4;
        }
        else if (length == 127)
        {
            if (have < 10)
                break;
            length = 0;
            for (int i = 0; i < 8; ++i)
                length = length << 8 | f[2 + i];
            head = 10;
        }
        const bool masked = f[1] & 0x80;
        if (masked)
            head += 4;
        if (length > m_max)
            return -1;
        if (have < head + length)
            break;
        uint8_t* body = m_in.data() + m_at + head;
        if (masked)
            for (uint64_t i = 0; i < length; ++i)
                body[i] ^= f[head - 4 + (i & 3)];
        const uint8_t op = f[0] & 0x0F;
        const bool fin = f[0] & 0x80;
        m_at += head + size_t(length);
        if (op >= 8)
        {
            if (!fin || length > 125)
                return -1;
            *opcode = op;
            payload->assign(body, body + length);
            return 1;
        }
        if (op == Continuation)
        {
            if (!m_opcode || m_message.size() + length > m_max)
                return -1;
            m_message.insert(m_message.end(), body, body + length);
        }
        else if (op == Text || op == Binary)
        {
            if (m_opcode)
                return -1;
            m_opcode = op;
            m_message.assign(body, body + length);
        }
        else
            return -1;
        if (!fin)
            continue;
        *opcode = m_opcode;
        payload->swap(m_message);
        m_message.clear();
        m_opcode = 0;
        return 1;
    }
    if (m_at && (m_at == m_in.size() || m_at > 65536))
    {
        m_in.erase(m_in.begin(), m_in.begin() + long(m_at));
        m_at = 0;
    }
    return 0;
}

void Reader::clear()
{
    m_in.clear();
    m_message.clear();
    m_at = 0;
    m_opcode = 0;
}

}

namespace json
{

namespace
{

class Parser
{
public:
    Parser(const char* p, const char* end) : m_p(p), m_end(end) {}

    bool value(Value& out, int depth)
    {
        if (depth > 16)
            return false;
        space();
        if (m_p >= m_end)
            return false;
        const char c = *m_p;
        if (c == '{')
            return object(out, depth);
        if (c == '[')
            return array(out, depth);
        if (c == '"')
        {
            out.type = Value::String;
            return string(out.text);
        }
        if (word("true"))
        {
            out.type = Value::Bool;
            out.boolean = true;
            return true;
        }
        if (word("false"))
        {
            out.type = Value::Bool;
            return true;
        }
        if (word("null"))
            return true;
        char buffer[48];
        size_t n = 0;
        while (m_p < m_end && n < sizeof(buffer) - 1 && strchr("+-0123456789.eE", *m_p))
            buffer[n++] = *m_p++;
        if (!n)
            return false;
        buffer[n] = 0;
        out.type = Value::Number;
        out.number = strtod(buffer, nullptr);
        return true;
    }

    bool done()
    {
        space();
        return m_p == m_end;
    }

private:
    bool object(Value& out, int depth)
    {
        out.type = Value::Object;
        ++m_p;
        space();
        if (m_p < m_end && *m_p == '}')
            return ++m_p, true;
        for (;;)
        {
            space();
            std::string key;
            if (m_p >= m_end || *m_p != '"' || !string(key))
                return false;
            space();
            if (m_p >= m_end || *m_p++ != ':')
                return false;
            out.fields.emplace_back(key, Value());
            if (!value(out.fields.back().second, depth + 1))
                return false;
            space();
            if (m_p < m_end && *m_p == ',')
            {
                ++m_p;
                continue;
            }
            return m_p < m_end && *m_p++ == '}';
        }
    }

    bool array(Value& out, int depth)
    {
        out.type = Value::Array;
        ++m_p;
        space();
        if (m_p < m_end && *m_p == ']')
            return ++m_p, true;
        for (;;)
        {
            out.items.emplace_back();
            if (!value(out.items.back(), depth + 1))
                return false;
            space();
            if (m_p < m_end && *m_p == ',')
            {
                ++m_p;
                continue;
            }
            return m_p < m_end && *m_p++ == ']';
        }
    }

    void space()
    {
        while (m_p < m_end && (*m_p == ' ' || *m_p == '\t' || *m_p == '\r' || *m_p == '\n'))
            ++m_p;
    }

    bool word(const char* w)
    {
        const size_t n = strlen(w);
        if (size_t(m_end - m_p) < n || memcmp(m_p, w, n))
            return false;
        m_p += n;
        return true;
    }

    static void utf8(std::string& out, uint32_t c)
    {
        if (c < 0x80)
            out += char(c);
        else if (c < 0x800)
            out += char(0xC0 | c >> 6), out += char(0x80 | (c & 0x3F));
        else if (c < 0x10000)
            out += char(0xE0 | c >> 12), out += char(0x80 | ((c >> 6) & 0x3F)), out += char(0x80 | (c & 0x3F));
        else
            out += char(0xF0 | c >> 18), out += char(0x80 | ((c >> 12) & 0x3F)), out += char(0x80 | ((c >> 6) & 0x3F)),
                out += char(0x80 | (c & 0x3F));
    }

    bool hex4(uint32_t& v)
    {
        if (m_end - m_p < 4)
            return false;
        v = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char h = *m_p++;
            v <<= 4;
            if (h >= '0' && h <= '9') v |= uint32_t(h - '0');
            else if (h >= 'a' && h <= 'f') v |= uint32_t(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') v |= uint32_t(h - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool string(std::string& out)
    {
        ++m_p;
        while (m_p < m_end)
        {
            const char c = *m_p++;
            if (c == '"')
                return true;
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (m_p >= m_end)
                return false;
            const char e = *m_p++;
            switch (e)
            {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u':
            {
                uint32_t v;
                if (!hex4(v))
                    return false;
                if (v >= 0xD800 && v < 0xDC00 && m_end - m_p >= 6 && m_p[0] == '\\' && m_p[1] == 'u')
                {
                    m_p += 2;
                    uint32_t low;
                    if (!hex4(low) || low < 0xDC00 || low > 0xDFFF)
                        return false;
                    v = 0x10000 + ((v - 0xD800) << 10) + (low - 0xDC00);
                }
                utf8(out, v);
                break;
            }
            default: out += e; break;
            }
        }
        return false;
    }

    const char* m_p;
    const char* m_end;
};

}

const Value* Value::get(const char* key) const
{
    for (const auto& f : fields)
        if (f.first == key)
            return &f.second;
    return nullptr;
}

std::string Value::str(const char* key) const
{
    const Value* v = get(key);
    return v && v->type == String ? v->text : std::string();
}

bool Value::num(const char* key, double* out) const
{
    const Value* v = get(key);
    if (!v || v->type != Number)
        return false;
    *out = v->number;
    return true;
}

bool Value::truthy(const char* key) const
{
    const Value* v = get(key);
    return v && ((v->type == Bool && v->boolean) || (v->type == Number && v->number != 0));
}

bool parse(const char* text, size_t size, Value* out)
{
    *out = Value();
    Parser p(text, text + size);
    return p.value(*out, 0) && p.done();
}

std::string quote(const std::string& s)
{
    std::string out = "\"";
    for (unsigned char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\', out += char(c);
        else if (c < 0x20)
        {
            char e[8];
            snprintf(e, sizeof(e), "\\u%04x", c);
            out += e;
        }
        else
            out += char(c);
    }
    return out + "\"";
}

}}
