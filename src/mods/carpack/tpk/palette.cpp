// 32-bit pack textures as stock 8-bit palette textures: blocks converted on worker threads, written in order.
#include "palette.h"
#include "../binary/lz.h"

#include <platform/log.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#else
#include <chrono>
#include <thread>
#endif

namespace ug2 { namespace carpack { namespace tpk {

using bin::Bytes;

namespace {

const uint32_t PackId = 0xB3300000, InfoId = 0xB3310000, IndexId = 0x33310003, DataBlockId = 0xB3320000,
               DataId = 0x33320002;
const size_t HeaderBytes = 0x9C, EntryBytes = 24, PaletteBytes = 1024;
const uint32_t WholeBlock = 0x100;  // the entry's flags: one packed block per texture
const uint8_t Argb = 0x20, Indexed = 8;
const uint32_t FormatArgb = 0x15, FormatP8 = 0x29;
const int StockSmallest = 8;  // stock vinyl chains stop at 8 pixels

uint32_t get32(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
int16_t get16(const uint8_t* p)
{
    int16_t v;
    memcpy(&v, p, 2);
    return v;
}
void put16(uint8_t* p, int16_t v) { memcpy(p, &v, 2); }

uint32_t align(uint32_t v) { return (v + 0x7F) & ~0x7Fu; }

bool power2(int v) { return v > 0 && (v & (v - 1)) == 0; }

size_t levelPixels(int w, int h, int k) { return size_t(std::max(1, w >> k)) * size_t(std::max(1, h >> k)); }

void keep(PaletteReport* r, const char* name, const char* why)
{
    if (r->firstKept.empty())
        r->firstKept = std::string(name) + ": " + why;
}

// The level below src (w x h), 2x2 box average per channel.
std::vector<uint32_t> halve(const std::vector<uint32_t>& src, int w, int h)
{
    const int w2 = std::max(1, w / 2), h2 = std::max(1, h / 2);
    std::vector<uint32_t> out(size_t(w2) * h2);
    for (int y = 0; y < h2; ++y)
        for (int x = 0; x < w2; ++x)
        {
            const int x0 = std::min(2 * x, w - 1), x1 = std::min(2 * x + 1, w - 1);
            const int y0 = std::min(2 * y, h - 1), y1 = std::min(2 * y + 1, h - 1);
            const uint32_t p[4] = { src[size_t(y0) * w + x0], src[size_t(y0) * w + x1], src[size_t(y1) * w + x0],
                                    src[size_t(y1) * w + x1] };
            uint32_t v = 0;
            for (int c = 0; c < 32; c += 8)
            {
                uint32_t sum = 2;
                for (uint32_t q : p)
                    sum += (q >> c) & 0xFF;
                v |= (sum >> 2) << c;
            }
            out[size_t(y) * w2 + x] = v;
        }
    return out;
}

// A texture's palette: level 0's colours in order of appearance; others map to the nearest entry.
class Palette
{
public:
    // Indexes level 0 into out; false above 256 colours.
    bool build(const uint32_t* px, size_t n, uint8_t* out)
    {
        uint32_t last = 0;
        uint8_t lastIndex = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const uint32_t c = px[i];
            if (i == 0 || c != last)
            {
                last = c;
                size_t s = slot(c);
                if (!m_used[s])
                {
                    if (m_colours.size() == 256)
                        return false;
                    m_used[s] = true;
                    m_key[s] = c;
                    m_index[s] = uint8_t(m_colours.size());
                    m_colours.push_back(c);
                }
                lastIndex = m_index[s];
            }
            out[i] = lastIndex;
        }
        return true;
    }
    const std::vector<uint32_t>& colours() const { return m_colours; }

    void index(const uint32_t* px, size_t n, uint8_t* out)
    {
        for (size_t i = 0; i < n; ++i)
            out[i] = (i > 0 && px[i] == px[i - 1]) ? out[i - 1] : nearest(px[i]);
    }

private:
    static const size_t Slots = 1024;
    size_t slot(uint32_t c) const
    {
        size_t s = (c * 2654435761u) >> 22;
        while (m_used[s] && m_key[s] != c)
            s = (s + 1) & (Slots - 1);
        return s;
    }
    uint8_t nearest(uint32_t c)
    {
        const size_t s = slot(c);
        if (m_used[s])
            return m_index[s];
        auto near = m_near.find(c);
        if (near != m_near.end())
            return near->second;
        uint32_t best = ~0u;
        uint8_t index = 0;
        for (size_t i = 0; i < m_colours.size(); ++i)
        {
            uint32_t d = 0;
            for (int b = 0; b < 32; b += 8)
            {
                const int e = int((c >> b) & 0xFF) - int((m_colours[i] >> b) & 0xFF);
                d += uint32_t(e * e);
            }
            if (d < best)
            {
                best = d;
                index = uint8_t(i);
            }
        }
        return m_near[c] = index;
    }
    bool m_used[Slots] = {};
    uint32_t m_key[Slots] = {};
    uint8_t m_index[Slots] = {};
    std::vector<uint32_t> m_colours;
    std::unordered_map<uint32_t, uint8_t> m_near;
};

// Whether this unpacked size fits a plain 32-bit texture.
bool argbSize(uint32_t unpacked)
{
    if (unpacked < HeaderBytes + 4 || (unpacked - HeaderBytes) % 4)
        return false;
    const size_t pixels = (unpacked - HeaderBytes) / 4;
    for (int lw = 0; lw <= 12; ++lw)
        for (int lh = 0; lh <= 12; ++lh)
        {
            size_t sum = 0;
            for (int k = 0; k <= std::max(lw, lh) && sum < pixels; ++k)
                if ((sum += levelPixels(1 << lw, 1 << lh, k)) == pixels)
                    return true;
        }
    return false;
}

struct Entry
{
    size_t at;  // in the head buffer
    uint32_t offset, packed, unpacked;
};

bool readAt(FILE* f, uint64_t at, uint8_t* out, size_t n)
{
    return fseeko(f, off_t(at), SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

bool copyRange(FILE* in, uint64_t from, uint64_t to, FILE* out)
{
    std::vector<uint8_t> buf(1 << 16);
    if (fseeko(in, off_t(from), SEEK_SET) != 0)
        return false;
    for (uint64_t left = to - from; left;)
    {
        const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
        if (fread(buf.data(), 1, n, in) != n || fwrite(buf.data(), 1, n, out) != n)
            return false;
        left -= n;
    }
    return true;
}

// Chunk headers of a TPK: its pack, data block and data chunk ends, and the index.
struct Layout
{
    uint64_t packEnd = 0, dataBlockAt = 0, dataAt = 0, dataEnd = 0, indexAt = 0, indexSize = 0;
};

bool layout(FILE* f, uint64_t fileSize, Layout* l, std::string* why)
{
    uint8_t h[8];
    if (fileSize < 8 || !readAt(f, 0, h, 8) || get32(h) != PackId || get32(h + 4) > fileSize - 8)
        return false;
    l->packEnd = 8 + uint64_t(get32(h + 4));
    for (uint64_t at = 8; at < l->packEnd;)
    {
        if (at + 8 > l->packEnd || !readAt(f, at, h, 8) || get32(h + 4) > l->packEnd - at - 8)
            return (*why = "damaged texture pack", false);
        const uint32_t id = get32(h), size = get32(h + 4);
        const uint64_t end = at + 8 + size;
        if (id == InfoId || id == DataBlockId)
            for (uint64_t sub = at + 8; sub < end;)
            {
                uint8_t s[8];
                if (sub + 8 > end || !readAt(f, sub, s, 8) || get32(s + 4) > end - sub - 8)
                    return (*why = "damaged texture pack", false);
                if (get32(s) == IndexId)
                {
                    l->indexAt = sub + 8;
                    l->indexSize = get32(s + 4);
                }
                if (get32(s) == DataId)
                {
                    l->dataBlockAt = at;
                    l->dataAt = sub + 8;
                    l->dataEnd = sub + 8 + get32(s + 4);
                }
                sub += 8 + get32(s + 4);
            }
        at = end;
    }
    if (!l->indexAt)
        return false;
    if (!l->dataAt || l->indexSize % EntryBytes || l->indexAt > l->dataAt)
        return (*why = "damaged texture index", false);
    uint8_t s[8];
    if (!readAt(f, l->dataBlockAt, s, 8) || l->dataBlockAt + 8 + get32(s + 4) != l->packEnd ||
        l->dataEnd != l->packEnd)
        return (*why = "texture pack with chunks after its data", false);
    return true;
}

}

namespace {

void sleepShort()
{
#ifdef __vita__
    sceKernelDelayThread(200);
#else
    std::this_thread::sleep_for(std::chrono::microseconds(200));
#endif
}

void merge(PaletteReport* r, const PaletteReport& b)
{
    r->textures += b.textures;
    r->converted += b.converted;
    r->tooManyColours += b.tooManyColours;
    r->otherFormat += b.otherFormat;
    r->levelsBuilt += b.levelsBuilt;
    r->levelsCut += b.levelsCut;
    if (r->firstKept.empty())
        r->firstKept = b.firstKept;
}

// One texture block, converted or as the pack has it.
struct Block
{
    std::atomic<int> state{ 0 };    // 1: unpacked size known, 2: out ready
    uint32_t unpacked = 0;          // after the conversion
    uint64_t base = 0;              // the data offset of the block's texture
    bool converted = false;
    Bytes out;
    PaletteReport report;
    std::string name, why;          // name: a texture above 256 colours
};

// The file's blocks in data order, converted ahead of the writer by worker threads.
class Blocks
{
public:
    Blocks(const std::string& path, const std::vector<Entry>& entries, const std::vector<size_t>& order,
           unsigned threads)
        : m_path(path), m_entries(entries), m_order(order), m_blocks(order.size()),
          m_window(size_t(std::max(1u, threads)) * 4)
    {
        const unsigned n = std::max(1u, threads);
        for (unsigned i = 0; i < n; ++i)
        {
#ifdef __vita__
            const SceUID id = sceKernelCreateThread("carpack_vinyls", entry, 0x10000100, 256 * 1024, 0, 0, nullptr);
            Blocks* self = this;
            if (id >= 0 && sceKernelStartThread(id, sizeof(self), &self) >= 0)
                m_threads.push_back(id);
            else if (id >= 0)
                sceKernelDeleteThread(id);
#else
            m_threads.emplace_back([this] { work(); });
#endif
        }
#ifdef __vita__
        if (m_threads.empty())
            m_failed = true;
#endif
    }
    ~Blocks() { stop(); }

    Block& wait(size_t at)
    {
        while (m_blocks[at].state.load() < 2 && !m_failed.load())
            sleepShort();
        if (m_blocks[at].state.load() < 2)
            m_blocks[at].why = "no conversion thread could start";
        return m_blocks[at];
    }
    void done(size_t at)
    {
        Bytes().swap(m_blocks[at].out);
        m_written = at + 1;
    }
    void stop()
    {
        m_stop = true;
#ifdef __vita__
        for (SceUID id : m_threads)
        {
            sceKernelWaitThreadEnd(id, nullptr, nullptr);
            sceKernelDeleteThread(id);
        }
#else
        for (std::thread& t : m_threads)
            t.join();
#endif
        m_threads.clear();
    }

private:
#ifdef __vita__
    static int entry(SceSize, void* argument)
    {
        (*static_cast<Blocks* const*>(argument))->work();
        return 0;
    }
#endif
    void work()
    {
        std::unique_ptr<FILE, int (*)(FILE*)> in(fopen(m_path.c_str(), "rb"), fclose);
        Bytes packed, block, palette;
        for (;;)
        {
            const size_t at = m_next++;
            if (at >= m_blocks.size())
                return;
            while (at >= m_written.load() + m_window && !m_stop.load())
                sleepShort();
            if (m_stop.load())
                return;
            Block& b = m_blocks[at];
            const Entry& e = m_entries[m_order[at]];
            packed.resize(e.packed);
            if (!in || !readAt(in.get(), e.offset, packed.data(), packed.size()))
                b.why = "cannot read " + m_path;
            ++b.report.textures;
            b.unpacked = e.unpacked;
            if (!b.why.empty())
                ;
            else if (!argbSize(e.unpacked))
            {
                ++b.report.otherFormat;
                keep(&b.report, "?", "not a 32-bit texture size");
            }
            else if (!bin::unpack(packed.data(), packed.size(), &block) || block.size() != e.unpacked)
            {
                ++b.report.otherFormat;
                keep(&b.report, "?", "a block that does not unpack");
            }
            else if (paletteTexture(block, 0, &palette, &b.report))
            {
                b.converted = true;
                b.unpacked = uint32_t(palette.size());
                ++b.report.converted;
            }
            else if (b.report.tooManyColours)
                b.name = b.report.firstKept.substr(0, b.report.firstKept.rfind(": "));
            b.base = 0;
            if (at > 0)
            {
                const Block& before = m_blocks[at - 1];
                while (before.state.load() < 1 && !m_stop.load())
                    sleepShort();
                if (m_stop.load())
                    return;
                b.base = before.base + (before.unpacked >= HeaderBytes ? align(before.unpacked - HeaderBytes) : 0);
            }
            b.state = 1;
            if (b.converted)
            {
                uint8_t* h = &palette[palette.size() - HeaderBytes];
                put32(h + 0x30, uint32_t(b.base));
                put32(h + 0x34, uint32_t(b.base) + get32(h + 0x34));
                b.out = bin::jdlz(palette.data(), palette.size());
            }
            else
                b.out = packed;
            b.state = 2;
        }
    }

    std::string m_path;
    const std::vector<Entry>& m_entries;
    const std::vector<size_t>& m_order;
    std::vector<Block> m_blocks;
    size_t m_window;
    std::atomic<size_t> m_next{ 0 }, m_written{ 0 };
    std::atomic<bool> m_stop{ false }, m_failed{ false };
#ifdef __vita__
    std::vector<SceUID> m_threads;
#else
    std::vector<std::thread> m_threads;
#endif
};

}

bool paletteTexture(const Bytes& block, uint32_t base, Bytes* out, PaletteReport* r)
{
    if (block.size() < HeaderBytes)
        return (++r->otherFormat, keep(r, "?", "no header"), false);
    const uint8_t* h = &block[block.size() - HeaderBytes];
    char name[0x19] = {};
    memcpy(name, h + 0xC, 0x18);
    const int w = get16(h + 0x44), ht = get16(h + 0x46), levels = h[0x4E];
    size_t pixels = 0;
    for (int k = 0; k < levels; ++k)
        pixels += levelPixels(w, ht, k);
    if (h[0x4A] != Argb || get32(h + 0x90) != FormatArgb || get32(h + 0x3C) != 0 ||
        !power2(w) || !power2(ht) || levels < 1 || get32(h + 0x38) != pixels * 4 ||
        pixels * 4 + HeaderBytes != block.size())
        return (++r->otherFormat, keep(r, name, "not a plain 32-bit texture"), false);

    int target = 1;
    while (std::min(w >> target, ht >> target) >= StockSmallest)
        ++target;
    size_t indexBytes = 0;
    for (int k = 0; k < target; ++k)
        indexBytes += levelPixels(w, ht, k);
    const size_t paletteAt = (indexBytes + 0x7F) & ~size_t(0x7F);
    out->assign(paletteAt + PaletteBytes + HeaderBytes, 0);
    const uint32_t* px = reinterpret_cast<const uint32_t*>(block.data());
    Palette palette;
    if (!palette.build(px, levelPixels(w, ht, 0), out->data()))
        return (++r->tooManyColours, keep(r, name, "more than 256 colours"), false);
    if (target > levels)
        ++r->levelsBuilt;
    if (target < levels)
        ++r->levelsCut;

    std::vector<uint32_t> built;
    size_t at = levelPixels(w, ht, 0);
    for (int k = 1; k < target; ++k)
    {
        const size_t n = levelPixels(w, ht, k);
        if (k < levels)
            palette.index(px + at, n, out->data() + at);
        else
        {
            if (built.empty())
                built.assign(px + at - levelPixels(w, ht, k - 1), px + at);
            built = halve(built, std::max(1, w >> (k - 1)), std::max(1, ht >> (k - 1)));
            palette.index(built.data(), n, out->data() + at);
        }
        at += n;
    }
    const std::vector<uint32_t>& colours = palette.colours();
    for (size_t i = 0; i < colours.size(); ++i)
        put32(&(*out)[paletteAt + i * 4], colours[i]);

    uint8_t* o = &(*out)[paletteAt + PaletteBytes];
    memcpy(o, h, HeaderBytes);
    put32(o + 0x30, base);
    put32(o + 0x34, base + uint32_t(paletteAt));
    put32(o + 0x38, uint32_t(indexBytes));
    put32(o + 0x3C, PaletteBytes);
    put32(o + 0x40, uint32_t(levelPixels(w, ht, 0)));
    o[0x4A] = Indexed;
    o[0x4B] = 0;
    put16(o + 0x4C, 256);
    o[0x4E] = uint8_t(target);
    put32(o + 0x90, FormatP8);
    return true;
}

bool paletteFile(const std::string& inPath, const std::string& outPath, bool* converted, PaletteReport* r,
                 std::string* why, const Tick& tick, unsigned threads)
{
    *converted = false;
    std::unique_ptr<FILE, int (*)(FILE*)> in(fopen(inPath.c_str(), "rb"), fclose);
    if (!in || fseeko(in.get(), 0, SEEK_END) != 0)
        return (*why = "cannot read " + inPath, false);
    const uint64_t fileSize = uint64_t(ftello(in.get()));
    Layout l;
    if (!layout(in.get(), fileSize, &l, why))
        return false;

    Bytes head(size_t(l.dataAt));
    if (!readAt(in.get(), 0, head.data(), head.size()))
        return (*why = "cannot read " + inPath, false);
    std::vector<Entry> entries;
    for (uint64_t e = l.indexAt; e < l.indexAt + l.indexSize; e += EntryBytes)
    {
        const uint8_t* p = &head[size_t(e)];
        if (get32(p + 16) != WholeBlock)
            return false;
        entries.push_back({ size_t(e), get32(p + 4), get32(p + 8), get32(p + 12) });
    }
    if (entries.empty())
        return (*why = "no textures", false);
    if (std::none_of(entries.begin(), entries.end(), [](const Entry& e) { return argbSize(e.unpacked); }))
        return true;
    std::vector<size_t> order(entries.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return entries[a].offset < entries[b].offset; });
    uint64_t end = l.dataAt;
    for (size_t i : order)
    {
        if (entries[i].offset < end || entries[i].packed > l.dataEnd - entries[i].offset)
            return (*why = "overlapping or misplaced texture blocks", false);
        end = uint64_t(entries[i].offset) + entries[i].packed;
    }

    std::unique_ptr<FILE, int (*)(FILE*)> out(fopen(outPath.c_str(), "wb"), fclose);
    if (!out || fwrite(head.data(), 1, head.size(), out.get()) != head.size() ||
        !copyRange(in.get(), l.dataAt, entries[order[0]].offset, out.get()))
        return (*why = "cannot write " + outPath, false);
    uint64_t written = entries[order[0]].offset;
    unsigned changed = 0;
    Blocks blocks(inPath, entries, order, threads);
    for (size_t at = 0; at < order.size(); ++at)
    {
        if (tick && !tick(r->textures, unsigned(entries.size())))
        {
            blocks.stop();
            return (*why = "cancelled", false);
        }
        Block& b = blocks.wait(at);
        if (!b.why.empty())
        {
            blocks.stop();
            return (*why = b.why, false);
        }
        merge(r, b.report);
        if (b.report.tooManyColours)
            pf::logInfo("carpack: %s kept as it is: more than 256 colours", b.name.c_str());
        Entry& e = entries[order[at]];
        if (b.converted)
        {
            e.unpacked = b.unpacked;
            ++changed;
        }
        if (fwrite(b.out.data(), 1, b.out.size(), out.get()) != b.out.size())
        {
            blocks.stop();
            return (*why = "cannot write " + outPath, false);
        }
        e.offset = uint32_t(written);
        e.packed = uint32_t(b.out.size());
        written += b.out.size();
        blocks.done(at);
    }
    blocks.stop();
    if (!copyRange(in.get(), end, fileSize, out.get()))
        return (*why = "cannot write " + outPath, false);
    const uint64_t newPackEnd = written + (l.packEnd - end);
    if (newPackEnd - 8 > 0xFFFFFFFFu)
        return (*why = "texture pack too large", false);
    for (const Entry& e : entries)
    {
        put32(&head[e.at + 4], e.offset);
        put32(&head[e.at + 8], e.packed);
        put32(&head[e.at + 12], e.unpacked);
    }
    const int64_t delta = int64_t(newPackEnd) - int64_t(l.packEnd);
    for (uint64_t size : { uint64_t(4), l.dataBlockAt + 4, l.dataAt - 4 })
        put32(&head[size_t(size)], uint32_t(int64_t(get32(&head[size_t(size)])) + delta));
    if (fseeko(out.get(), 0, SEEK_SET) != 0 || fwrite(head.data(), 1, head.size(), out.get()) != head.size())
        return (*why = "cannot write " + outPath, false);
    if (fclose(out.release()) != 0)
        return (*why = "cannot write " + outPath, false);
    r->bytesBefore += fileSize;
    r->bytesAfter += newPackEnd + (fileSize - l.packEnd);
    *converted = changed > 0;
    if (!*converted)
        remove(outPath.c_str());
    return true;
}

} } }
