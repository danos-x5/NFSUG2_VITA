// The combined install: checks, each pack's Endscript over files held in memory, each file written once, a later
// pack's install started from the installed stack; a failure changes nothing.

#include "carpack_install.h"
#include "mods_edit.h"
#include "../car_sound_tuner/car_sound_tuner.h"
#include "../car_sound_tuner/install/gin.h"
#include "binary/cartypeinfos.h"
#include "binary/database.h"
#include "binary/endscript.h"
#include "binary/gcareer.h"
#include "binary/lz.h"
#include "lods/lods.h"
#include "tpk/palette.h"
#include <overlay.h>
#include <platform/log.h>
#include <platform/sha256.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <memory>
#include <new>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __vita__
#include <malloc.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#else
#include <chrono>
#endif

namespace ug2 { namespace carpack {

namespace
{

const size_t Block = 512 * 1024;
const char* const GlobalB = "GLOBAL/GlobalB.lzc";
const uint32_t CarTypeInfosChunk = 0x34600, CarTypeInfoBytes = 0x890;
const uint32_t PartsChunk = 0x80034602, PartArrayChunk = 0x34604, PartBytes = 0xE;
const uint32_t CareerChunk = 0x80034a10, CarUnlocksChunk = 0x34a1f, CarUnlockBytes = 0xc;
const int StockPartLimit = 16000;
const int SideRevision = 1;

std::atomic<uint64_t> g_read{ 0 }, g_written{ 0 };     // the install's file bytes, for the time lines

uint64_t nowUs()
{
#ifdef __vita__
    return sceKernelGetProcessTimeWide();
#else
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
#endif
}

// A step's time and file bytes for its log line.
struct Timer
{
    uint64_t start = nowUs(), read = g_read.load(), written = g_written.load();
    void log(const std::string& what, const std::string& more = std::string()) const
    {
        std::string heap;
#ifdef __vita__
        const struct mallinfo m = mallinfo();
        SceKernelFreeMemorySizeInfo free;
        free.size = sizeof(free);
        heap = "; heap " + std::to_string(m.uordblks / 1000000) + " MB in use, " +
               std::to_string(m.arena / 1000000) + " MB taken";
        if (sceKernelGetFreeMemorySize(&free) >= 0)
            heap += ", " + std::to_string(free.size_user / 1000000) + " MB of user memory free";
#endif
        pf::logInfo("carpack: time %s: %llu ms, %.1f MB read, %.1f MB written%s%s%s", what.c_str(),
                    (unsigned long long)((nowUs() - start) / 1000), double(g_read.load() - read) / 1e6,
                    double(g_written.load() - written) / 1e6, more.empty() ? "" : "; ", more.c_str(), heap.c_str());
    }
};

std::string lower(std::string s)
{
    for (char& c : s)
        c = c >= 'A' && c <= 'Z' ? char(c + 32) : c == '\\' ? '/' : c;
    return s;
}

bool isFile(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}

bool isFolder(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool readFile(const std::string& path, bin::Bytes* out, std::string* error)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
    {
        *error = "cannot open " + path;
        return false;
    }
    out->clear();
    if (fseeko(f, 0, SEEK_END) == 0)
    {
        const off_t size = ftello(f);
        if (size > 0)
            out->reserve(size_t(size));
        fseeko(f, 0, SEEK_SET);
    }
    std::unique_ptr<uint8_t[]> buf(new uint8_t[Block]);
    size_t n;
    while ((n = fread(buf.get(), 1, Block, f)) > 0)
    {
        out->insert(out->end(), buf.get(), buf.get() + n);
        g_read += n;
    }
    const bool bad = ferror(f) != 0;
    fclose(f);
    if (bad)
        *error = "cannot read " + path;
    return !bad;
}

bool writeFile(const std::string& path, const uint8_t* data, size_t size)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const bool written = fwrite(data, 1, size, f) == size;
    g_written += size;
    return fclose(f) == 0 && written;
}

bool writeFile(const std::string& path, const bin::Bytes& bytes)
{
    return writeFile(path, bytes.data(), bytes.size());
}

bool copyFile(const std::string& from, const std::string& to, uint64_t* size)
{
    FILE* in = fopen(from.c_str(), "rb");
    FILE* out = in ? fopen(to.c_str(), "wb") : nullptr;
    std::unique_ptr<uint8_t[]> buf(new uint8_t[Block]);
    uint64_t total = 0;
    bool ok = in && out;
    size_t n;
    while (ok && (n = fread(buf.get(), 1, Block, in)) > 0)
    {
        ok = fwrite(buf.get(), 1, n, out) == n;
        total += n;
        g_read += n;
        g_written += n;
    }
    ok = ok && !ferror(in);
    if (in)
        fclose(in);
    if (out)
        ok = fclose(out) == 0 && ok;
    *size = total;
    return ok;
}

bool makeFolders(const std::string& root, const std::string& relative)
{
    for (size_t at = relative.find('/'); at != std::string::npos; at = relative.find('/', at + 1))
    {
        const std::string folder = root + "/" + relative.substr(0, at);
        if (mkdir(folder.c_str(), 0777) != 0 && errno != EEXIST)
            return false;
    }
    return true;
}

std::string join(const std::vector<std::string>& names)
{
    std::string text;
    for (size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return text;
}

std::string hex(const bin::Bytes& data)
{
    return pf::sha256Hex(data.data(), data.size());
}

// FNV-1a over 64-bit words, in hex: a written file's check.
std::string sum(const uint8_t* data, size_t size)
{
    uint64_t h = 0xcbf29ce484222325ull ^ size;
    size_t at = 0;
    for (; at + 8 <= size; at += 8)
    {
        uint64_t word;
        memcpy(&word, data + at, 8);
        h = (h ^ word) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    for (; at < size; ++at)
        h = (h ^ data[at]) * 0x100000001b3ull;
    char text[17];
    snprintf(text, sizeof text, "%016llx", (unsigned long long)h);
    return text;
}

// A top-level chunk's data in an unpacked file, or null.
const uint8_t* chunk(const bin::Bytes& file, uint32_t wanted, uint32_t* size)
{
    for (size_t at = 0; at + 8 <= file.size();)
    {
        uint32_t id, length;
        memcpy(&id, &file[at], 4);
        memcpy(&length, &file[at + 4], 4);
        if (length > file.size() - at - 8)
            return nullptr;
        if (id == wanted)
        {
            *size = length;
            return &file[at + 8];
        }
        at += 8 + length;
    }
    return nullptr;
}

// An unpacked GlobalB's CarTypeInfo array and record count.
const uint8_t* carTypes(const bin::Bytes& file, uint32_t* count)
{
    uint32_t size = 0;
    const uint8_t* data = chunk(file, CarTypeInfosChunk, &size);
    if (!data || size < 8)
        return nullptr;
    *count = (size - 8) / CarTypeInfoBytes;
    return data + 8;
}

struct CarType
{
    std::string name;
    bool stockTable;            // 0x516500 lists it: a geometry name, game bit 1, a racer
};

std::vector<CarType> carList(const bin::Bytes& file)
{
    std::vector<CarType> out;
    uint32_t count = 0;
    const uint8_t* at = carTypes(file, &count);
    for (uint32_t i = 0; at && i < count; ++i, at += CarTypeInfoBytes)
    {
        int32_t usage;
        memcpy(&usage, at + 0x844, 4);
        const char* name = reinterpret_cast<const char*>(at);
        out.push_back({ std::string(name, strnlen(name, 0x20)), at[0x40] != 0 && ((at[0xDA] >> 1) & 1) && usage == 0 });
    }
    return out;
}

// A DBCarParts chunk's part count as Unlimiter reads it.
int partCount(const bin::Bytes& file)
{
    uint32_t size = 0;
    const uint8_t* parts = chunk(file, PartsChunk, &size);
    for (uint32_t at = 0; parts && at + 8 <= size;)
    {
        uint32_t id, length;
        memcpy(&id, parts + at, 4);
        memcpy(&length, parts + at + 4, 4);
        if (length > size - at - 8)
            break;
        if (id == PartArrayChunk)
            return int(length / PartBytes);
        at += 8 + length;
    }
    return 0;
}

bool unpacked(const bin::Bytes& file, bin::Bytes* out)
{
    if (!bin::packed(file.data(), file.size()))
    {
        *out = file;
        return true;
    }
    return bin::unpack(file.data(), file.size(), out);
}

// Every install of the pack reads it, or a chosen car's does.
bool needed(const Choice& c, const PinnedFile& f)
{
    return f.car < 0 || (size_t(f.car) < c.pack->cars.size() && c.cars.count(c.pack->cars[size_t(f.car)]));
}

const PinnedFile* pinned(const std::vector<PinnedFile>& table, const std::string& path)
{
    const std::string key = lower(path);
    for (const PinnedFile& f : table)
        if (lower(f.path) == key)
            return &f;
    return nullptr;
}

// A held file's bytes outside the C heap (a memory block on the Vita), so they never fragment it.
class Held
{
public:
    explicit Held(const bin::Bytes& bytes) : m_size(bytes.size())
    {
#ifdef __vita__
        const SceSize rounded = SceSize((m_size + 0xFFF) & ~size_t(0xFFF));
        m_block = m_size >= MemoryBlockBytes
                      ? sceKernelAllocMemBlock("carpack_file", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, rounded, nullptr)
                      : -1;
        void* base = nullptr;
        if (m_block >= 0 && sceKernelGetMemBlockBase(m_block, &base) >= 0)
            m_data = static_cast<uint8_t*>(base);
        else if (m_block >= 0)
            sceKernelFreeMemBlock(m_block), m_block = -1;
#endif
#ifndef __vita__
        if (m_size >= MemoryBlockBytes)
            m_data = static_cast<uint8_t*>(malloc(m_size));
#endif
        if (!m_data)
            m_data = new (std::nothrow) uint8_t[m_size ? m_size : 1];
        if (m_data && m_size)
            memcpy(m_data, bytes.data(), m_size);
    }
    ~Held()
    {
#ifdef __vita__
        if (m_block >= 0)
            sceKernelFreeMemBlock(m_block);
        else
#else
        if (m_size >= MemoryBlockBytes)
            free(m_data);
        else
#endif
            delete[] m_data;
    }
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
    bool ok() const { return m_data != nullptr; }
    const uint8_t* data() const { return m_data; }
    size_t size() const { return m_size; }

private:
    static const size_t MemoryBlockBytes = 256 * 1024;
    uint8_t* m_data = nullptr;
    size_t m_size;
#ifdef __vita__
    SceUID m_block = -1;
#endif
};

// A file of the new install: bytes in memory, a mod file to copy or convert, or one the installed stack has.
struct Staged
{
    enum Kind { Memory, Copy, Vinyl, Geometry, Prior, Kept };   // Kept: a database the install serialises at the end
    std::string path;                           // as stored
    Kind kind = Memory;
    std::shared_ptr<Held> data;                 // Memory; null while a script has it loaded
    std::string source;                         // Copy, Vinyl, Geometry: the mod file; Prior: the installed file
    uint64_t size = 0;                          // Vinyl, Geometry: once converted
    std::string sum;                            // a script's file: once written; Prior: as recorded
};

// What a later pack's install needs of the packs before it (StackFile).
struct Side
{
    bool careers = true;
    size_t scripted = 0;                        // stamp files the scripts wrote, before the settings files
    std::map<std::string, std::string> sums;    // a script's file to its sum
    std::map<std::string, size_t> copied;       // lower-case path to the pack that copied it
    std::map<std::string, std::pair<size_t, std::string>> claims;  // key to its pack and value's SHA-256
};

std::string formatSide(const Side& s)
{
    std::string text = "stack " + std::to_string(SideRevision) + "\ncareers " + (s.careers ? "1" : "0") +
                       "\nscripted " + std::to_string(s.scripted) + "\n";
    for (const auto& sum : s.sums)
        text += "sum " + sum.second + " " + sum.first + "\n";
    for (const auto& c : s.copied)
        text += "copied " + std::to_string(c.second) + " " + c.first + "\n";
    for (const auto& c : s.claims)
        text += "claim " + std::to_string(c.second.first) + " " + c.second.second + " " + c.first + "\n";
    const bin::Bytes bytes(text.begin(), text.end());
    return text + "check " + hex(bytes) + "\n";
}

bool parseSide(const std::string& text, Side* out)
{
    const size_t check = text.rfind("check ");
    if (check == std::string::npos || text.compare(check, std::string::npos, "check " +
            hex(bin::Bytes(text.begin(), text.begin() + long(check))) + "\n") != 0)
        return false;
    Side s;
    size_t at = 0;
    int line = 0;
    while (at < check)
    {
        const size_t end = text.find('\n', at);
        const std::string l = text.substr(at, end - at);
        at = end + 1;
        const size_t a = l.find(' '), b = a == std::string::npos ? a : l.find(' ', a + 1);
        const std::string word = l.substr(0, a), first = l.substr(a + 1, b == std::string::npos ? b : b - a - 1);
        const std::string rest = b == std::string::npos ? std::string() : l.substr(b + 1);
        ++line;
        if (line == 1 && l != "stack " + std::to_string(SideRevision))
            return false;
        else if (line == 2 && (word != "careers" || (first != "0" && first != "1")))
            return false;
        else if (line == 2)
            s.careers = first == "1";
        else if (line == 3 && (word != "scripted" || first.empty()))
            return false;
        else if (line == 3)
            s.scripted = size_t(strtoull(first.c_str(), nullptr, 10));
        else if (word == "sum" && first.size() == 16 && !rest.empty())
            s.sums[rest] = first;
        else if (word == "copied" && !rest.empty())
            s.copied[rest] = size_t(strtoull(first.c_str(), nullptr, 10));
        else if (word == "claim" && b != std::string::npos)
        {
            const size_t c = rest.find(' ');
            if (c != 64)
                return false;
            s.claims[rest.substr(c + 1)] = { size_t(strtoull(first.c_str(), nullptr, 10)), rest.substr(0, c) };
        }
        else if (line > 3)
            return false;
    }
    *out = s;
    return line >= 3;
}

class Install;

// The Endscript's files for the pack being run: its checked files, the stock base and the staged game files.
class Stage : public bin::end::Host
{
public:
    Stage(Install& install) : m_install(install) {}
    bool readMod(const std::string& path, bin::Bytes* out, std::string* error) override;
    bool modExists(const std::string& path) override;
    bool readGame(const std::string& path, bin::Bytes* out, std::string* error) override;
    bool gameExists(const std::string& path) override;
    bool writeGame(const std::string& path, const bin::Bytes& data, std::string* error) override;
    bool loadGame(const std::string& path, bin::Bytes* out, std::string* error) override;
    bool saveGame(const std::string& path, bin::Bytes&& data, std::string* error) override;
    bool keepsDatabases() const override;
    bin::Database* keptDatabase(const std::string& path) override;
    void keepDatabase(const std::string& path, std::unique_ptr<bin::Database> db) override;
    bool keptSaved(const std::string& path, bin::Database& db, std::string* error) override;
    // Serialises each kept database once, in first-write order.
    bool serialise(std::string* error);
    bool copyToGame(const std::string& modPath, const std::string& gamePath, std::string* error) override;
    void log(const std::string& line) override { pf::logInfo("carpack: %s", line.c_str()); }

    bool claim(const std::string& key, const bin::Bytes& value, std::string* error);
    bool write(const std::string& path, bin::Bytes&& data, std::string* error);
    bool content(const Staged& f, bin::Bytes* out, std::string* error);
    // A new file's stored path, in the staged folders' case.
    std::string place(const std::string& path);
    void add(const Staged& f);
    void clear();

    std::vector<Staged> files;                  // in first-write order
    std::map<std::string, size_t> copied;       // lower-case path to the pack that copied it
    std::map<std::string, std::pair<size_t, std::string>> claims;  // key to its pack and value's SHA-256
    bool priorBad = false;                      // an installed file the install reads is not as recorded

private:
    const PinnedFile* modFile(const std::string& path) const;
    bool shared(const std::string& path, const Staged& now, std::string* error);
    bool same(const Staged& a, const Staged& b, std::string* error);
    void record(const std::string& path, Staged f);
    Install& m_install;
    std::map<std::string, size_t> m_written;    // lower-case path to its files index
    std::map<std::string, std::string> m_names; // lower-case staged file and folder paths to their stored case
    std::map<std::string, std::shared_ptr<bin::Database>> m_kept;   // lower-case path to its database
    std::vector<std::shared_ptr<bin::Database>> m_retired;          // replaced; a run may still hold one
};

// Every list.def pack with all its cars chosen.
bool fullSet(const std::vector<Choice>& packs)
{
    for (const modreq::CarSet& set : modreq::carSets())
    {
        bool whole = false;
        for (const Choice& c : packs)
            if (c.pack && c.pack->name == set.name)
                whole = c.cars.size() == c.pack->cars.size();
        if (!whole)
            return false;
    }
    return true;
}

class Install
{
public:
    Install(const Options& o) : options(o), staging(overlay::stagingFolder(o.gameFolder, overlay::StackFolder)),
                                live(overlay::modFolder(o.gameFolder, overlay::StackFolder)), stage(*this)
    {
        base = o.base;
        if (!base)
        {
            own.reset(new GameFolder(o.gameFolder));
            base = own.get();
        }
        std::vector<std::string> order;
        overlay::Stamp installed;
        if (o.givenOrder)
            for (const Choice& c : o.packs)
                order.push_back(c.pack ? c.pack->name : std::string());
        else if (fullSet(o.packs))
            pf::logInfo("carpack: every pack with all its cars: list.def's order, as online play needs");
        else if (overlay::readStamp(live, &installed, nullptr))
            for (const overlay::StampPack& p : installed.packs)
                order.push_back(p.name);
        for (const modreq::CarSet& set : modreq::carSets())
            if (std::find(order.begin(), order.end(), set.name) == order.end())
                order.push_back(set.name);
        for (const std::string& name : order)
            for (const Choice& c : o.packs)
                if (c.pack && c.pack->name == name && !c.cars.empty())
                    stack.push_back(c);
    }

    bool run(std::string* error);
    bool ready(std::string* error);
    bool known(std::string* error) const;
    bool installedAlready() const;
    bool otherOff(std::string* error) const;
    bool writeStates(std::string* error);
    void restoreStates();
    bool step(const std::string& what, std::string* error)
    {
        if (options.abort && options.abort->load())
        {
            *error = "Cancelled.";
            return false;
        }
        return !options.fault || options.fault(what, error);
    }
    void progress(float f, const std::string& text)
    {
        fraction = f;
        if (options.progress)
            options.progress(f, text);
    }
    const Pack& pack(size_t i) const { return *stack[i].pack; }
    std::string titles(size_t from = 0, size_t to = ~size_t(0)) const
    {
        std::vector<std::string> names;
        for (size_t i = from; i < stack.size() && i < to; ++i)
            names.push_back(stack[i].pack->title);
        return join(names);
    }
    bool vinyl(const std::string& source, const std::string& to, uint64_t* size, std::string* error);
    bool lods(const std::string& source, const std::string& to, uint64_t* size, std::string* error);

    const Options& options;
    std::string staging, live;
    float fraction = 0;
    BaseFiles* base = nullptr;
    std::unique_ptr<GameFolder> own;
    std::vector<Choice> stack;                  // packs with cars, in install order
    size_t current = 0;                         // the pack being run
    size_t prefix = 0;                          // packs the installed stack has, not run again
    Stage stage;

private:
    bool dropDamaged(const std::string& path)
    {
        if (options.removeDamaged)
            remove(path.c_str());
        return false;
    }
    bool checkMod(size_t from, size_t to, std::string* error);
    bool checkStock(std::string* error);
    bool checkNames(std::string* error);
    size_t reusable();
    bool remodel(size_t k);
    unsigned keepCars();
    bool scripts(std::string* error);
    bool script(std::string* error);
    bool added(const std::vector<CarType>& before, std::string* error);
    bool limits(std::string* error);
    bool writeFiles(std::vector<std::string>* reused, std::string* error);
    bool settings(std::string* error);
    bool records(size_t scripted, std::string* error);
    bool globalB(bin::Bytes* out, std::string* error);
    bool carTypes(std::vector<CarType>* out, std::string* error);
    std::unique_ptr<bin::Keys> m_keys;                     // parseOnce: every pack's keys, for the kept databases
    std::map<std::string, std::string> m_copies;            // parseOnce: copy_incareer's car to source
    void rollback();
    bool remodelled = false;                                // reusable(): the reused packs' models are made again
    bool m_madeMods = false;
    std::vector<std::pair<std::string, std::pair<bool, bin::Bytes>>> m_states;  // file, existed, bytes before
    std::vector<overlay::Checked> m_stock;      // the stock files' check, for the new install's record
};

const PinnedFile* Stage::modFile(const std::string& path) const
{
    const Choice& c = m_install.stack[m_install.current];
    const PinnedFile* f = pinned(c.pack->files, path);
    return f && needed(c, *f) ? f : nullptr;
}

bool Stage::readMod(const std::string& path, bin::Bytes* out, std::string* error)
{
    const PinnedFile* f = modFile(path);
    if (!f)
    {
        *error = "the endscript reads " + path + ", which is not a checked file of the mod";
        return false;
    }
    return readFile(m_install.stack[m_install.current].modRoot + "/" + f->path, out, error);
}

bool Stage::modExists(const std::string& path)
{
    const PinnedFile* f = modFile(path);
    return f && isFile(m_install.stack[m_install.current].modRoot + "/" + f->path);
}

bool Stage::content(const Staged& f, bin::Bytes* out, std::string* error)
{
    switch (f.kind)
    {
    case Staged::Memory:
        if (!f.data)
            return (*error = f.path + " is loaded by the pack's scripts", false);
        out->assign(f.data->data(), f.data->data() + f.data->size());
        return true;
    case Staged::Copy:
        return readFile(f.source, out, error);
    case Staged::Prior:
        if (!readFile(f.source, out, error) || (!f.sum.empty() && sum(out->data(), out->size()) != f.sum))
        {
            priorBad = true;
            *error = "the installed " + f.path + " is not the one the stack wrote";
            return false;
        }
        return true;
    case Staged::Kept:
    {
        auto it = m_kept.find(lower(f.path));
        return it != m_kept.end() ? it->second->save(out, error)
                                  : (*error = "the database of " + f.path + " is gone", false);
    }
    case Staged::Vinyl:
    case Staged::Geometry:
        break;
    }
    const std::string temp = m_install.staging + "/vinyls.tmp";
    uint64_t size = 0;
    const bool ok = (f.kind == Staged::Vinyl ? m_install.vinyl(f.source, temp, &size, error)
                                             : m_install.lods(f.source, temp, &size, error)) &&
                    readFile(temp, out, error);
    remove(temp.c_str());
    return ok;
}

bool Stage::readGame(const std::string& path, bin::Bytes* out, std::string* error)
{
    auto it = m_written.find(lower(path));
    if (it != m_written.end())
        return content(files[it->second], out, error);
    if (!pinned(stockFiles(), path))
    {
        *error = "the endscript reads the game file " + path + ", which is not a checked stock file";
        return false;
    }
    return m_install.base->read(path, out, error);
}

bool Stage::loadGame(const std::string& path, bin::Bytes* out, std::string* error)
{
    auto it = m_written.find(lower(path));
    if (it == m_written.end() || files[it->second].kind != Staged::Memory || !files[it->second].data)
        return readGame(path, out, error);
    const Held& held = *files[it->second].data;
    out->assign(held.data(), held.data() + held.size());
    files[it->second].data.reset();
    return true;
}

bool Stage::gameExists(const std::string& path)
{
    return m_written.count(lower(path)) || m_install.base->exists(path);
}

bool Stage::claim(const std::string& key, const bin::Bytes& value, std::string* error)
{
    const std::string sha = hex(value);
    auto it = claims.find(key);
    if (it != claims.end() && it->second.first != m_install.current && it->second.second != sha)
    {
        *error = "car packs " + m_install.pack(it->second.first).title + " and " +
                 m_install.pack(m_install.current).title + " both set " + key + "; only one of them can be on";
        return false;
    }
    claims[key] = { m_install.current, sha };
    return true;
}

bool Stage::same(const Staged& a, const Staged& b, std::string* error)
{
    bin::Bytes one, two;
    if (a.kind == b.kind && (a.kind == Staged::Vinyl || a.kind == Staged::Geometry) && readFile(a.source, &one, error) &&
        readFile(b.source, &two, error) && one == two)
        return true;
    return content(a, &one, error) && content(b, &two, error) && one == two;
}

// A file another pack copied: same bytes only.
bool Stage::shared(const std::string& path, const Staged& now, std::string* error)
{
    auto copiedBy = copied.find(lower(path));
    auto it = m_written.find(lower(path));
    if (copiedBy == copied.end() || copiedBy->second == m_install.current || it == m_written.end())
        return true;
    std::string why;
    if (same(files[it->second], now, &why))
        return true;
    *error = priorBad ? why : "car packs " + m_install.pack(copiedBy->second).title + " and " +
                              m_install.pack(m_install.current).title + " both install " + files[it->second].path +
                              "; only one of them can be on";
    return false;
}

std::string Stage::place(const std::string& path)
{
    const std::string relative = m_install.base->stored(path);
    std::string out, key;
    bool found = true;
    for (size_t start = 0; start <= relative.size();)
    {
        const size_t end = std::min(relative.find('/', start), relative.size());
        std::string part = relative.substr(start, end - start);
        key += (key.empty() ? "" : "/") + lower(part);
        if (found)
        {
            auto it = m_names.find(key);
            found = it != m_names.end();
            if (found)
                part = it->second.substr(it->second.rfind('/') + 1);
        }
        out += (out.empty() ? "" : "/") + part;
        start = end + 1;
    }
    return out;
}

void Stage::add(const Staged& f)
{
    for (size_t at = 0; at != std::string::npos;)
    {
        at = f.path.find('/', at + 1);
        const std::string part = f.path.substr(0, at);
        m_names.insert({ lower(part), part });
    }
    m_written[lower(f.path)] = files.size();
    files.push_back(f);
}

void Stage::record(const std::string& path, Staged f)
{
    auto kept = m_kept.find(lower(path));
    if (f.kind != Staged::Kept && kept != m_kept.end())
    {
        m_retired.push_back(kept->second);
        m_kept.erase(kept);
    }
    auto it = m_written.find(lower(path));
    if (it == m_written.end())
    {
        f.path = place(path);
        add(f);
        return;
    }
    f.path = files[it->second].path;
    files[it->second] = f;
}

void Stage::clear()
{
    files.clear();
    copied.clear();
    claims.clear();
    m_written.clear();
    m_names.clear();
    m_kept.clear();
    m_retired.clear();
    priorBad = false;
}

bool Stage::keepsDatabases() const
{
    return m_install.options.parseOnce;
}

bin::Database* Stage::keptDatabase(const std::string& path)
{
    auto it = m_kept.find(lower(path));
    return it == m_kept.end() ? nullptr : it->second.get();
}

void Stage::keepDatabase(const std::string& path, std::unique_ptr<bin::Database> db)
{
    auto it = m_kept.find(lower(path));
    if (it != m_kept.end())
        m_retired.push_back(it->second);
    m_kept[lower(path)] = std::shared_ptr<bin::Database>(std::move(db));
}

bool Stage::keptSaved(const std::string& path, bin::Database& db, std::string* error)
{
    std::shared_ptr<bin::Database>& slot = m_kept[lower(path)];
    if (slot.get() != &db)
    {
        auto old = std::find_if(m_retired.begin(), m_retired.end(),
                                [&](const std::shared_ptr<bin::Database>& r) { return r.get() == &db; });
        if (old == m_retired.end())
            return (*error = "the database of " + path + " is not the install's", false);
        if (slot)
            m_retired.push_back(slot);
        slot = *old;
    }
    const Options& o = m_install.options;
    bin::GCareers* careers = static_cast<bin::GCareers*>(db.manager("GCareers"));
    for (size_t i = 0; lower(path) == lower(GlobalB) && o.careerOverrides && careers && i <= m_install.current &&
                       i < m_install.stack.size(); ++i)
        for (const CareerAs& c : m_install.pack(i).careerAs)
            // Port: deviation (user decisions, docs/carpack.md#career-unlocks): the car unlocks as the stock car
            if (!careers->unlockAs(c.car, c.as, error))
                return false;
    Staged f;
    f.kind = Staged::Kept;
    if (!shared(path, f, error))
        return false;
    record(path, f);
    return true;
}

bool Stage::serialise(std::string* error)
{
    for (Staged& f : files)
    {
        if (f.kind != Staged::Kept)
            continue;
        auto it = m_kept.find(lower(f.path));
        bin::Bytes out;
        if (it == m_kept.end() || !it->second->save(&out, error))
            return (error->empty() ? (*error = "cannot serialise " + f.path) : *error, false);
        m_kept.erase(it);
        f.kind = Staged::Memory;
        f.size = out.size();
        f.data = std::make_shared<Held>(out);
        if (!f.data->ok())
            return (*error = "out of memory for " + f.path, false);
    }
    m_kept.clear();
    m_retired.clear();
    return true;
}

bool Stage::write(const std::string& path, bin::Bytes&& data, std::string* error)
{
    Staged f;
    f.size = data.size();
    f.data = std::make_shared<Held>(data);
    bin::Bytes().swap(data);
    if (!f.data->ok())
        return (*error = "out of memory for " + path, false);
    if (!shared(path, f, error))
        return false;
    record(path, f);
    return true;
}

// Each career's GCarUnlocks record of a car.
std::vector<uint8_t*> carUnlocks(bin::Bytes& file, const std::string& car)
{
    std::vector<uint8_t*> found;
    const uint32_t key = bin::hash(car);
    for (size_t at = 0; at + 8 <= file.size();)
    {
        uint32_t id, size;
        memcpy(&id, &file[at], 4);
        memcpy(&size, &file[at + 4], 4);
        if (size > file.size() - at - 8)
            break;
        for (size_t sub = at + 8; id == CareerChunk && sub + 8 <= at + 8 + size;)
        {
            uint32_t subId, subSize;
            memcpy(&subId, &file[sub], 4);
            memcpy(&subSize, &file[sub + 4], 4);
            if (subSize > at + 8 + size - sub - 8)
                break;
            for (size_t r = sub + 8; subId == CarUnlocksChunk && r + CarUnlockBytes <= sub + 8 + subSize;
                 r += CarUnlockBytes)
            {
                uint32_t name;
                memcpy(&name, &file[r], 4);
                if (name == key)
                    found.push_back(&file[r]);
            }
            sub += 8 + subSize;
        }
        at += 8 + size;
    }
    return found;
}

// A pack's cars take their stock cars' career unlock events.
bool careerAs(const Pack& pack, bin::Bytes* data, std::string* error)
{
    for (const CareerAs& c : pack.careerAs)
    {
        const std::vector<uint8_t*> car = carUnlocks(*data, c.car), as = carUnlocks(*data, c.as);
        if (car.size() > as.size())
        {
            *error = "GlobalB has a career unlock of " + c.car + " without one of " + c.as;
            return false;
        }
        // Port: deviation (user decisions, docs/carpack.md#career-unlocks): the car unlocks as the stock car
        for (size_t i = 0; i < car.size(); ++i)
            memcpy(car[i] + 4, as[i] + 4, CarUnlockBytes - 4);
    }
    return true;
}

bool Stage::writeGame(const std::string& path, const bin::Bytes& data, std::string* error)
{
    return saveGame(path, bin::Bytes(data), error);
}

bool Stage::saveGame(const std::string& path, bin::Bytes&& data, std::string* error)
{
    const Options& o = m_install.options;
    for (size_t i = 0; lower(path) == lower(GlobalB) && o.careerOverrides && i <= m_install.current &&
                       i < m_install.stack.size(); ++i)
        if (!careerAs(m_install.pack(i), &data, error))
            return false;
    return write(path, std::move(data), error);
}

bool Stage::copyToGame(const std::string& modPath, const std::string& gamePath, std::string* error)
{
    const PinnedFile* from = modFile(modPath);
    if (!from)
    {
        *error = "the endscript copies " + modPath + ", which is not a checked file of the mod";
        return false;
    }
    Staged f;
    f.source = m_install.stack[m_install.current].modRoot + "/" + from->path;
    if (gamePath.size() > 4 && lower(gamePath.substr(gamePath.size() - 4)) == ".gin")
    {
        bin::Bytes original, converted;
        carsound::gin::Report report;
        std::string why;
        if (!readFile(f.source, &original, error))
            return false;
        // NFSU2 Car Sound Tuner 1.2.0.1337: deviation (user, 5 Dec 2026): above-limit engine files converted, kept data has the original
        if (carsound::gin::convertFile(original, &converted, &report, &why))
        {
            pf::logInfo("carpack: %s converted (%s): %u Hz, %d grains, %u samples, %u bytes -> %u Hz, %d grains, "
                        "%u samples, %u bytes%s", gamePath.c_str(), carsound::ginConversion().c_str(),
                        report.rateBefore, report.grainsBefore, unsigned(report.samplesBefore),
                        unsigned(report.bytesBefore), report.rateAfter, report.grainsAfter,
                        unsigned(report.samplesAfter), unsigned(report.bytesAfter),
                        report.withinLimits ? "" : "; still above a stock limit");
            if (!write(gamePath, std::move(converted), error))
                return false;
            copied[lower(gamePath)] = m_install.current;
            return true;
        }
        if (!why.empty())
            pf::logError("carpack: %s copied as it is: %s", gamePath.c_str(), why.c_str());
    }
    const size_t slash = gamePath.find_last_of("/\\");
    const std::string file = lower(gamePath.substr(slash == std::string::npos ? 0 : slash + 1));
    f.kind = file == "vinyls.bin" ? Staged::Vinyl : file == "geometry.bin" ? Staged::Geometry : Staged::Copy;
    f.size = from->size;
    if (!shared(gamePath, f, error))
        return false;
    record(gamePath, f);
    copied[lower(gamePath)] = m_install.current;
    return true;
}

bool Install::vinyl(const std::string& source, const std::string& to, uint64_t* size, std::string* error)
{
    const Timer timer;
    tpk::PaletteReport report;
    bool converted = false;
    std::string why;
    const float at = fraction;
    const tpk::Tick tick = [&](unsigned done, unsigned total) {
        if (done % 64 == 0)
            progress(at, "Converting the vinyls: " + std::to_string(done * 100 / total) + "%");
        return !options.abort || !options.abort->load();
    };
    // Port: deviation (user, 9 Dec 2026): 32-bit vinyls of at most 256 colours become stock 8-bit palette ones
    if (!tpk::paletteFile(source, to, &converted, &report, &why, tick, options.threads) || !converted)
    {
        remove(to.c_str());
        if (why == "cancelled")
            return (*error = "Cancelled.", false);
        if (!why.empty())
            pf::logError("carpack: %s copied as it is: %s", to.c_str(), why.c_str());
        if (!copyFile(source, to, size))
            return (*error = "cannot copy " + source, false);
        return true;
    }
    g_read += report.bytesBefore;
    g_written += report.bytesAfter;
    pf::logInfo("carpack: %s converted (%s): %u of %u textures to 8-bit palettes (%u kept: %u above 256 colours, "
                "%u other formats%s%s), %u mip chains built, %u cut; %llu -> %llu bytes",
                to.substr(staging.size() + 1).c_str(), tpk::paletteConversion().c_str(), report.converted,
                report.textures, report.textures - report.converted, report.tooManyColours, report.otherFormat,
                report.firstKept.empty() ? "" : "; first: ", report.firstKept.c_str(), report.levelsBuilt,
                report.levelsCut, (unsigned long long)report.bytesBefore, (unsigned long long)report.bytesAfter);
    timer.log("vinyls " + to.substr(staging.size() + 1), std::to_string(options.threads ? options.threads : 1) +
              " threads");
    *size = report.bytesAfter;
    return true;
}

bool Install::lods(const std::string& source, const std::string& to, uint64_t* size, std::string* error)
{
    const Timer timer;
    lods::Report report;
    bool converted = false;
    std::string why;
    const float at = fraction;
    const lods::Tick tick = [&](unsigned done, unsigned total) {
        if (done % 32 == 0)
            progress(at, "Making the car's distant models: " + std::to_string(done * 100 / (total ? total : 1)) + "%");
        return !options.abort || !options.abort->load();
    };
    const std::string path = to.substr(staging.size() + 1);
    // Port: deviation (user, 16 Dec 2026): a pack car whose models B to D copy A gets simpler ones made from A
    if (!lods::lodFile(source, to, &converted, &report, &why, tick, lods::Targets(), options.threads) || !converted)
    {
        remove(to.c_str());
        if (why == "cancelled")
            return (*error = "Cancelled.", false);
        if (!why.empty())
            pf::logError("carpack: %s copied as it is: %s", path.c_str(), why.c_str());
        else if (report.solids)
            pf::logInfo("carpack: %s keeps its models (%u solids, %.0f%% of the default kit copied)", path.c_str(),
                        report.solids, 100.0 * report.kitCopied);
        if (!copyFile(source, to, size))
            return (*error = "cannot copy " + source, false);
        return true;
    }
    struct stat info;
    const uint64_t bytes = stat(to.c_str(), &info) == 0 ? uint64_t(info.st_size) : 0;
    g_read += 2 * bytes;
    g_written += bytes;
    pf::logInfo("carpack: %s rebuilt (%s): %u of %u solids, triangles B %u -> %u, C %u -> %u, D %u -> %u, groups "
                "B %u -> %u, C %u -> %u, D %u -> %u, %llu -> %llu bytes unpacked; %u kept%s%s", path.c_str(),
                lods::conversion().c_str(), report.rebuilt, report.solids, report.trisBefore[0], report.trisAfter[0],
                report.trisBefore[1], report.trisAfter[1], report.trisBefore[2], report.trisAfter[2],
                report.groupsBefore[0], report.groupsAfter[0], report.groupsBefore[1], report.groupsAfter[1],
                report.groupsBefore[2], report.groupsAfter[2], (unsigned long long)report.solidBytesBefore,
                (unsigned long long)report.solidBytesAfter, report.kept, report.firstKept.empty() ? "" : ", first: ",
                report.firstKept.c_str());
    timer.log("lods " + path, std::to_string(report.rebuilt) + " solids; " +
              std::to_string(options.threads ? options.threads : 1) + " threads");
    *size = bytes;
    return true;
}

bool Install::known(std::string* error) const
{
    for (const Choice& c : options.packs)
    {
        if (!c.pack || !modreq::carSetRevision(c.pack->name))
        {
            *error = (c.pack ? c.pack->name : std::string("A pack")) + " is not a car pack of this build.";
            return false;
        }
        for (const std::string& car : c.cars)
            if (std::find(c.pack->cars.begin(), c.pack->cars.end(), car) == c.pack->cars.end())
            {
                *error = car + " is not a car of " + c.pack->title + ".";
                return false;
            }
    }
    return true;
}

bool Install::installedAlready() const
{
    const overlay::Status s = overlay::status(options.gameFolder, overlay::StackFolder);
    if (!s.installed() || s.stamp.packs.size() != stack.size())
        return false;
    for (size_t i = 0; i < stack.size(); ++i)
        if (s.stamp.packs[i].name != stack[i].pack->name || s.stamp.packs[i].cars != stack[i].cars)
            return false;
    return true;
}

bool Install::otherOff(std::string* error) const
{
    std::vector<std::string> on;
    overlay::conflict(options.gameFolder, &on);
    for (const std::string& name : on)
        if (name != overlay::StackFolder)
        {
            *error = "Another mod folder is switched on (mods/" + name + "); switch it off before installing " +
                     (stack.empty() ? std::string("a car pack") : titles()) + ".";
            return false;
        }
    return true;
}

bool Install::checkMod(size_t from, size_t to, std::string* error)
{
    uint64_t total = 0, done = 0;
    for (size_t i = from; i < to && i < stack.size(); ++i)
        for (const PinnedFile& f : stack[i].pack->files)
            total += needed(stack[i], f) ? f.size : 0;
    std::unique_ptr<uint8_t[]> buf(new uint8_t[Block]);
    for (size_t i = from; i < to && i < stack.size(); ++i)
    {
        const Timer timer;
        const Choice& c = stack[i];
        std::vector<overlay::Checked> record = options.recordChecks ? overlay::readChecked(c.modRoot)
                                                                     : std::vector<overlay::Checked>();
        unsigned hashed = 0, kept = 0;
        for (const PinnedFile& f : c.pack->files)
        {
            if (!needed(c, f))
                continue;
            if (!step(std::string("mod ") + f.path, error))
                return false;
            progress(0.05f + 0.1f * float(double(done) / double(total ? total : 1)), "Checking the mod's files");
            done += f.size;
            if (options.recordChecks && overlay::stillChecked(record, c.modRoot, f.path, f.size, f.sha256))
            {
                ++kept;
                continue;
            }
            const std::string path = c.modRoot + "/" + f.path, one = c.pack->title + " " + c.pack->version;
            overlay::Checked now;
            now.path = f.path;
            if (!overlay::fileTime(path, &now.size, &now.seconds, &now.nanoseconds))
            {
                *error = std::string("The mod's file ") + f.path + " is missing.";
                return false;
            }
            if (now.size != f.size)
            {
                *error = std::string("The mod's file ") + f.path + " is not the one of " + one + " (size).";
                return dropDamaged(path);
            }
            FILE* in = fopen(path.c_str(), "rb");
            if (!in)
            {
                *error = std::string("The mod's file ") + f.path + " cannot be read.";
                return false;
            }
            pf::Sha256 hash;
            size_t n;
            while ((n = fread(buf.get(), 1, Block, in)) > 0)
            {
                hash.update(buf.get(), n);
                g_read += n;
            }
            const bool bad = ferror(in) != 0;
            fclose(in);
            if (bad)
            {
                *error = std::string("The mod's file ") + f.path + " cannot be read.";
                return false;
            }
            if (hash.hex() != f.sha256)
            {
                *error = std::string("The mod's file ") + f.path + " is not the one of " + one + " (SHA-256).";
                return dropDamaged(path);
            }
            ++hashed;
            now.sha256 = f.sha256;
            record.erase(std::remove_if(record.begin(), record.end(),
                                        [&](const overlay::Checked& r) { return r.path == now.path; }),
                         record.end());
            record.push_back(now);
        }
        if (hashed && options.recordChecks && !overlay::writeChecked(c.modRoot, record))
            pf::logError("carpack: cannot write %s/%s", c.modRoot.c_str(), overlay::CheckedFile);
        timer.log("check " + c.pack->name + "'s files", std::to_string(hashed) + " hashed, " + std::to_string(kept) +
                  " as checked before");
    }
    return true;
}

bool Install::checkStock(std::string* error)
{
    const Timer timer;
    const std::vector<PinnedFile>& table = stockFiles();
    const std::string game = options.gameFolder;
    const std::vector<overlay::Checked> record = own ? overlay::readChecked(live) : std::vector<overlay::Checked>();
    unsigned hashed = 0;
    m_stock.clear();
    for (size_t i = 0; i < table.size(); ++i)
    {
        const PinnedFile& f = table[i];
        if (!step(std::string("base ") + f.path, error))
            return false;
        progress(0.05f * float(i) / float(table.size()), "Checking the game's files");
        overlay::Checked now;
        if (own)
        {
            now.path = base->stored(f.path);
            now.sha256 = f.sha256;
            bool kept = false;
            for (const overlay::Checked& r : record)
                if (r.path == now.path && overlay::stillChecked(record, game, now.path, f.size, f.sha256))
                {
                    m_stock.push_back(r);
                    kept = true;
                }
            if (kept)
                continue;
            if (!overlay::fileTime(game + "/" + now.path, &now.size, &now.seconds, &now.nanoseconds))
                now.path.clear();
        }
        bin::Bytes data;
        std::string why;
        ++hashed;
        if (!base->exists(f.path) || !base->read(f.path, &data, &why))
        {
            *error = std::string("The game file ") + f.path + " is missing or unreadable.";
            return false;
        }
        if (data.size() != f.size || hex(data) != f.sha256)
        {
            *error = std::string("The game file ") + f.path + " is not the stock US 1.2 one; " + titles() +
                     (stack.size() == 1 ? " installs" : " install") + " only on unmodified files.";
            return false;
        }
        if (own && !now.path.empty())
            m_stock.push_back(now);
    }
    timer.log("check the stock files", std::to_string(hashed) + " of " + std::to_string(table.size()) + " hashed");
    return true;
}

// Car names: none stock, none twice, a countable total.
bool Install::checkNames(std::string* error)
{
    if (!step("names", error))
        return false;
    bin::Bytes packed, file;
    std::string why;
    if (!base->read(GlobalB, &packed, &why) || !unpacked(packed, &file))
    {
        *error = std::string("The game file ") + GlobalB + " cannot be read.";
        return false;
    }
    std::map<std::string, std::string> owner;
    const std::vector<CarType> stock = carList(file);
    for (const CarType& car : stock)
        owner[car.name] = "the game";
    size_t total = stock.size();
    for (const Choice& c : stack)
        for (const std::string& car : c.cars)
        {
            auto it = owner.find(car);
            if (it != owner.end())
            {
                *error = it->second == "the game"
                             ? c.pack->title + "'s car " + car + " is already a car of the game; it cannot be added."
                             : "Car packs " + it->second + " and " + c.pack->title + " both add the car " + car +
                                   "; only one of them can be on with it.";
                return false;
            }
            owner[car] = c.pack->title;
            ++total;
        }
    if (int(total) > options.limits.carTypes)
    {
        *error = "The car packs would make " + std::to_string(total) + " car types; the game counts at most " +
                 std::to_string(options.limits.carTypes) + ".";
        return false;
    }
    return true;
}

// The first k packs' staged models made again, from the kept archives; false when a source is not found.
bool Install::remodel(size_t k)
{
    for (Staged& f : stage.files)
    {
        const std::string path = lower(f.path), name = "/geometry.bin";
        if (path.size() <= name.size() || path.compare(path.size() - name.size(), name.size(), name) != 0)
            continue;
        const auto by = stage.copied.find(path);
        const PinnedFile* from = nullptr;
        unsigned found = 0;
        if (by != stage.copied.end() && by->second < k)
            for (const PinnedFile& p : stack[by->second].pack->files)
            {
                const std::string source = lower(p.path);
                if (p.car >= 0 && path == "cars/" + lower(pack(by->second).cars[size_t(p.car)]) + name &&
                    source.size() > name.size() && needed(stack[by->second], p) &&
                    source.compare(source.size() - name.size(), name.size(), name) == 0)
                {
                    from = &p;
                    ++found;
                }
            }
        if (found != 1)
        {
            pf::logInfo("carpack: %s: its file in the kept archive is not known (%u)", f.path.c_str(), found);
            return false;
        }
        f.kind = Staged::Geometry;
        f.source = stack[by->second].modRoot + "/" + from->path;
        f.size = from->size;
        f.sum.clear();
    }
    return true;
}

// After the scripts ran again (other packs, cars or order): an installed car's files are the same ones when its pack
// is, whatever the rest of the stack, so they are taken from the installed stack. Models need the same rule.
unsigned Install::keepCars()
{
    const overlay::Status s = overlay::status(options.gameFolder, overlay::StackFolder);
    const std::string convert = modreq::carSetConversion();
    bin::Bytes text;
    std::string why;
    Side side;
    // (s.leftovers is this install's own staging folder.)
    if (!s.present || !s.enabled || !s.complete || s.stamp.revision != overlay::StackRevision ||
        lods::without(s.stamp.convert) != lods::without(convert) ||
        !readFile(live + "/" + overlay::StackFile, &text, &why) ||
        !parseSide(std::string(text.begin(), text.end()), &side))
        return 0;
    std::map<std::string, const overlay::StampEntry*> installed;
    for (const overlay::StampEntry& f : s.stamp.files)
        installed[lower(f.path)] = &f;
    unsigned kept = 0;
    for (Staged& f : stage.files)
    {
        const std::string path = lower(f.path);
        const auto now = stage.copied.find(path), then = side.copied.find(path);
        const auto file = installed.find(path);
        if ((f.kind != Staged::Copy && f.kind != Staged::Vinyl && f.kind != Staged::Geometry) ||
            (f.kind == Staged::Geometry && s.stamp.convert != convert) || now == stage.copied.end() ||
            then == side.copied.end() || then->second >= s.stamp.packs.size() || file == installed.end() ||
            file->second->path != f.path)
            continue;
        const overlay::StampPack& p = s.stamp.packs[then->second];
        const Choice& c = stack[now->second];
        bool car = false;
        for (const std::string& name : c.cars)
            car = car || (p.cars.count(name) && path.compare(0, name.size() + 6, "cars/" + lower(name) + "/") == 0);
        if (!car || p.name != c.pack->name || p.version != c.pack->version || p.zip != (c.zip.empty() ? "-" : c.zip) ||
            p.revision != modreq::carSetRevision(p.name))
            continue;
        f.kind = Staged::Prior;
        f.source = live + "/" + f.path;
        f.size = file->second->size;
        ++kept;
    }
    if (kept)
        pf::logInfo("carpack: %u files of cars installed before are taken from the installed stack", kept);
    return kept;
}

// How many installed packs, an unchanged prefix, the install reuses. One with another distant-model rule (0.9.8 had
// none) is reused too, all of it if the packs are the same, with only its models made again.
size_t Install::reusable()
{
    for (const Choice& c : stack)
        if (c.keys)
            return 0;
    const overlay::Status s = overlay::status(options.gameFolder, overlay::StackFolder);
    const size_t k = s.stamp.packs.size();
    const std::string convert = modreq::carSetConversion();
    const bool models = s.stamp.convert != convert && lods::without(s.stamp.convert) == lods::without(convert) &&
                        s.stamp.revision == overlay::StackRevision;
    if (!s.present || !s.enabled || s.leftovers || !s.complete || (s.outdated && !models) || k == 0 ||
        (models ? k > stack.size() : k >= stack.size()))
        return 0;
    for (size_t i = 0; i < k; ++i)
    {
        const overlay::StampPack& p = s.stamp.packs[i];
        const Choice& c = stack[i];
        if (p.name != c.pack->name || p.version != c.pack->version || p.revision != modreq::carSetRevision(p.name) ||
            p.zip != (c.zip.empty() ? "-" : c.zip) || p.cars != c.cars)
            return 0;
    }
    bin::Bytes text;
    std::string why;
    Side side;
    if (!readFile(live + "/" + overlay::StackFile, &text, &why) ||
        !parseSide(std::string(text.begin(), text.end()), &side) || side.careers != options.careerOverrides ||
        side.scripted > s.stamp.files.size())
        return 0;
    for (const auto& c : side.copied)
        if (c.second >= k)
            return 0;
    for (const auto& c : side.claims)
        if (c.second.first >= k)
            return 0;
    stage.clear();
    for (size_t i = 0; i < side.scripted; ++i)
    {
        Staged f;
        f.kind = Staged::Prior;
        f.path = s.stamp.files[i].path;
        f.size = s.stamp.files[i].size;
        f.source = live + "/" + f.path;
        auto sum = side.sums.find(f.path);
        f.sum = sum != side.sums.end() ? sum->second : std::string();
        stage.add(f);
    }
    stage.copied = side.copied;
    stage.claims = side.claims;
    if (models)
    {
        bin::Bytes file;
        if (!remodel(k) || !globalB(&file, &why))
        {
            stage.clear();
            return 0;
        }
        pf::logInfo("carpack: installed with \"%s\", now \"%s\": only the cars' models are made again",
                    s.stamp.convert.c_str(), convert.c_str());
        remodelled = true;
    }
    return k;
}

bool Install::globalB(bin::Bytes* out, std::string* error)
{
    bin::Bytes file;
    std::string why;
    if (!stage.readGame(GlobalB, &file, &why) || !unpacked(file, out))
    {
        *error = std::string("cannot read ") + GlobalB + (why.empty() ? "" : ": " + why);
        return false;
    }
    return true;
}

// GlobalB's car types: from its kept database, else its bytes.
bool Install::carTypes(std::vector<CarType>* out, std::string* error)
{
    if (bin::Database* db = stage.keptDatabase(GlobalB))
        if (const bin::Manager* cars = db->manager("CarTypeInfos"))
        {
            out->clear();
            for (const bin::CarEntry& car : bin::carEntries(*cars))
                out->push_back({ car.name, false });
            return true;
        }
    bin::Bytes file;
    if (!globalB(&file, error))
        return false;
    *out = carList(file);
    return true;
}

// The pack's run appended exactly its cars.
bool Install::added(const std::vector<CarType>& before, std::string* error)
{
    std::vector<CarType> after;
    if (!carTypes(&after, error))
        return false;
    const Choice& c = stack[current];
    bool right = after.size() == before.size() + c.cars.size();
    for (size_t i = 0; right && i < after.size(); ++i)
        right = i < before.size() ? after[i].name == before[i].name : c.cars.count(after[i].name) != 0;
    if (!right)
    {
        std::string names;
        for (size_t i = before.size() < after.size() ? before.size() : after.size(); i < after.size(); ++i)
            names += (names.empty() ? "" : ",") + after[i].name;
        *error = c.pack->title + "'s scripts did not add exactly its cars (" + overlay::joinCars(c.cars) +
                 ") after the " + std::to_string(before.size()) + " car types before it (added: " +
                 (names.empty() ? "none" : names) + ")";
    }
    return right;
}

bool Install::script(std::string* error)
{
    const Pack& p = pack(current);
    const Choice& c = stack[current];
    std::vector<CarType> before;
    if (!carTypes(&before, error))
        return false;
    bin::Keys own;
    bin::Keys* keys = c.keys ? c.keys : &own;
    if (options.parseOnce)
    {
        if (!m_keys)
            m_keys.reset(new bin::Keys());
        keys = stack[prefix].keys ? stack[prefix].keys : m_keys.get();
    }
    if (!c.keys)
        for (const std::string& s : p.keys)
            keys->hash(s);
    bin::end::Options run;
    run.keys = keys;
    run.copies = options.parseOnce ? &m_copies : nullptr;
    run.skip = p.skip;
    run.combobox = [&p](const std::string&, const std::vector<std::string>& choices) {
        for (const std::string& wanted : p.choices)
            for (size_t i = 0; i < choices.size(); ++i)
                if (choices[i] == wanted)
                    return int(i);
        return -1;
    };
    if (options.careerOverrides)
        run.careerPartner = [this](const std::string& car) {
            for (size_t i = 0; i <= current && i < stack.size(); ++i)
                for (const CareerAs& as : pack(i).careerAs)
                    if (as.car == car)
                        return as.as;
            return std::string();
        };
    for (const CareerAs& as : options.careerOverrides ? p.careerAs : std::vector<CareerAs>())
        if (as.copy && c.cars.count(as.car))
            run.after.push_back("copy_incareer GLOBAL\\GLOBALB.LZC GCareers Main GCarUnlocks " + as.as + " " + as.car);
    run.checkbox = [&p, &c](const std::string& description) {
        for (size_t i = 0; i < p.questions.size() && i < p.cars.size(); ++i)
            if (description == p.questions[i])
                return c.cars.count(p.cars[i]) ? 1 : 0;
        for (const std::string& q : p.declined)
            if (description == q)
                return 0;
        return -1;
    };
    run.check = [this](const std::string& what, std::string* why) { return step(what, why); };
    run.claim = [this](const std::string& key, const bin::Bytes& value, std::string* why) {
        return stage.claim(key, value, why);
    };
    const size_t runs = stack.size() - prefix;
    const float share = 0.3f / float(runs ? runs : 1);
    run.progress = [this, share, &p](float f, const std::string& text) {
        const bool loading = text.compare(0, 8, "Loading ") == 0, saving = text.compare(0, 7, "Saving ") == 0;
        const std::string file = text.substr(text.find_last_of("\\/ ") + 1);
        progress(0.15f + share * (float(current - prefix) + f),
                 loading || saving ? p.title + ": " + (loading ? "reading " : "updating ") + file + " in memory"
                                   : std::string("Running the mod's install scripts"));
    };
    std::string why;
    if (!bin::end::run(stage, p.launch, run, &why) || !added(before, &why))
    {
        *error = "The install failed: " + (stack.size() > 1 ? p.title + ": " : std::string()) + why;
        return false;
    }
    return true;
}

// The packs after the reused ones; all when one changed.
bool Install::scripts(std::string* error)
{
    current = prefix;
    while (current < stack.size())
    {
        const Timer timer;
        if (script(error))
        {
            timer.log("scripts " + stack[current].pack->name);
            ++current;
            continue;
        }
        if (!stage.priorBad || !prefix)
            return false;
        pf::logError("carpack: %s; installing every pack", error->c_str());
        error->clear();
        stage.clear();
        m_keys.reset();
        m_copies.clear();
        const size_t was = prefix;
        prefix = 0;
        current = 0;
        if (!checkMod(0, was, error))
            return false;
    }
    return true;
}

bool Install::limits(std::string* error)
{
    if (!step("limits", error))
        return false;
    bin::Bytes file;
    if (!globalB(&file, error))
        return false;
    int listed = 0;
    for (const CarType& car : carList(file))
        listed += car.stockTable;
    if (listed > options.limits.stockCars)
    {
        *error = "The car packs give " + std::to_string(listed) + " cars for the player's car table, which holds " +
                 std::to_string(options.limits.stockCars) + "; switch some cars off.";
        return false;
    }
    const int parts = partCount(file);
    const char* quantizer = parts > StockPartLimit ? " (Unlimiter raises the part quantizer)" : "";
    pf::logInfo("carpack: %d cars in the player's car table (at most %d), %d car parts%s", listed,
                options.limits.stockCars, parts, quantizer);
    return true;
}

// Writes each staged file once; lists the reused ones.
bool Install::writeFiles(std::vector<std::string>* reused, std::string* error)
{
    const Timer timer;
    uint64_t total = 0, done = 0;
    for (const Staged& f : stage.files)
        total += f.kind == Staged::Prior ? 0 : f.kind == Staged::Vinyl ? 8 * f.size : f.size;
    unsigned written = 0;
    for (Staged& f : stage.files)
    {
        if (!makeFolders(staging, f.path))
        {
            *error = "cannot make the folders of " + f.path;
            return false;
        }
        if (f.kind == Staged::Prior)
        {
            reused->push_back(f.path);
            continue;
        }
        if (!step((f.kind == Staged::Vinyl || f.kind == Staged::Geometry ? "convert " : "write ") + f.path, error))
            return false;
        progress(0.45f + 0.5f * float(double(done) / double(total ? total : 1)), "Writing the files");
        done += f.kind == Staged::Vinyl ? 8 * f.size : f.size;
        const std::string to = staging + "/" + f.path;
        bool ok = true;
        if (f.kind == Staged::Memory)
        {
            ok = writeFile(to, f.data->data(), f.data->size());
            f.sum = sum(f.data->data(), f.data->size());
            f.data.reset();
        }
        else if (f.kind == Staged::Copy)
        {
            ok = copyFile(f.source, to, &f.size);
            if (!ok)
                *error = "cannot copy " + f.source + " to " + f.path;
        }
        else if (f.kind == Staged::Geometry ? !lods(f.source, to, &f.size, error) : !vinyl(f.source, to, &f.size, error))
            return false;
        if (!ok)
        {
            if (error->empty())
                *error = "cannot write " + f.path;
            return false;
        }
        ++written;
    }
    timer.log("write the files", std::to_string(written) + " written, " + std::to_string(reused->size()) +
              " taken from the installed stack");
    return true;
}

bool Install::settings(std::string* error)
{
    std::map<std::string, std::vector<std::pair<size_t, SettingsLine>>> files;
    for (size_t i = 0; i < stack.size(); ++i)
        for (const SettingsFile& f : pack(i).settings)
            for (const SettingsLine& line : f.lines)
            {
                auto& lines = files[f.path];
                for (const auto& other : lines)
                    if (other.second.section == line.section && other.second.key == line.key &&
                        other.second.value != line.value)
                    {
                        *error = "Car packs " + pack(other.first).title + " and " + pack(i).title + " set [" +
                                 line.section + "] " + line.key + " in " + f.path + " differently.";
                        return false;
                    }
                lines.push_back({ i, line });
            }
    for (const auto& file : files)
    {
        std::vector<mods::ini::Line> lines;
        for (const auto& l : file.second)
        {
            bool seen = false;
            for (const mods::ini::Line& had : lines)
                seen = seen || (l.second.section == had.section && l.second.key == had.key);
            if (!seen)
                lines.push_back({ l.second.section.c_str(), l.second.key.c_str(), l.second.value, nullptr });
        }
        const std::string stored = stage.place(file.first);
        if (!step("write " + stored, error) || !makeFolders(staging, stored) ||
            !mods::ini::set(staging + "/" + stored, lines))
        {
            if (error->empty())
                *error = "cannot write " + stored;
            return false;
        }
        struct stat info;
        if (stat((staging + "/" + stored).c_str(), &info) != 0)
        {
            *error = "cannot write " + stored;
            return false;
        }
        Staged f;
        f.path = stored;
        f.size = uint64_t(info.st_size);
        stage.add(f);
    }
    return true;
}

// The stack record and the stock files' check record.
bool Install::records(size_t scripted, std::string* error)
{
    Side side;
    side.careers = options.careerOverrides;
    side.scripted = scripted;
    for (size_t i = 0; i < scripted; ++i)
        if (!stage.files[i].sum.empty())
            side.sums[stage.files[i].path] = stage.files[i].sum;
    side.copied = stage.copied;
    side.claims = stage.claims;
    const std::string text = formatSide(side);
    const bin::Bytes bytes(text.begin(), text.end());
    if (!step("records", error) || !writeFile(staging + "/" + overlay::StackFile, bytes) ||
        (own && !overlay::writeChecked(staging, m_stock)))
    {
        if (error->empty())
            *error = std::string("cannot write ") + overlay::StackFile;
        return false;
    }
    return true;
}

// Writes each listed or existing pack's chosen cars.
bool Install::writeStates(std::string* error)
{
    for (const modreq::CarSet& set : modreq::carSets())
    {
        overlay::Cars cars;
        bool listed = false, unlocked = false;
        for (const Choice& c : options.packs)
            if (c.pack && c.pack->name == set.name)
            {
                cars = c.cars;
                unlocked = c.unlocked;
                listed = true;
            }
        const std::string folder = overlay::modFolder(options.gameFolder, set.name);
        const std::string file = folder + overlay::CarsSuffix;
        overlay::Cars now;
        std::string why;
        bool unlockedNow = false;
        const bool existed = isFile(file);
        if ((!existed && !listed) ||
            (existed && overlay::readCars(folder, &now, &why, &unlockedNow) && now == cars && unlockedNow == unlocked))
            continue;
        bin::Bytes before;
        if (existed && !readFile(file, &before, &why))
        {
            *error = "The chosen cars could not be saved in mods/" + set.name + overlay::CarsSuffix + ".";
            return false;
        }
        m_states.push_back({ file, { existed, before } });
        if (!overlay::writeCars(folder, cars, unlocked))
        {
            m_states.pop_back();
            *error = "The chosen cars could not be saved in mods/" + set.name + overlay::CarsSuffix + ".";
            return false;
        }
    }
    return true;
}

void Install::restoreStates()
{
    for (auto it = m_states.rbegin(); it != m_states.rend(); ++it)
    {
        if (!it->second.first)
            remove(it->first.c_str());
        else if (!writeFile(it->first, it->second.second))
            pf::logError("carpack: cannot put %s back", it->first.c_str());
    }
    m_states.clear();
}

bool Install::ready(std::string* error)
{
    if (!known(error) || !otherOff(error))
        return false;
    if (stack.empty())
    {
        *error = "No car of a car pack is chosen.";
        return false;
    }
    return step("conflict", error) && checkStock(error) && checkNames(error);
}

void Install::rollback()
{
    overlay::returnReused(options.gameFolder, overlay::StackFolder);
    overlay::removeTree(staging);
    overlay::repair(options.gameFolder, overlay::StackFolder);
    restoreStates();
    if (m_madeMods)
        rmdir((options.gameFolder + "/" + overlay::ModsFolder).c_str());
}

bool Install::run(std::string* error)
{
    const Timer whole;
    const std::string game = options.gameFolder, name = overlay::StackFolder;
    if (!ready(error))
        return false;
    std::vector<std::string> order;
    for (const Choice& c : stack)
        order.push_back(c.pack->name);
    pf::logInfo("carpack: stack order %s (the installed packs in their order, then new ones)", join(order).c_str());
    prefix = reusable();
    if (prefix)
        pf::logInfo("carpack: %s %s installed in mods/%s; the install starts from there", titles(0, prefix).c_str(),
                    prefix == 1 ? "is" : "are", name.c_str());
    if (!checkMod(remodelled ? 0 : prefix, stack.size(), error))
        return false;
    if (isFolder(staging) || isFolder(overlay::oldFolder(game, name)))
        overlay::repair(game, name);
    const std::string mods = game + "/" + overlay::ModsFolder;
    if (!isFolder(mods))
    {
        if (mkdir(mods.c_str(), 0777) != 0)
        {
            *error = "Cannot make the folder " + mods + ".";
            return false;
        }
        m_madeMods = true;
    }
    bool ok = step("staging", error);
    if (ok && (overlay::removeTree(staging), mkdir(staging.c_str(), 0777) != 0))
    {
        *error = "Cannot make the folder " + staging + ".";
        ok = false;
    }
    std::vector<std::string> reused;
    ok = ok && scripts(error);
    if (ok && options.parseOnce)
    {
        const Timer timer;
        ok = stage.serialise(error);
        timer.log("serialise the game files");
    }
    ok = ok && limits(error);
    const size_t scripted = stage.files.size();
    if (ok && !remodelled)
        keepCars();
    ok = ok && writeFiles(&reused, error) && settings(error) && records(scripted, error) && step("cars", error) &&
         writeStates(error);
    if (ok)
    {
        progress(0.95f, "Finishing");
        overlay::Stamp stamp;
        stamp.name = name;
        stamp.version = std::to_string(overlay::StackRevision);
        stamp.revision = overlay::StackRevision;
        stamp.convert = modreq::carSetConversion();
#ifdef NFSU_VERSION
        stamp.port = NFSU_VERSION;
#endif
        for (const Choice& c : stack)
        {
            overlay::StampPack p;
            p.name = c.pack->name;
            p.version = c.pack->version;
            p.revision = modreq::carSetRevision(c.pack->name);
            p.zip = c.zip.empty() ? "-" : c.zip;
            p.cars = c.cars;
            stamp.packs.push_back(p);
        }
        for (const Staged& f : stage.files)
            stamp.files.push_back({ f.path, f.size });
        bin::Bytes list;
        for (const std::string& path : reused)
        {
            list.insert(list.end(), path.begin(), path.end());
            list.push_back('\n');
        }
        ok = step("stamp", error);
        if (ok && !reused.empty() && !writeFile(staging + "/" + overlay::ReuseFile, list))
        {
            *error = std::string("Cannot write ") + overlay::ReuseFile + ".";
            ok = false;
        }
        if (ok && !overlay::writeStamp(staging, stamp))
        {
            *error = std::string("Cannot write ") + overlay::StampFile + ".";
            ok = false;
        }
    }
    const Timer swap;
    std::string why;
    if (ok && !reused.empty())
    {
        ok = step("reuse", error);
        if (ok && !overlay::takeReused(game, name))
        {
            *error = "The installed files could not be moved into the new install.";
            ok = false;
        }
    }
    ok = ok && step("swap", error);
    if (ok && !overlay::swapIn(game, name, &why))
    {
        *error = "The install could not be swapped in: " + why;
        ok = false;
    }
    if (!ok)
    {
        if (error->empty())
            *error = "The install failed.";
        rollback();
        return false;
    }
    remove((live + "/" + overlay::SwitchFile).c_str());
    swap.log("swap", std::to_string(reused.size()) + " files moved from the installed stack");
    for (const modreq::CarSet& set : modreq::carSets())
        for (const char* suffix : { "", overlay::StagingSuffix, overlay::OldSuffix })
        {
            const std::string old = overlay::modFolder(game, set.name) + suffix;
            if (isFolder(old) && overlay::replacedFolder(set.name))
                pf::logInfo("carpack: %s, the pack's own folder from before mods/%s, %s", old.c_str(), name.c_str(),
                            overlay::removeTree(old) ? "was deleted" : "could not be deleted");
        }
    overlay::start(game);
    progress(1.0f, "Installed");
    whole.log("install", prefix ? std::to_string(prefix) + " packs taken from the installed stack" : "every pack run");
    return true;
}

}

std::string storedCase(const std::string& folder, const std::string& relative)
{
    std::string out, at = folder;
    size_t start = 0;
    bool found = true;
    while (start <= relative.size())
    {
        size_t end = relative.find('/', start);
        if (end == std::string::npos)
            end = relative.size();
        std::string part = relative.substr(start, end - start);
        if (found)
        {
            found = false;
            if (DIR* dir = opendir(at.c_str()))
            {
                std::string match;
                while (dirent* e = readdir(dir))
                {
                    if (part == e->d_name)
                    {
                        match = part;
                        break;
                    }
                    if (match.empty() && lower(part) == lower(e->d_name))
                        match = e->d_name;
                }
                closedir(dir);
                if (!match.empty())
                {
                    part = match;
                    found = true;
                }
            }
            at += "/" + part;
        }
        out += (out.empty() ? "" : "/") + part;
        start = end + 1;
    }
    return out;
}

bool GameFolder::exists(const std::string& path)
{
    return isFile(m_folder + "/" + stored(path));
}

bool GameFolder::read(const std::string& path, bin::Bytes* out, std::string* error)
{
    return readFile(m_folder + "/" + stored(path), out, error);
}

std::string GameFolder::stored(const std::string& path)
{
    return storedCase(m_folder, path);
}

bool install(const Options& options, std::string* error)
{
    error->clear();
    Install job(options);
    const bool ok = job.run(error);
    if (ok)
        pf::logInfo("carpack: %s installed in mods/%s (%u files)", job.titles().c_str(), overlay::StackFolder,
                    unsigned(job.stage.files.size()));
    else
        pf::logError("carpack: the install failed: %s", error->c_str());
    return ok;
}

bool ready(const Options& options, std::string* error)
{
    error->clear();
    Install job(options);
    return job.ready(error);
}

bool update(const Options& options, std::string* error)
{
    error->clear();
    Install job(options);
    if (!job.known(error))
        return false;
    if (!job.stack.empty() && !job.installedAlready())
        return install(options, error);
    const std::string mods = options.gameFolder + "/" + overlay::ModsFolder;
    const bool made = mkdir(mods.c_str(), 0777) == 0;
    if ((!job.stack.empty() && !job.otherOff(error)) || (options.fault && !options.fault("cars", error)) ||
        !job.writeStates(error))
    {
        job.restoreStates();
        if (made)
            rmdir(mods.c_str());
        if (error->empty())
            *error = "The chosen cars could not be saved.";
        pf::logError("carpack: %s", error->c_str());
        return false;
    }
    overlay::start(options.gameFolder);
    if (options.progress)
        options.progress(1.0f, "Saved");
    return true;
}

}}

#ifdef NFSU_MOD_DOWNLOAD
namespace ug2 { namespace carpack {

namespace
{

// The Mods tab's stack; missing: a chosen pack's absent kept folder.
Options stackOf(const std::string& gameFolder, const mods::Values& values, std::string* missing)
{
    Options o;
    o.gameFolder = gameFolder;
    for (const PackMod* mod : packs())
    {
        const bool named = isFile(overlay::modFolder(gameFolder, mod->pack().name) + overlay::CarsSuffix);
        Choice c;
        c.pack = &mod->pack();
        c.cars = mod->chosen(gameFolder, values);
        c.modRoot = gameFolder + "/" + mod->download.unpackTo;
        c.zip = mod->download.archives.empty() ? "-" : mod->download.archives[0].sha256;
        c.unlocked = mod->unlocked(gameFolder, values);
        if (missing && missing->empty() && !c.cars.empty() && !mod->data(gameFolder))
            *missing = mod->download.unpackTo;
        if (named || !c.cars.empty() || c.unlocked)
            o.packs.push_back(c);
    }
    return o;
}

}

bool PackMod::ready(const std::string& gameFolder, const mods::Values& values, std::string* error) const
{
    return carpack::ready(stackOf(gameFolder, values, nullptr), error);
}

bool PackMod::build(const std::string& gameFolder, const mods::Values& values, const mods::Report& progress,
                    const std::atomic<bool>& abort, std::string* error) const
{
    std::string missing;
    Options o = stackOf(gameFolder, values, &missing);
    o.progress = progress;
    o.abort = &abort;
    o.removeDamaged = true;
    o.recordChecks = true;
    if (buildBytes(gameFolder, values) && !missing.empty())
    {
        *error = "The pack's files in " + missing + " are missing; switch a car on again to download them.";
        return false;
    }
    if (update(o, error))
        return true;
    std::string after;
    stackOf(gameFolder, values, &after);
    if (!after.empty())
        *error += " The pack's files are downloaded again when a car is switched on.";
    return false;
}

}}
#endif
