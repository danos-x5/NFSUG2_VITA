// Free roam's worlds: the names' rules and nfsu2.xyz's /players?rooms= counts (th0mk's worlds.ts, players.ts).
#include "worlds.h"

#include "names.h"
#include "roam_core.h"
#include "wsclient.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace roam { namespace worlds
{

const char* const Names[Fixed] = { "World 1", "World 2", "World 3", "World 4" };

uint32_t hash(const std::string& name)
{
    return rc_room_hash(name.c_str());
}

int numberOf(const std::string& name)
{
    const uint32_t h = hash(name);
    for (int i = 0; h && i < Fixed; ++i)
        if (h == hash(Names[i]))
            return i + 1;
    return 0;
}

bool same(const std::string& a, const std::string& b)
{
    return hash(a) == hash(b);
}

static size_t characters(const std::string& s)
{
    size_t n = 0;
    for (unsigned char c : s)
        n += (c & 0xc0) != 0x80;
    return n;
}

Check check(const std::string& typed, std::string* name)
{
    std::string t;
    bool blank = false;
    for (unsigned char c : typed)
    {
        if (c < 0x20 || c == 0x7f || c == ' ')
        {
            blank = !t.empty();
            continue;
        }
        if (blank)
            t += ' ';
        blank = false;
        t += char(c);
    }
    *name = t;
    if (t.empty() || !hash(t))
        return Check::Empty;
    if (characters(t) > size_t(NameMax) || t.size() > size_t(NameBytes))
        return Check::Long;
    for (size_t i = 0; i < t.size(); ++i)
        if ((t[i] == '#' || t[i] == ';') && (i == 0 || t[i - 1] == ' '))
            return Check::Sign;
    return name_blocked(t.c_str()) ? Check::Blocked : Check::Ok;
}

std::vector<uint32_t> rooms(const std::string& current)
{
    std::vector<uint32_t> r = { 0 };
    for (const char* n : Names)
        r.push_back(hash(n));
    if (hash(current) && !numberOf(current))
        r.push_back(hash(current));
    return r;
}

std::string countsPath(const std::vector<uint32_t>& rooms)
{
    std::string list;
    for (size_t i = 0; i < rooms.size(); ++i)
        list += (i ? "," : "") + std::to_string(rooms[i]);
    return "/players?rooms=" + list + "&spots=" + list;
}

std::string countsRequest(const std::string& host, uint16_t port, bool secure, const std::string& path,
                          const std::string& userAgent)
{
    const bool usual = port == (secure ? 443 : 80);
    return "GET " + path + " HTTP/1.1\r\nHost: " + host + (usual ? "" : ":" + std::to_string(port)) + "\r\nUser-Agent: " + userAgent
         + "\r\nAccept: application/json\r\nConnection: close\r\n\r\n";
}

static std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c + 32);
    return s;
}

static bool header(const std::string& head, const char* name, std::string* value)
{
    const std::string h = lower(head), key = std::string("\r\n") + name + ":";
    const size_t at = h.find(key);
    if (at == std::string::npos)
        return false;
    size_t from = at + key.size();
    const size_t end = head.find("\r\n", from);
    while (from < end && head[from] == ' ')
        ++from;
    *value = lower(head.substr(from, end - from));
    return true;
}

// 1 whole, 0 more wanted, -1 broken.
static int unchunk(const std::string& in, std::string* out)
{
    out->clear();
    size_t at = 0;
    for (;;)
    {
        const size_t eol = in.find("\r\n", at);
        if (eol == std::string::npos)
            return 0;
        char* end = nullptr;
        const std::string size = in.substr(at, eol - at);
        const unsigned long n = strtoul(size.c_str(), &end, 16);
        if (end == size.c_str() || n > (1u << 20))
            return -1;
        at = eol + 2;
        if (!n)
            return 1;
        if (in.size() < at + n + 2)
            return 0;
        out->append(in, at, n);
        at += n + 2;
    }
}

int httpAnswer(const std::string& bytes, bool closed, int* status, std::string* body)
{
    const size_t end = bytes.find("\r\n\r\n");
    if (end == std::string::npos)
        return closed || bytes.size() > 16384 ? -1 : 0;
    const std::string head = bytes.substr(0, end);
    if (head.compare(0, 7, "HTTP/1.") != 0 || head.size() < 12)
        return -1;
    *status = atoi(head.c_str() + 9);
    const std::string rest = bytes.substr(end + 4);
    std::string v;
    if (header(head, "transfer-encoding", &v) && v.find("chunked") != std::string::npos)
    {
        const int r = unchunk(rest, body);
        return r == 0 && closed ? -1 : r;
    }
    if (header(head, "content-length", &v))
    {
        const size_t n = size_t(strtoul(v.c_str(), nullptr, 10));
        if (rest.size() < n)
            return closed ? -1 : 0;
        *body = rest.substr(0, n);
        return 1;
    }
    if (!closed)
        return 0;
    *body = rest;
    return 1;
}

bool countsOf(const std::string& body, size_t asked, std::vector<int>* counts)
{
    counts->assign(asked, -1);
    json::Value v;
    if (!json::parse(body.data(), body.size(), &v) || v.type != json::Value::Object)
        return false;
    const json::Value* r = v.get("spots");
    if (!r || r->type != json::Value::Array)
        r = v.get("rooms");
    if (!r || r->type != json::Value::Array)
        return false;
    for (size_t i = 0; i < asked && i < r->items.size(); ++i)
    {
        const json::Value& n = r->items[i];
        if (n.type == json::Value::Number && n.number >= 0 && n.number < 1e9 && n.number == std::floor(n.number))
            (*counts)[i] = int(n.number);
    }
    return true;
}

}}
