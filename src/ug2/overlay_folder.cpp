// Mod folders: stamp parsing, status checks, the staging swap and its repair.

#include "overlay_folder.h"
#include "../mods/setting.h"

#define MINI_CASE_SENSITIVE
#include "mini/ini.h"
#include <platform/log.h>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <set>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __vita__
#include <psp2/io/stat.h>
#endif

namespace ug2 { namespace overlay {

namespace
{

bool exists(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0;
}

bool isFolder(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool endsWith(const std::string& text, const char* suffix)
{
    const size_t n = strlen(suffix);
    return text.size() > n && strcasecmp(text.c_str() + text.size() - n, suffix) == 0;
}

std::string lower(std::string text)
{
    for (char& c : text)
        c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return text;
}

bool readAll(const std::string& file, std::string* text)
{
    FILE* in = fopen(file.c_str(), "rb");
    if (!in)
        return false;
    char block[16384];
    text->clear();
    for (size_t n; (n = fread(block, 1, sizeof(block), in)) > 0;)
        text->append(block, n);
    const bool ok = !ferror(in);
    fclose(in);
    return ok;
}

bool writeAll(const std::string& file, const std::string& text)
{
    const std::string part = file + ".tmp";
    FILE* out = fopen(part.c_str(), "wb");
    if (!out)
        return false;
    const bool written = fwrite(text.data(), 1, text.size(), out) == text.size();
    if (fclose(out) != 0 || !written)
    {
        remove(part.c_str());
        return false;
    }
    remove(file.c_str());
    if (rename(part.c_str(), file.c_str()) != 0)
    {
        remove(part.c_str());
        return false;
    }
    return true;
}

bool validPath(const std::string& path)
{
    if (path.empty() || path[0] == '/' || path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
        return false;
    size_t start = 0;
    for (;;)
    {
        const size_t slash = path.find('/', start);
        const std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part.empty() || part == "." || part == "..")
            return false;
        if (slash == std::string::npos)
            return true;
        start = slash + 1;
    }
}

bool parseSize(const std::string& text, uint64_t* out)
{
    if (text.empty() || text.size() > 19)
        return false;
    uint64_t value = 0;
    for (char c : text)
    {
        if (c < '0' || c > '9')
            return false;
        value = value * 10 + uint64_t(c - '0');
    }
    *out = value;
    return true;
}

bool validZip(const std::string& zip)
{
    if (zip == "-")
        return true;
    if (zip.size() != 64)
        return false;
    for (char c : zip)
    {
        if (!isxdigit(static_cast<unsigned char>(c)))
            return false;
    }
    return true;
}

const char* const CarsKey = "Cars = ";
const char* const UnlockedLine = "InitiallyUnlocked = 1\n";

std::string upper(std::string text)
{
    for (char& c : text)
        c = c >= 'a' && c <= 'z' ? char(c - 32) : c;
    return text;
}

std::string nameOf(const std::string& folder)
{
    return folder.substr(folder.rfind('/') + 1);
}

bool isStack(const std::string& folder)
{
    return nameOf(folder) == StackFolder;
}

std::string formatCars(const Cars& cars, bool unlocked)
{
    return "[" + std::string(SwitchSection) + "]\n" + CarsKey + joinCars(cars) + "\n" + (unlocked ? UnlockedLine : "");
}

bool validCars(const Cars& cars)
{
    for (const std::string& car : cars)
    {
        if (car.empty() || car == "none")
            return false;
        for (char c : car)
            if (!isupper(static_cast<unsigned char>(c)) && !isdigit(static_cast<unsigned char>(c)) && c != '_')
                return false;
    }
    return true;
}

bool validName(const std::string& name)
{
    for (char c : name)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '_')
            return false;
    return !name.empty();
}

// A comma list of cars; false when empty, "none" or damaged.
bool parseCars(const std::string& text, Cars* out)
{
    Cars cars;
    for (size_t at = 0; at <= text.size();)
    {
        const size_t comma = std::min(text.find(',', at), text.size());
        if (!cars.insert(text.substr(at, comma - at)).second)
            return false;
        at = comma + 1;
    }
    *out = cars;
    return validCars(cars) && joinCars(cars) == text;
}

// A damaged file's start, printable.
std::string shown(const std::string& text)
{
    std::string out;
    for (char c : text.substr(0, 60))
        out += c >= ' ' && c < 127 ? c : '.';
    return out;
}

// Why the stamp is outdated; empty when current.
std::string outdatedWhy(const Stamp& stamp)
{
    if (stamp.revision != StackRevision)
        return "installed by another installer revision (" + std::to_string(stamp.revision) + ", this build's is " +
               std::to_string(StackRevision) + ")";
    if (stamp.convert != modreq::carSetConversion())
        return "installed with another file conversion (\"" + stamp.convert + "\", this build's is \"" +
               modreq::carSetConversion() + "\")";
    if (stamp.packs.empty())
        return "the install lists no car pack";
    for (const StampPack& pack : stamp.packs)
    {
        const int revision = modreq::carSetRevision(pack.name);
        if (!revision)
            return pack.name + " is not a car pack of this build";
        if (pack.revision != revision)
            return pack.name + " was installed by another installer revision (" + std::to_string(pack.revision) +
                   ", this build's is " + std::to_string(revision) + ")";
    }
    return std::string();
}

// Each pack's chosen cars are its stamped ones, some chosen.
bool packsOn(const std::string& folder, const Stamp& stamp, std::string* why, bool* bad)
{
    const std::string mods = folder.substr(0, folder.rfind('/'));
    std::string damaged, differ, text;
    bool any = false;
    for (const modreq::CarSet& set : modreq::carSets())
    {
        const std::string base = mods + "/" + set.name;
        const Cars stamped = packCars(stamp, set.name);
        if (stamped.empty() && !exists(base + CarsSuffix))
            continue;
        Cars chosen;
        std::string fault;
        if (!readCars(base, &chosen, &fault))
        {
            damaged = damaged.empty() ? fault : damaged;
            continue;
        }
        any = any || !chosen.empty();
        if (chosen != stamped && differ.empty())
            differ = "the chosen cars of " + set.name + " (" + joinCars(chosen) + ") are not the installed ones (" +
                     joinCars(stamped) + ")";
    }
    bool wrong = !damaged.empty();
    text = wrong ? damaged : any ? std::string() : "no car is chosen (" + mods + "/<pack>" + CarsSuffix + ")";
    const std::string old = outdatedWhy(stamp);
    if ((wrong || any) && !old.empty())
    {
        text = old + "; Save with a car on rebuilds it" + (text.empty() ? "" : "; " + text);
        wrong = true;
    }
    else if (!wrong && any && !differ.empty())
    {
        text = differ;
        wrong = true;
    }
    if (why)
        *why = text;
    if (bad)
        *bad = wrong;
    return text.empty();
}

bool fail(std::string* error, int line, const std::string& why)
{
    if (error)
        *error = "line " + std::to_string(line) + ": " + why;
    return false;
}

}

bool playerFolder(const std::string& name)
{
    return strcasecmp(name.c_str(), DownloadsFolder) == 0;
}

std::string modFolder(const std::string& gameFolder, const std::string& name)
{
    return gameFolder + "/" + ModsFolder + "/" + name;
}

std::string stagingFolder(const std::string& gameFolder, const std::string& name)
{
    return modFolder(gameFolder, name) + StagingSuffix;
}

std::string oldFolder(const std::string& gameFolder, const std::string& name)
{
    return modFolder(gameFolder, name) + OldSuffix;
}

bool parseStamp(const std::string& text, Stamp* out, std::string* error)
{
    Stamp stamp;
    std::set<std::string> seen;
    int number = 0, used = 0;
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        ++number;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        ++used;
        const size_t space = line.find(' ');
        const std::string word = line.substr(0, space);
        const std::string rest = space == std::string::npos ? std::string() : line.substr(space + 1);
        const size_t last = rest.rfind(' ');
        if (used == 1)
        {
            if (word != "mod" || last == std::string::npos || last == 0 || last + 1 == rest.size())
                return fail(error, number, "expected \"mod <name> <version>\"");
            stamp.name = rest.substr(0, last);
            stamp.version = rest.substr(last + 1);
        }
        else if (used == 2)
        {
            if (word != "zip" || !validZip(rest))
                return fail(error, number, "expected \"zip <sha256 or ->\"");
            stamp.zip = rest;
        }
        else if (used == 3 && word == "revision")
        {
            uint64_t revision = 0;
            if (!parseSize(rest, &revision) || revision == 0 || revision > 999999)
                return fail(error, number, "expected \"revision <number>\"");
            stamp.revision = int(revision);
        }
        else if (word == "convert" && stamp.files.empty() && stamp.packs.empty() && stamp.convert.empty())
        {
            if (rest.empty())
                return fail(error, number, "expected \"convert <conversion>\"");
            stamp.convert = rest;
        }
        else if (word == "port" && stamp.files.empty() && stamp.packs.empty() && stamp.port.empty())
        {
            if (rest.empty() || rest.find(' ') != std::string::npos)
                return fail(error, number, "expected \"port <version>\"");
            stamp.port = rest;
        }
        else if (word == "pack" && stamp.files.empty())
        {
            StampPack pack;
            std::vector<std::string> parts;
            for (size_t at = 0; at <= rest.size();)
            {
                const size_t gap = std::min(rest.find(' ', at), rest.size());
                parts.push_back(rest.substr(at, gap - at));
                at = gap + 1;
            }
            uint64_t revision = 0;
            if (parts.size() != 5 || !validName(parts[0]) || parts[1].empty() || !parseSize(parts[2], &revision) ||
                revision == 0 || revision > 999999 || !validZip(parts[3]) || !parseCars(parts[4], &pack.cars))
                return fail(error, number, "expected \"pack <name> <version> <revision> <zip> <cars>\"");
            for (const StampPack& other : stamp.packs)
                if (other.name == parts[0])
                    return fail(error, number, "pack " + parts[0] + " is listed twice");
            pack.name = parts[0];
            pack.version = parts[1];
            pack.revision = int(revision);
            pack.zip = parts[3];
            stamp.packs.push_back(pack);
        }
        else
        {
            StampEntry entry;
            if (word != "file" || last == std::string::npos || !parseSize(rest.substr(last + 1), &entry.size))
                return fail(error, number, "expected \"file <path> <size>\"");
            entry.path = rest.substr(0, last);
            if (!validPath(entry.path))
                return fail(error, number, "bad path \"" + entry.path + "\"");
            if (!seen.insert(lower(entry.path)).second)
                return fail(error, number, "\"" + entry.path + "\" is listed twice");
            stamp.files.push_back(entry);
        }
    }
    if (used < 2)
        return fail(error, number, used ? "no zip line" : "empty");
    *out = stamp;
    return true;
}

std::string formatStamp(const Stamp& stamp)
{
    std::string text = "mod " + stamp.name + " " + stamp.version + "\nzip " + stamp.zip + "\n";
    if (stamp.revision)
        text += "revision " + std::to_string(stamp.revision) + "\n";
    if (!stamp.convert.empty())
        text += "convert " + stamp.convert + "\n";
    if (!stamp.port.empty())
        text += "port " + stamp.port + "\n";
    for (const StampPack& pack : stamp.packs)
        text += "pack " + pack.name + " " + pack.version + " " + std::to_string(pack.revision) + " " + pack.zip + " " +
                joinCars(pack.cars) + "\n";
    for (const StampEntry& entry : stamp.files)
        text += "file " + entry.path + " " + std::to_string(entry.size) + "\n";
    return text;
}

bool readStamp(const std::string& folder, Stamp* out, std::string* error)
{
    std::string text;
    if (!readAll(folder + "/" + StampFile, &text))
    {
        if (error)
            *error = std::string("no ") + StampFile;
        return false;
    }
    return parseStamp(text, out, error);
}

bool writeStamp(const std::string& folder, const Stamp& stamp)
{
    if (writeAll(folder + "/" + StampFile, formatStamp(stamp)))
        return true;
    pf::logError("overlay: cannot write %s/%s", folder.c_str(), StampFile);
    return false;
}

bool portFile(const std::string& path)
{
    for (const char* name : { SwitchFile, StampFile, ReuseFile, CheckedFile, StackFile })
        if (strcasecmp(path.c_str(), name) == 0)
            return true;
    return false;
}

bool fileTime(const std::string& path, uint64_t* size, int64_t* seconds, int64_t* nanoseconds)
{
#ifdef __vita__
    SceIoStat info;
    if (sceIoGetstat(path.c_str(), &info) < 0 || !SCE_S_ISREG(info.st_mode))
        return false;
    const SceDateTime& t = info.st_mtime;
    *size = uint64_t(info.st_size);
    *seconds = ((((int64_t(t.year) * 12 + t.month) * 31 + t.day) * 24 + t.hour) * 60 + t.minute) * 60 + t.second;
    *nanoseconds = int64_t(t.microsecond) * 1000;
#else
    struct stat info;
    if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode))
        return false;
    *size = uint64_t(info.st_size);
    *seconds = int64_t(info.st_mtime);
#ifdef __APPLE__
    *nanoseconds = int64_t(info.st_mtimespec.tv_nsec);
#else
    *nanoseconds = int64_t(info.st_mtim.tv_nsec);
#endif
#endif
    return true;
}

std::vector<Checked> readChecked(const std::string& folder)
{
    std::string text;
    std::vector<Checked> out;
    if (!readAll(folder + "/" + CheckedFile, &text) || text.compare(0, 10, "checked 1\n") != 0)
        return out;
    for (size_t at = 10; at < text.size();)
    {
        const size_t end = text.find('\n', at);
        if (end == std::string::npos)
            return std::vector<Checked>();
        Checked c;
        char sha[65] = {};
        unsigned long long size = 0;
        long long seconds = 0, nanoseconds = 0;
        int used = 0;
        const std::string line = text.substr(at, end - at);
        if (sscanf(line.c_str(), "%llu %lld %lld %64s %n", &size, &seconds, &nanoseconds, sha, &used) != 4 ||
            used <= 0 || size_t(used) >= line.size() || strlen(sha) != 64)
            return std::vector<Checked>();
        c.size = size;
        c.seconds = seconds;
        c.nanoseconds = nanoseconds;
        c.sha256 = sha;
        c.path = line.substr(size_t(used));
        out.push_back(c);
        at = end + 1;
    }
    return out;
}

bool writeChecked(const std::string& folder, const std::vector<Checked>& files)
{
    std::string text = "checked 1\n";
    for (const Checked& c : files)
        text += std::to_string(c.size) + " " + std::to_string(c.seconds) + " " + std::to_string(c.nanoseconds) + " " +
                c.sha256 + " " + c.path + "\n";
    return writeAll(folder + "/" + CheckedFile, text);
}

bool stillChecked(const std::vector<Checked>& record, const std::string& folder, const std::string& path,
                  uint64_t size, const std::string& sha256)
{
    uint64_t now = 0;
    int64_t seconds = 0, nanoseconds = 0;
    if (!fileTime(folder + "/" + path, &now, &seconds, &nanoseconds) || now != size)
        return false;
    for (const Checked& c : record)
        if (c.path == path)
            return c.size == size && c.sha256 == sha256 && c.seconds == seconds && c.nanoseconds == nanoseconds;
    return false;
}

bool verify(const std::string& folder, const Stamp& stamp, std::string* error)
{
    for (const StampEntry& entry : stamp.files)
    {
        if (portFile(entry.path))
            continue;
        struct stat info;
        if (stat((folder + "/" + entry.path).c_str(), &info) != 0 || !S_ISREG(info.st_mode))
        {
            if (error)
                *error = entry.path + " is missing";
            return false;
        }
        if (uint64_t(info.st_size) != entry.size)
        {
            if (error)
                *error = entry.path + " is " + std::to_string(uint64_t(info.st_size)) + " bytes, the stamp says " +
                         std::to_string(entry.size);
            return false;
        }
    }
    return true;
}

bool switchOn(const std::string& folder)
{
    mINI::INIStructure ini;
    return mINI::INIFile(folder + "/" + SwitchFile).read(ini) && ini.has(SwitchSection) &&
           ini.get(SwitchSection).has(SwitchKey) && ini.get(SwitchSection).get(SwitchKey) == "1";
}

bool on(const std::string& folder)
{
    if (playerFolder(nameOf(folder)) || replacedFolder(nameOf(folder)))
        return false;
    const bool stack = isStack(folder), switchFile = exists(folder + "/" + SwitchFile);
    if (switchFile && (!stack || !switchOn(folder)))
        return !stack && switchOn(folder);
    Stamp stamp;
    return readStamp(folder, &stamp, nullptr) && verify(folder, stamp, nullptr) &&
           (!stack || packsOn(folder, stamp, nullptr, nullptr));
}

bool replacedFolder(const std::string& name)
{
    return name != StackFolder && modreq::carSetRevision(name) != 0;
}

Cars stampCars(const Stamp& stamp)
{
    Cars cars;
    const std::string first = "CARS/", last = "/GEOMETRY.BIN";
    for (const StampEntry& entry : stamp.files)
    {
        const std::string path = upper(entry.path);
        if (path.size() <= first.size() + last.size() || path.compare(0, first.size(), first) != 0 ||
            path.compare(path.size() - last.size(), last.size(), last) != 0)
            continue;
        const std::string car = path.substr(first.size(), path.size() - first.size() - last.size());
        if (car.find('/') == std::string::npos)
            cars.insert(car);
    }
    return cars;
}

Cars packCars(const Stamp& stamp, const std::string& pack)
{
    for (const StampPack& p : stamp.packs)
        if (p.name == pack)
            return p.cars;
    return Cars();
}

std::string joinCars(const Cars& cars)
{
    std::string text;
    for (const std::string& car : cars)
        text += (text.empty() ? "" : ",") + car;
    return text.empty() ? "none" : text;
}

bool readCars(const std::string& folder, Cars* cars, std::string* why, bool* unlocked)
{
    const std::string file = folder + CarsSuffix;
    cars->clear();
    if (unlocked)
        *unlocked = false;
    std::string text, plain;
    if (!readAll(file, &text))
    {
        *why = "cannot read " + file + (exists(file) ? "" : ": it is missing");
        return false;
    }
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] != '\r' || i + 1 >= text.size() || text[i + 1] != '\n')
            plain += text[i];
    const size_t line = strlen(UnlockedLine);
    const bool on = plain.size() > line && plain.compare(plain.size() - line, line, UnlockedLine) == 0;
    const std::string cut = on ? plain.substr(0, plain.size() - line) : plain;
    Cars found;
    const size_t start = cut.find(CarsKey), end = cut.rfind('\n');
    if (start != std::string::npos && end != std::string::npos && end > start + strlen(CarsKey))
    {
        const std::string value = cut.substr(start + strlen(CarsKey), end - start - strlen(CarsKey));
        for (size_t at = 0; value != "none" && at <= value.size();)
        {
            const size_t comma = std::min(value.find(',', at), value.size());
            found.insert(value.substr(at, comma - at));
            at = comma + 1;
        }
    }
    if (plain != formatCars(found, on) || !validCars(found))
    {
        *why = file + " is damaged (" + std::to_string(text.size()) + " bytes: \"" + shown(text) + "\")";
        return false;
    }
    *cars = found;
    if (unlocked)
        *unlocked = on;
    return true;
}

bool writeCars(const std::string& folder, const Cars& cars, bool unlocked)
{
    const std::string file = folder + CarsSuffix;
    std::string before, why;
    const bool existed = exists(file);
    if (!validCars(cars) || (existed && !readAll(file, &before)))
    {
        pf::logError("overlay: cannot write %s", file.c_str());
        return false;
    }
    Cars back;
    bool unlockedBack = false;
    if (writeAll(file, formatCars(cars, unlocked)) && readCars(folder, &back, &why, &unlockedBack) && back == cars &&
        unlockedBack == unlocked)
    {
        pf::logInfo("overlay: %s: cars %s%s", file.c_str(), joinCars(cars).c_str(),
                    unlocked ? ", initially unlocked" : "");
        return true;
    }
    if (existed)
        writeAll(file, before);
    else
        remove(file.c_str());
    pf::logError("overlay: cannot write %s%s%s", file.c_str(), why.empty() ? "" : ": ", why.c_str());
    return false;
}

bool setSwitch(const std::string& folder, bool on)
{
    const std::string file = folder + "/" + SwitchFile;
    mINI::INIFile ini(file);
    mINI::INIStructure data;
    if (exists(file) && !ini.read(data))
        return false;
    data[SwitchSection][SwitchKey] = on ? "1" : "0";
    if (!ini.write(data))
    {
        pf::logError("overlay: cannot write %s", file.c_str());
        return false;
    }
    return true;
}

Status status(const std::string& gameFolder, const std::string& name)
{
    Status s;
    s.name = name;
    if (playerFolder(name))
    {
        s.reason = "the player's zips, not a mod folder";
        return s;
    }
    const std::string folder = modFolder(gameFolder, name);
    s.present = isFolder(folder);
    s.replaced = s.present && replacedFolder(name);
    s.leftovers = exists(stagingFolder(gameFolder, name)) || exists(oldFolder(gameFolder, name));
    s.enabled = s.present && (!exists(folder + "/" + SwitchFile) || switchOn(folder));
    std::string why;
    s.stamped = s.present && readStamp(folder, &s.stamp, &why);
    s.complete = s.stamped && verify(folder, s.stamp, &why);
    if (!s.present)
        s.reason = std::string("no ") + ModsFolder + "/" + name + " folder";
    else if (s.replaced)
        s.reason = std::string("a car pack's own folder from before ") + ModsFolder + "/" + StackFolder +
                   "; Save with a car on installs the pack there";
    else if (s.leftovers)
        s.reason = "an install did not finish (" + name + StagingSuffix + " or " + name + OldSuffix + " is there)";
    else if (!s.enabled)
        s.reason = std::string("switched off (") + SwitchFile + " [" + SwitchSection + "] " + SwitchKey + " is not 1)";
    else if (!s.stamped)
        s.reason = std::string("the install stamp ") + StampFile + " does not parse: " + why;
    else if (!s.complete)
        s.reason = why;
    else if (isStack(folder))
        packsOn(folder, s.stamp, &s.reason, &s.carsBad);
    s.carSet = isStack(folder);
    for (const StampPack& pack : s.carSet ? s.stamp.packs : std::vector<StampPack>())
    {
        Cars chosen;
        bool unlocked = false;
        if (readCars(modFolder(gameFolder, pack.name), &chosen, &why, &unlocked) && unlocked)
            s.unlocked.insert(pack.name);
    }
    s.outdated = s.complete && isStack(folder) && !outdatedWhy(s.stamp).empty();
    return s;
}

std::vector<std::string> names(const std::string& gameFolder)
{
    std::vector<std::string> result;
    const std::string mods = gameFolder + "/" + ModsFolder;
    DIR* dir = opendir(mods.c_str());
    if (!dir)
        return result;
    while (dirent* entry = readdir(dir))
    {
        const std::string name = entry->d_name;
        if (name != "." && name != ".." && !endsWith(name, StagingSuffix) && !endsWith(name, OldSuffix) &&
            !endsWith(name, DataSuffix) && !playerFolder(name) && isFolder(mods + "/" + name))
            result.push_back(name);
    }
    closedir(dir);
    std::sort(result.begin(), result.end());
    return result;
}

bool conflict(const std::string& gameFolder, std::vector<std::string>* on)
{
    std::vector<std::string> found;
    for (const std::string& name : names(gameFolder))
    {
        if (overlay::on(modFolder(gameFolder, name)))
            found.push_back(name);
    }
    if (on)
        *on = found;
    return found.size() > 1;
}

bool removeTree(const std::string& path)
{
    struct stat info;
    if (lstat(path.c_str(), &info) != 0)
        return errno == ENOENT;
    if (!S_ISDIR(info.st_mode))
        return unlink(path.c_str()) == 0;
    DIR* dir = opendir(path.c_str());
    if (!dir)
        return false;
    std::vector<std::string> children;
    while (dirent* entry = readdir(dir))
    {
        if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
            children.push_back(entry->d_name);
    }
    closedir(dir);
    bool ok = true;
    for (const std::string& child : children)
        ok &= removeTree(path + "/" + child);
    return ok && rmdir(path.c_str()) == 0;
}

bool swapIn(const std::string& gameFolder, const std::string& name, std::string* error)
{
    const std::string folder = modFolder(gameFolder, name), staging = stagingFolder(gameFolder, name),
                      old = oldFolder(gameFolder, name);
    if (playerFolder(name))
    {
        if (error)
            *error = name + " holds the player's zips, not a mod";
        return false;
    }
    Stamp stamp;
    std::string why;
    if (!readStamp(staging, &stamp, &why) || !verify(staging, stamp, &why))
    {
        if (error)
            *error = name + StagingSuffix + ": " + why;
        return false;
    }
    if (exists(old) && !removeTree(old))
    {
        if (error)
            *error = "cannot delete " + old;
        return false;
    }
    if (exists(folder + "/" + SwitchFile) && !exists(staging + "/" + SwitchFile))
        setSwitch(staging, switchOn(folder));
    if (exists(folder) && rename(folder.c_str(), old.c_str()) != 0)
    {
        if (error)
            *error = "cannot rename " + folder + " (errno " + std::to_string(errno) + ")";
        return false;
    }
    if (rename(staging.c_str(), folder.c_str()) != 0)
    {
        const int code = errno;
        if (exists(old))
            rename(old.c_str(), folder.c_str());
        if (error)
            *error = "cannot rename " + staging + " (errno " + std::to_string(code) + ")";
        return false;
    }
    remove((folder + "/" + ReuseFile).c_str());
    if (exists(old) && !removeTree(old))
        pf::logError("overlay: cannot delete %s; it is deleted at the next check", old.c_str());
    pf::logInfo("overlay: %s %s installed (%u files)", name.c_str(), stamp.version.c_str(),
                unsigned(stamp.files.size()));
    return true;
}

namespace
{

std::vector<std::string> reused(const std::string& staging)
{
    std::string text;
    std::vector<std::string> paths;
    if (!readAll(staging + "/" + ReuseFile, &text))
        return paths;
    for (size_t at = 0; at < text.size();)
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string path = text.substr(at, end - at);
        if (validPath(path))
            paths.push_back(path);
        at = end + 1;
    }
    return paths;
}

bool moveFile(const std::string& from, const std::string& root, const std::string& relative)
{
    for (size_t at = relative.find('/'); at != std::string::npos; at = relative.find('/', at + 1))
        mkdir((root + "/" + relative.substr(0, at)).c_str(), 0777);
    return rename(from.c_str(), (root + "/" + relative).c_str()) == 0;
}

}

bool takeReused(const std::string& gameFolder, const std::string& name)
{
    const std::string folder = modFolder(gameFolder, name), staging = stagingFolder(gameFolder, name),
                      old = oldFolder(gameFolder, name);
    for (const std::string& path : reused(staging))
    {
        if (exists(staging + "/" + path))
            continue;
        const std::string from = exists(folder + "/" + path) ? folder + "/" + path : old + "/" + path;
        if (!exists(from) || !moveFile(from, staging, path))
            return false;
    }
    return true;
}

void returnReused(const std::string& gameFolder, const std::string& name)
{
    const std::string folder = modFolder(gameFolder, name), staging = stagingFolder(gameFolder, name);
    const std::string live = exists(folder) ? folder : oldFolder(gameFolder, name);
    for (const std::string& path : reused(staging))
        if (exists(staging + "/" + path) && !exists(live + "/" + path) && !moveFile(staging + "/" + path, live, path))
            pf::logError("overlay: cannot move %s back to %s", path.c_str(), live.c_str());
    remove((staging + "/" + ReuseFile).c_str());
}

bool repair(const std::string& gameFolder, const std::string& name)
{
    if (playerFolder(name))
        return true;
    const std::string folder = modFolder(gameFolder, name), staging = stagingFolder(gameFolder, name),
                      old = oldFolder(gameFolder, name);
    const bool hasStaging = exists(staging), hasOld = exists(old);
    if (!hasStaging && exists(folder + "/" + ReuseFile))
        remove((folder + "/" + ReuseFile).c_str());
    if (!hasStaging && !hasOld)
        return true;
    Stamp stamp;
    if (hasStaging && exists(staging + "/" + ReuseFile))
    {
        const bool taken = readStamp(staging, &stamp, nullptr) && takeReused(gameFolder, name) &&
                           verify(staging, stamp, nullptr);
        if (!taken)
            returnReused(gameFolder, name);
        pf::logInfo("overlay: %s: the files the new install takes from the previous one were %s", name.c_str(),
                    taken ? "moved in" : "put back");
    }
    const bool staged = hasStaging && readStamp(staging, &stamp, nullptr) && verify(staging, stamp, nullptr);
    bool ok = true;
    if (staged)
    {
        if (hasOld && exists(folder) && !removeTree(old))
            ok = false;
        else if (hasOld && !exists(folder) && rename(old.c_str(), folder.c_str()) != 0)
            ok = false;
        std::string why;
        ok = ok && swapIn(gameFolder, name, &why);
        pf::logInfo("overlay: %s: the staged install %s", name.c_str(), ok ? "was finished" : "could not be finished");
        return ok;
    }
    if (hasStaging)
    {
        ok &= removeTree(staging);
        pf::logInfo("overlay: %s: an unfinished staging folder was deleted", name.c_str());
    }
    if (hasOld && !exists(folder))
    {
        ok &= rename(old.c_str(), folder.c_str()) == 0;
        pf::logInfo("overlay: %s: the previous install was put back", name.c_str());
    }
    else if (hasOld)
    {
        ok &= removeTree(old);
        pf::logInfo("overlay: %s: the previous install's leftover was deleted", name.c_str());
    }
    if (!ok)
        pf::logError("overlay: %s: the leftovers of an install could not be cleared", name.c_str());
    return ok;
}

void repairAll(const std::string& gameFolder)
{
    const std::string mods = gameFolder + "/" + ModsFolder;
    DIR* dir = opendir(mods.c_str());
    if (!dir)
        return;
    std::set<std::string> leftovers;
    while (dirent* entry = readdir(dir))
    {
        const std::string name = entry->d_name;
        for (const char* suffix : { StagingSuffix, OldSuffix })
        {
            if (endsWith(name, suffix))
                leftovers.insert(name.substr(0, name.size() - strlen(suffix)));
        }
    }
    closedir(dir);
    for (const std::string& name : leftovers)
        repair(gameFolder, name);
}

}}
