#ifndef DEV_CONSOLE_CORE_H_
#define DEV_CONSOLE_CORE_H_

// Remote test console (DEV_TOOLS): line protocol, injected input, log ring and frame statistics for the game and the
// launcher. No platform calls: host tested.

#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace console {

const int MaxLine = 512;            // longer lines are refused
const int MaxWords = 8;
const int MaxFingers = 4;
const float ScreenWidth = 960.0f, ScreenHeight = 544.0f;

// Received bytes to lines; an overlong line comes out as Overlong.
class LineReader
{
public:
    void push(const char* data, int size, std::vector<std::string>* out);

private:
    std::string m_line;
    bool m_skipping = false;
};

const char* const Overlong = "\x01";

struct Words
{
    int count = 0;
    std::string word[MaxWords];
    std::string rest;               // the text after the first word
};
// False for control characters or too many words.
bool split(const std::string& line, Words* out);
bool number(const std::string& text, double low, double high, double* out);

// Front pad inputs by name, in controls::Input order.
const int InputCount = 12;
int inputBit(const std::string& name);      // -1 unknown
const char* inputName(int bit);

struct Touch
{
    float x, y;                     // 0..1 of the panel
    int   id;
};

// What the injector adds to one pad reading.
struct Sample
{
    uint32_t inputs = 0;
    float    sticks[4] = {};        // lx, ly, rx, ry: -1..1, y down
    bool     stickSet[4] = {};
    Touch    touches[MaxFingers] = {};
    int      touchCount = 0;
};

// Timed fingers, presses and stick pushes, each seen by at least two readings. Not thread safe.
class Injector
{
public:
    // Screen pixels; ms 0 holds. False when all fingers are down.
    bool finger(float x0, float y0, float x1, float y1, uint64_t nowUs, uint32_t ms);
    void press(int bit, uint64_t nowUs, uint32_t ms);
    void lift(int bit);
    void stick(int side, float x, float y, uint64_t nowUs, uint32_t ms);
    void releaseAll();
    // The drive helper's layer, replaced as a whole.
    void setDrive(uint32_t inputs, const float* sticks, const bool* set);
    bool active() const;
    int fingersDown() const;
    void apply(Sample* out, uint64_t nowUs);

private:
    struct Finger
    {
        bool     used = false, ending = false;
        int      id = 0, seen = 0;
        uint64_t start = 0, end = 0;        // end 0: held
        float    x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    struct Press
    {
        bool     used = false;
        int      seen = 0;
        uint64_t end = 0;
    };
    struct Push
    {
        bool     used = false;
        int      seen = 0;
        uint64_t end = 0;
        float    x = 0, y = 0;
    };
    Finger   m_fingers[MaxFingers];
    Press    m_presses[InputCount];
    Push     m_sticks[2];
    uint32_t m_driveInputs = 0;
    float    m_driveSticks[4] = {};
    bool     m_driveSet[4] = {};
    int      m_nextId = 0x4000;
};

// The newest log lines, with the thread that wrote each.
class LogRing
{
public:
    static const uint32_t Bytes = 192 * 1024, Entries = 2048;
    LogRing();
    // One line without its end; trailing line ends are dropped.
    void append(const char* text, uint32_t length, int thread);
    uint64_t next() const { return m_next; }
    // Up to max lines from seq on; returns the next seq.
    uint64_t since(uint64_t seq, uint32_t max, std::vector<std::string>* out, int thread = 0) const;
    uint64_t oldest() const;

private:
    struct Entry
    {
        uint64_t seq, pos;
        uint32_t length;
        int      thread;
    };
    std::vector<char>  m_bytes;
    std::vector<Entry> m_entries;
    uint64_t m_next = 0, m_pos = 0;
};

// Game frame times: percentiles since reset, the last second, and hitches.
class FrameStats
{
public:
    static const int Buckets = 2500;        // 0.1 ms each
    static const int Recent = 256;
    static const int Hitches = 128;
    FrameStats();
    void reset();
    void add(uint64_t nowUs, uint32_t frameUs);
    struct Summary
    {
        uint32_t frames = 0;
        double   meanMs = 0, p50 = 0, p90 = 0, p99 = 0, p999 = 0, maxMs = 0;
        double   fps = 0, worstMs = 0;      // the last second
        uint32_t over[3] = {};              // 33.4, 50, 100 ms
    };
    Summary summary(uint64_t nowUs) const;
    void hitch(uint32_t frame, uint32_t frameUs, const char* what);
    struct Hitch
    {
        uint32_t frame, us;
        char     what[160];
    };
    // Hitches since the last take, and how many were dropped.
    std::vector<Hitch> takeHitches(uint32_t* dropped);

private:
    uint32_t m_buckets[Buckets + 1];
    uint32_t m_frames = 0, m_maxUs = 0;
    uint64_t m_totalUs = 0;
    uint32_t m_over[3] = {};
    uint64_t m_recentAt[Recent] = {};
    uint32_t m_recentUs[Recent] = {};
    uint32_t m_recentCount = 0;
    Hitch    m_hitches[Hitches];
    uint32_t m_hitchCount = 0, m_hitchDropped = 0;
};

const uint32_t HitchUs[3] = { 33400, 50000, 100000 };

// JSON text pieces.
std::string jsonString(const std::string& text);
void jsonField(std::string* out, const char* key, const std::string& rawValue);
void jsonText(std::string* out, const char* key, const std::string& text);
void jsonNumber(std::string* out, const char* key, double value);
void jsonInt(std::string* out, const char* key, long long value);
void jsonBool(std::string* out, const char* key, bool value);

// 24-bit BMP of A8B8G8R8 pixels, halved when half.
std::vector<uint8_t> bmpImage(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t pitch, bool half);

// IPv4 peer allowed: loopback, or within the local interface's network.
bool peerAllowed(uint32_t peer, uint32_t localIp, uint32_t netmask);
// "PORT" or "IP:PORT"; false when malformed.
bool parseListen(const std::string& text, uint32_t* ip, uint16_t* port);

}}

#endif
