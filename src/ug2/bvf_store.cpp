// Bayview Forever's side files; see bvf_store.h.

#include "bvf_store.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>

namespace ug2 { namespace bvf { namespace store {

std::string safeName(const std::string& profile)
{
    std::string out;
    for (size_t i = 0; i < profile.size() && i < 32 && profile[i]; ++i)
    {
        const char c = profile[i];
        const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' '
                          || c == '-' || c == '_';
        out += keep ? c : '_';
    }
    return out;
}

bool rawNameOk(const std::string& profile)
{
    return !profile.empty() && profile.find_first_of("\\/:*?\"<>|") == std::string::npos;
}

bool exists(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

bool makeFolders(const std::string& path)
{
    for (size_t at = 1; at <= path.size(); ++at)
    {
        if (at < path.size() && path[at] != '/')
            continue;
        const std::string part = path.substr(0, at);
        struct stat status;
        if (stat(part.c_str(), &status) == 0)
        {
            if (!S_ISDIR(status.st_mode))
                return false;
            continue;
        }
        if (mkdir(part.c_str(), 0777) != 0 && !exists(part))
            return false;
    }
    return true;
}

bool readFile(const std::string& path, std::string* data)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    data->clear();
    char buffer[16384];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0)
        data->append(buffer, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const std::string& data)
{
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos && !makeFolders(path.substr(0, slash)))
        return false;
    const std::string temporary = path + ".new";
    FILE* f = fopen(temporary.c_str(), "wb");
    if (!f)
        return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    ok = fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (ok && rename(temporary.c_str(), path.c_str()) != 0)
    {
        // The Vita does not rename over an existing file.
        unlink(path.c_str());
        ok = rename(temporary.c_str(), path.c_str()) == 0;
    }
    if (!ok)
        unlink(temporary.c_str());
    return ok;
}

bool removeFile(const std::string& path)
{
    return unlink(path.c_str()) == 0;
}

std::vector<std::string> list(const std::string& folder)
{
    std::vector<std::string> names;
    DIR* d = opendir(folder.c_str());
    if (!d)
        return names;
    while (const dirent* e = readdir(d))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        struct stat status;
        if (stat((folder + "/" + e->d_name).c_str(), &status) == 0 && S_ISREG(status.st_mode))
            names.push_back(e->d_name);
    }
    closedir(d);
    return names;
}

}}}
