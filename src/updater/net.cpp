// The VPK download: resume, size and hash checks around the launcher's transfer.

#include "net.h"
#include <cstdio>
#include <sys/stat.h>

namespace ug2 { namespace update { namespace net {

Result fetchVpk(const Manifest& manifest, const std::string& path, const std::atomic<bool>* abort,
                std::atomic<uint64_t>* done, std::string* error)
{
    const std::string part = path + ".part";
    struct stat st;
    if (stat(path.c_str(), &st) == 0 && uint64_t(st.st_size) == manifest.vpkSize &&
        sha256File(path) == manifest.vpkSha256)
        return Result::Ok;
    uint64_t have = stat(part.c_str(), &st) == 0 ? uint64_t(st.st_size) : 0;
    if (have > manifest.vpkSize)
    {
        remove(part.c_str());
        have = 0;
    }
    if (done)
        done->store(have);
    if (have < manifest.vpkSize)
    {
        const Result result = download(manifest.vpkUrl, part, &have, manifest.vpkSize, abort, 0, done, error);
        if (result != Result::Ok)
            return result;
    }
    if (have != manifest.vpkSize)
    {
        remove(part.c_str());
        *error = "the download has " + std::to_string(have) + " bytes, not " + std::to_string(manifest.vpkSize);
        return Result::Failed;
    }
    if (sha256File(part) != manifest.vpkSha256)
    {
        remove(part.c_str());
        *error = "the download's SHA-256 does not match the manifest";
        return Result::Failed;
    }
    remove(path.c_str());
    if (rename(part.c_str(), path.c_str()) != 0)
    {
        *error = "cannot rename " + part;
        return Result::Failed;
    }
    return Result::Ok;
}

}}}
