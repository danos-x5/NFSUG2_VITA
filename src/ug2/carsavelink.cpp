// carsave joined to the game; see carsavelink.h.

#include "carsavelink.h"
#include "carsave.h"

#include <lib/file.h>
#include <platform/log.h>
#include <recomp.h>

#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ug2
{

void sub_516500(win32::WinApplication* app, x86::CPU& cpu);

namespace carsavelink {

namespace
{

using x86::reg32;
using namespace carsave;

const reg32 Profile = 0x83A9E0, ProfileNameBytes = 32;
const reg32 CarDb = 0x83AD90;
const reg32 Driven = 0x85AD40 + 0x8740;
const reg32 CarTypeInfos = 0x8A1CCC, CarTypeInfoSize = 0x890, CarTypeHash = 0xD0;
const reg32 GameCarTypes = 46;
const char* const ProfileFolder = "C:\\save\\NFS Underground 2\\";

std::string profileName()
{
    std::string name;
    for (reg32 i = 0; i < ProfileNameBytes; ++i)
    {
        const char c = char(rc::ld8(Profile + i));
        if (!c)
            break;
        name += c;
    }
    return name;
}

void readBytes(reg32 from, std::vector<uint8_t>& to)
{
    for (size_t i = 0; i < to.size(); ++i)
        to[i] = rc::ld8(from + reg32(i));
}

void writeRecords(reg32 base, const std::vector<uint8_t>& from, uint32_t stride)
{
    for (size_t r = 0; r < from.size(); r += stride)
        for (size_t i = r + 4; i < r + stride; ++i)
            rc::st8(base + reg32(i), from[i]);
}

Tables readTables()
{
    Tables t;
    readBytes(CarDb, t.stock);
    t.stockCount = rc::ld32(CarDb + StockCountOffset);
    readBytes(CarDb + TunedOffset, t.tuned);
    readBytes(CarDb + CareerOffset, t.career);
    t.driven = rc::ld32(Driven);
    return t;
}

void writeTables(const Tables& t)
{
    writeRecords(CarDb, t.stock, StockStride);
    rc::st32(CarDb + StockCountOffset, t.stockCount);
    writeRecords(CarDb + TunedOffset, t.tuned, TunedStride);
    writeRecords(CarDb + CareerOffset, t.career, CareerStride);
    rc::st32(Driven, t.driven);
}

// DefaultStockCars' table, built in guest stack space.
bool defaultTables(win32::WinApplication* app, x86::CPU& cpu, Tables* out)
{
    const x86::CPU saved = cpu;
    const reg32 scratch = (cpu.esp - 0x800) & ~reg32(15);
    cpu.esp = scratch - 4;
    rc::st32(cpu.esp, 0);
    cpu.esp -= 4;
    cpu.ecx = scratch;
    sub_516500(app, cpu);
    const bool ok = !cpu.terminate;
    if (ok)
    {
        readBytes(scratch, out->stock);
        out->stockCount = rc::ld32(scratch + StockCountOffset);
    }
    cpu = saved;
    cpu.terminate = !ok;
    return ok;
}

std::vector<CarType> carTypes()
{
    std::vector<CarType> types;
    const reg32 table = rc::ld32(CarTypeInfos);
    const reg32 count = table ? (rc::ld32(table - 0xC) - 8) / CarTypeInfoSize : 0;
    for (reg32 i = 0; i < count; ++i)
    {
        const reg32 info = table + i * CarTypeInfoSize;
        std::string name;
        for (reg32 a = info; name.size() < 64 && rc::ld8(a); ++a)
            name += char(rc::ld8(a));
        types.push_back(CarType{ name, rc::ld32(info + CarTypeHash) });
    }
    return types;
}

// The profile file's size, time and checksums; 0 if unreadable.
uint64_t profileStamp(const std::string& guestPath)
{
    struct stat status;
    const std::string host = win32::File::hostPath(guestPath.c_str());
    if (stat(host.c_str(), &status) != 0)
        return 0;
    uint8_t header[28] = {};
    if (FILE* f = fopen(host.c_str(), "rb"))
    {
        if (fread(header, 1, sizeof(header), f) != sizeof(header))
            memset(header, 0, sizeof(header));
        fclose(f);
    }
    uint64_t hash = 14695981039346656037ull;
    auto mix = [&hash](const void* data, size_t size)
    {
        for (size_t i = 0; i < size; ++i)
            hash = (hash ^ static_cast<const uint8_t*>(data)[i]) * 1099511628211ull;
    };
    const int64_t values[2] = { int64_t(status.st_size), int64_t(status.st_mtime) };
    mix(values, sizeof(values));
    mix(header + 16, 12);
    return hash ? hash : 1;
}

// False when the file exists but does not parse.
bool readSide(const std::string& path, std::vector<Parked>* side)
{
    side->clear();
    struct stat status;
    if (stat(win32::File::hostPath(path.c_str()).c_str(), &status) != 0)
        return true;
    win32::File file(path.c_str(), win32::GENERIC_READ, 0, win32::OPEN_EXISTING);
    if (!file)
        return false;
    std::string text(file.size(), '\0');
    reg32 length = 0;
    if (!text.empty())
        file.read(&text[0], reg32(text.size()), &length);
    text.resize(length);
    return parse(text, side);
}

bool writeSide(const std::string& path, const std::vector<Parked>& side)
{
    if (side.empty())
        return win32::File::remove(path.c_str()) != 0;
    const std::string text = serialize(side);
    {
        win32::File file(path.c_str(), win32::GENERIC_WRITE, 0, win32::CREATE_ALWAYS);
        reg32 written = 0;
        if (!file || file.write(text.data(), reg32(text.size()), &written) == 0 || written != text.size()
            || !file.flush())
            return false;
    }
    struct stat status;
    return stat(win32::File::hostPath(path.c_str()).c_str(), &status) == 0 && size_t(status.st_size) == text.size();
}

}

void afterProfileLoad(win32::WinApplication* app, x86::CPU& cpu)
{
    const std::string name = profileName();
    if (name.empty())
        return;
    const std::string folder = ProfileFolder + name + "\\";
    const std::string sidePath = folder + name + Extension;

    std::vector<Parked> side;
    if (!readSide(sidePath, &side))
    {
        pf::logError("cars: %s%s is not a parked-cars file: the profile's cars are left as loaded, the file as it is",
                     name.c_str(), Extension);
        return;
    }
    Tables defaults;
    if (!defaultTables(app, cpu, &defaults))
        return;
    Tables tables = readTables();
    const Outcome out = apply(tables, defaults, carTypes(), GameCarTypes, side, profileStamp(folder + name));
    if (out.sideChanged && !writeSide(sidePath, side))
    {
        pf::logError("cars: %s%s could not be written: the profile's cars are left as loaded", name.c_str(), Extension);
        return;
    }
    if (out.tablesChanged)
        writeTables(tables);
    for (const std::string& note : out.notes)
        pf::logInfo("cars: profile %s: %s", name.c_str(), note.c_str());
    if (out.sideChanged && side.empty())
        pf::logInfo("cars: profile %s: no car kept aside, %s%s deleted", name.c_str(), name.c_str(), Extension);
    else if (out.sideChanged)
        pf::logInfo("cars: profile %s: %u car%s kept in %s%s", name.c_str(), unsigned(side.size()),
                    side.size() == 1 ? "" : "s", name.c_str(), Extension);
}

}}
