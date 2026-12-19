#include "unzip.h"
#include <zlib.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace ug2 { namespace update {

namespace
{

const uint32_t EndSignature = 0x06054b50, CentralSignature = 0x02014b50, LocalSignature = 0x04034b50;
const size_t MaxEntries = 4096, MaxCentralBytes = 1024 * 1024;

uint32_t le16(const uint8_t* p)
{
    return uint32_t(p[0]) | uint32_t(p[1]) << 8;
}

uint32_t le32(const uint8_t* p)
{
    return le16(p) | le16(p + 2) << 16;
}

bool readAt(FILE* f, uint64_t offset, void* out, size_t size)
{
    return fseek(f, long(offset), SEEK_SET) == 0 && fread(out, 1, size, f) == size;
}

bool fail(std::string* error, const std::string& text)
{
    *error = text;
    return false;
}

void makeDirs(const std::string& path)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1))
        mkdir(path.substr(0, at).c_str(), 0777);
    mkdir(path.c_str(), 0777);
}

bool extractOne(FILE* in, uint64_t dataStart, const ZipEntry& e, FILE* out, const std::atomic<bool>& abort,
                std::atomic<uint64_t>& done)
{
    std::vector<uint8_t> packed(64 * 1024), plain(64 * 1024);
    if (fseek(in, long(dataStart), SEEK_SET) != 0)
        return false;
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (e.method == 8 && inflateInit2(&z, -MAX_WBITS) != Z_OK)
        return false;
    uLong crc = crc32(0, Z_NULL, 0);
    uint64_t left = e.packed, written = 0;
    int status = Z_OK;
    bool ok = true;
    while (ok && left && !abort.load())
    {
        const size_t n = fread(packed.data(), 1, size_t(left < packed.size() ? left : packed.size()), in);
        ok = n > 0;
        left -= n;
        if (e.method == 0)
        {
            ok = ok && fwrite(packed.data(), 1, n, out) == n;
            crc = crc32(crc, packed.data(), uInt(n));
            written += n;
            done.store(done.load() + n);
            continue;
        }
        z.next_in = packed.data();
        z.avail_in = uInt(n);
        do
        {
            z.next_out = plain.data();
            z.avail_out = uInt(plain.size());
            status = inflate(&z, Z_NO_FLUSH);
            const size_t got = plain.size() - z.avail_out;
            ok = (status == Z_OK || status == Z_STREAM_END) && written + got <= e.size &&
                 fwrite(plain.data(), 1, got, out) == got;
            crc = crc32(crc, plain.data(), uInt(got));
            written += got;
            done.store(done.load() + got);
        } while (ok && status != Z_STREAM_END && (z.avail_in || !z.avail_out));
    }
    if (e.method == 8)
    {
        ok = ok && status == Z_STREAM_END;
        inflateEnd(&z);
    }
    return ok && !abort.load() && written == e.size && crc == e.crc;
}

}

bool safeName(const std::string& name)
{
    if (name.empty() || name.size() > 255 || name[0] == '/' || name.find_first_of(std::string(":\\\0", 3)) != std::string::npos)
        return false;
    size_t start = 0;
    while (start <= name.size())
    {
        size_t end = name.find('/', start);
        if (end == std::string::npos)
            end = name.size();
        const std::string part = name.substr(start, end - start);
        if (part == "." || part == ".." || (part.empty() && end != name.size()))
            return false;
        start = end + 1;
    }
    return true;
}

bool listZip(const std::string& path, uint64_t maxTotal, std::vector<ZipEntry>* entries, std::string* error)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return fail(error, "cannot open " + path);
    std::vector<uint8_t> tail;
    bool ok = fseek(f, 0, SEEK_END) == 0;
    const long fileSize = ok ? ftell(f) : -1;
    const size_t tailSize = size_t(fileSize < 22 + 65535 ? (fileSize < 0 ? 0 : fileSize) : 22 + 65535);
    tail.resize(tailSize);
    ok = ok && tailSize >= 22 && readAt(f, uint64_t(fileSize) - tailSize, tail.data(), tailSize);
    long end = -1;
    for (long i = long(tailSize) - 22; ok && i >= 0; --i)
        if (le32(&tail[size_t(i)]) == EndSignature)
        {
            end = i;
            break;
        }
    if (end < 0)
    {
        fclose(f);
        return fail(error, "the VPK is not a zip");
    }
    const uint8_t* e = &tail[size_t(end)];
    const uint32_t count = le16(e + 10), centralSize = le32(e + 12), centralOffset = le32(e + 16);
    const uint64_t endOffset = uint64_t(fileSize) - tailSize + uint64_t(end);
    if (le16(e + 4) || le16(e + 6) || le16(e + 8) != count || !count || count > MaxEntries ||
        centralSize > MaxCentralBytes || uint64_t(centralOffset) + centralSize > endOffset)
    {
        fclose(f);
        return fail(error, "the VPK's zip directory is not supported");
    }
    std::vector<uint8_t> central(centralSize);
    ok = readAt(f, centralOffset, central.data(), centralSize);
    fclose(f);
    if (!ok)
        return fail(error, "cannot read the VPK's zip directory");
    entries->clear();
    uint64_t total = 0;
    size_t at = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (at + 46 > central.size() || le32(&central[at]) != CentralSignature)
            return fail(error, "damaged zip directory");
        const uint8_t* c = &central[at];
        const size_t nameLength = le16(c + 28), extra = le16(c + 30), comment = le16(c + 32);
        if (at + 46 + nameLength + extra + comment > central.size())
            return fail(error, "damaged zip directory");
        ZipEntry entry;
        entry.name.assign(reinterpret_cast<const char*>(c + 46), nameLength);
        entry.method = uint16_t(le16(c + 10));
        entry.crc = le32(c + 16);
        entry.packed = le32(c + 20);
        entry.size = le32(c + 24);
        entry.offset = le32(c + 42);
        if ((le16(c + 8) & 1) || (entry.method != 0 && entry.method != 8) ||
            (entry.method == 0 && entry.packed != entry.size) || entry.packed == 0xffffffffu ||
            entry.size == 0xffffffffu || entry.offset >= centralOffset)
            return fail(error, "unsupported zip entry " + entry.name.substr(0, 60));
        if (!safeName(entry.name))
            return fail(error, "unsafe name in the VPK: " + entry.name.substr(0, 60));
        total += entry.size;
        if (total > maxTotal)
            return fail(error, "the VPK unpacks to more than the limit");
        entries->push_back(entry);
        at += 46 + nameLength + extra + comment;
    }
    return true;
}

bool unzip(const std::string& path, const std::vector<ZipEntry>& entries, const std::string& dir,
           const std::atomic<bool>& abort, std::atomic<uint64_t>& done, std::string* error)
{
    FILE* in = fopen(path.c_str(), "rb");
    if (!in)
        return fail(error, "cannot open " + path);
    makeDirs(dir);
    bool ok = true;
    for (const ZipEntry& e : entries)
    {
        const std::string out = dir + "/" + e.name;
        if (e.name.back() == '/')
        {
            makeDirs(out.substr(0, out.size() - 1));
            continue;
        }
        uint8_t local[30];
        ok = readAt(in, e.offset, local, sizeof(local)) && le32(local) == LocalSignature;
        const uint64_t dataStart = e.offset + 30 + le16(local + 26) + le16(local + 28);
        makeDirs(out.substr(0, out.rfind('/')));
        FILE* f = ok ? fopen(out.c_str(), "wb") : nullptr;
        ok = f && extractOne(in, dataStart, e, f, abort, done);
        if (f && fclose(f) != 0)
            ok = false;
        if (!ok)
        {
            *error = abort.load() ? "cancelled" : "unpacking " + e.name + " failed";
            break;
        }
    }
    fclose(in);
    return ok;
}

}}
