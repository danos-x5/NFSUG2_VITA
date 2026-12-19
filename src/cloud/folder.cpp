// Cloud saves' per-user folders (folder.h). Partly after the fork unclejahjah/NFSUG2Revived-vita's src/platform/cloud_saves.cpp (MIT, THIRD_PARTY.md).

#include "folder.h"
#include <platform/sha256.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <set>
#include <strings.h>

namespace ug2 { namespace cloud {

namespace
{

const char StateHeader[] = "cloud_sync 1";

std::string sessionPath(const std::string& gameFolder)
{
    return gameFolder + "/" + RootName + "/" + SessionName;
}

bool isFolder(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool readFile(const std::string& path, Bytes* data)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    data->clear();
    uint8_t buffer[8192];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
        data->insert(data->end(), buffer, buffer + n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

std::string readText(const std::string& path)
{
    Bytes data;
    return readFile(path, &data) ? std::string(data.begin(), data.end()) : std::string();
}

bool writeText(const std::string& path, const std::string& text)
{
    return writeFile(path, Bytes(text.begin(), text.end()));
}

std::string oneLine(const std::string& value)
{
    std::string out;
    for (char c : value)
        if (c != '\n' && c != '\r')
            out += c;
    return out;
}

// key=value lines.
std::string field(const std::string& text, const char* key)
{
    const std::string prefix = std::string(key) + "=";
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.compare(0, prefix.size(), prefix) == 0)
            return line.substr(prefix.size());
        pos = end + 1;
    }
    return std::string();
}

// A DVD or Magazine cover's folder ("<NAME> DVD 1"): those stay in the browser that took them.
bool coverFolder(const std::string& name)
{
    for (const char* kind : { " DVD ", " Magazine " })
    {
        const size_t at = name.rfind(kind);
        if (at != std::string::npos && at > 0 && isdigit(static_cast<unsigned char>(name[at + strlen(kind)])))
            return true;
    }
    return false;
}

void walk(const std::string& root, const std::string& below, Local* local)
{
    DIR* dir = opendir((root + (below.empty() ? "" : "/" + below)).c_str());
    if (!dir)
        return;
    std::vector<std::string> names;
    while (const dirent* entry = readdir(dir))
        names.push_back(entry->d_name);
    closedir(dir);
    std::sort(names.begin(), names.end());
    for (const std::string& name : names)
    {
        if (name.empty() || name[0] == '.')
            continue;
        const std::string path = below.empty() ? name : below + "/" + name;
        if (isFolder(root + "/" + path))
        {
            walk(root, path, local);
            continue;
        }
        if (!kept(path))
            continue;
        Entry e;
        e.path = path;
        if (!readFile(root + "/" + path, &e.data))
            continue;
        local->bytes += e.data.size();
        local->files.push_back(e);
    }
}

// A safe path below the folder from a zip's, or empty.
std::string safePath(const std::string& path)
{
    if (path.empty() || path[0] == '/' || path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
        return std::string();
    size_t from = 0;
    while (from <= path.size())
    {
        size_t to = path.find('/', from);
        if (to == std::string::npos)
            to = path.size();
        const std::string part = path.substr(from, to - from);
        if (part.empty() || part == "." || part == "..")
            return std::string();
        from = to + 1;
    }
    return path;
}

}

std::string folderName(const std::string& name)
{
    std::string out;
    for (char c : name)
    {
        const char l = char(tolower(static_cast<unsigned char>(c)));
        if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || l == '-' || l == '_')
            out += l;
    }
    return out.substr(0, 32);
}

std::string userFolder(const std::string& gameFolder, const std::string& name)
{
    const std::string folder = folderName(name);
    return folder.empty() ? std::string() : gameFolder + "/" + RootName + "/" + folder;
}

bool writeSession(const std::string& gameFolder, const Session& session)
{
    return !folderName(session.folder).empty() &&
           writeText(sessionPath(gameFolder), "folder=" + folderName(session.folder) + "\nname=" + oneLine(session.name) + "\n");
}

bool readSession(const std::string& gameFolder, Session* session)
{
    const std::string text = readText(sessionPath(gameFolder));
    session->folder = field(text, "folder");
    session->name = field(text, "name");
    return !session->folder.empty() && session->folder == folderName(session->folder);
}

void removeSession(const std::string& gameFolder)
{
    unlink(sessionPath(gameFolder).c_str());
}

State readState(const std::string& folder)
{
    State state;
    const std::string text = readText(folder + "/" + StateName);
    if (text.compare(0, sizeof(StateHeader) - 1, StateHeader) != 0)
        return state;
    state.box = field(text, "box");
    state.rev = field(text, "rev");
    state.hash = field(text, "hash");
    state.pending = field(text, "pending") == "1";
    state.pendingAfter = field(text, "pending_after");
    return state;
}

bool writeState(const std::string& folder, const State& state)
{
    const std::string text = std::string(StateHeader) + "\nbox=" + oneLine(state.box) + "\nrev=" + oneLine(state.rev) +
                             "\nhash=" + oneLine(state.hash) + "\npending=" + (state.pending ? "1" : "0") +
                             "\npending_after=" + oneLine(state.pendingAfter) + "\n";
    return writeText(folder + "/" + StateName, text);
}

bool markPending(const std::string& folder)
{
    State state = readState(folder);
    if (state.pending)
        return true;
    state.pending = true;
    state.pendingAfter = state.rev;
    return writeState(folder, state);
}

bool kept(const std::string& path)
{
    const std::string prefix = std::string(Profiles) + "/";
    if (strncasecmp(path.c_str(), prefix.c_str(), prefix.size()) != 0)
        return false;
    const size_t slash = path.find('/', prefix.size());
    if (slash == std::string::npos || coverFolder(path.substr(prefix.size(), slash - prefix.size())))
        return false;
    const size_t n = path.size();
    return !(n > 5 && strcasecmp(path.c_str() + n - 5, ".part") == 0) &&
           !(n > 9 && strcasecmp(path.c_str() + n - 9, ".incoming") == 0);
}

Local readLocal(const std::string& folder)
{
    Local local;
    walk(folder, "", &local);
    local.hash = hashOf(local.files);
    return local;
}

std::string hashOf(const std::vector<Entry>& files)
{
    pf::Sha256 sha;
    for (const Entry& e : files)
    {
        uint8_t sizes[8];
        const uint32_t n = uint32_t(e.path.size()), m = uint32_t(e.data.size());
        for (int k = 0; k < 4; ++k)
        {
            sizes[k] = uint8_t(n >> (24 - k * 8));
            sizes[4 + k] = uint8_t(m >> (24 - k * 8));
        }
        sha.update(sizes, sizeof(sizes));
        sha.update(reinterpret_cast<const uint8_t*>(e.path.data()), e.path.size());
        if (!e.data.empty())
            sha.update(e.data.data(), e.data.size());
    }
    return sha.hex();
}

std::string shortHash(const std::string& hash)
{
    return hash.substr(0, 8);
}

void makeFolders(const std::string& path)
{
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i] == '/' && path[i - 1] != ':')
            mkdir(path.substr(0, i).c_str(), 0777);
}

bool writeFile(const std::string& path, const Bytes& data)
{
    makeFolders(path);
    const std::string part = path + ".part";
    FILE* f = fopen(part.c_str(), "wb");
    if (!f)
        return false;
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
#ifndef __vita__
    ok = fsync(fileno(f)) == 0 && ok;
#endif
    ok = fclose(f) == 0 && ok;
    if (!ok)
    {
        unlink(part.c_str());
        return false;
    }
    if (rename(part.c_str(), path.c_str()) == 0)
        return true;
    // The Vita refuses to rename over a file.
    struct stat info;
    return stat(path.c_str(), &info) == 0 && unlink(path.c_str()) == 0 && rename(part.c_str(), path.c_str()) == 0;
}

std::string keepZip(const std::string& folder, const char* sub, const char* prefix, const std::vector<Entry>& files,
                    int keepLast)
{
    const std::string dir = folder + "/" + sub;
    const std::string start = std::string(prefix) + "-";
    char stamp[32];
    snprintf(stamp, sizeof(stamp), "%010llu", (unsigned long long)std::time(nullptr));
    std::string path = dir + "/" + start + stamp + ".zip";
    struct stat info;
    for (int n = 2; stat(path.c_str(), &info) == 0; ++n)
        path = dir + "/" + start + stamp + "-" + std::to_string(n) + ".zip";
    if (!writeFile(path, pf::vaultzip::zip(files)))
        return std::string();
    if (keepLast > 0)
    {
        std::vector<std::string> names;
        if (DIR* d = opendir(dir.c_str()))
        {
            while (const dirent* entry = readdir(d))
                if (strncmp(entry->d_name, start.c_str(), start.size()) == 0)
                    names.push_back(entry->d_name);
            closedir(d);
        }
        std::sort(names.begin(), names.end());
        for (size_t i = 0; i + size_t(keepLast) < names.size(); ++i)
            unlink((dir + "/" + names[i]).c_str());
    }
    return path;
}

bool restore(const std::string& folder, const std::vector<Entry>& theirs, const Local& local)
{
    std::set<std::string> written;
    for (const Entry& e : theirs)
    {
        const std::string path = safePath(e.path);
        if (path.empty() || !kept(path))
            continue;
        if (!writeFile(folder + "/" + path, e.data))
            return false;
        std::string lower = path;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](char c) { return char(tolower(static_cast<unsigned char>(c))); });
        written.insert(lower);
    }
    for (const Entry& e : local.files)
    {
        std::string lower = e.path;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](char c) { return char(tolower(static_cast<unsigned char>(c))); });
        if (!written.count(lower))
            unlink((folder + "/" + e.path).c_str());
    }
    return true;
}

}}
