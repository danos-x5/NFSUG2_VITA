// NFSU2 Unlimiter's Body Shop icons: the files; see unlimiter_icons.h.

#include "unlimiter_icons.h"
#include "../../mods/unlimiter/unlimiter.h"
#include "../overlay.h"

#include <cstdio>
#include <cstring>

namespace ug2 { namespace unlimiter { namespace icons {

namespace
{

const size_t HeaderBytes = 128, MaxFileBytes = 1024 * 1024;
const uint32_t FourCcFlag = 4;

uint32_t at32(const std::vector<uint8_t>& v, size_t at)
{
    uint32_t x;
    memcpy(&x, &v[at], 4);
    return x;
}

bool powerOfTwo(uint32_t v)
{
    return v >= 4 && v <= 512 && (v & (v - 1)) == 0;
}

bool readFile(const std::string& path, std::vector<uint8_t>* bytes)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    bytes->clear();
    uint8_t block[4096];
    for (size_t n; (n = fread(block, 1, sizeof(block), f)) > 0 && bytes->size() <= MaxFileBytes;)
        bytes->insert(bytes->end(), block, block + n);
    const bool ok = !ferror(f) && bytes->size() <= MaxFileBytes;
    fclose(f);
    return ok;
}

}

bool readDds(const std::vector<uint8_t>& file, const std::string& name, controlspack::Picture* out)
{
    if (file.size() < HeaderBytes || memcmp(file.data(), "DDS ", 4) != 0 || at32(file, 4) != 124 || at32(file, 76) != 32 ||
        !(at32(file, 80) & FourCcFlag) || memcmp(&file[84], "DXT3", 4) != 0)
        return false;
    const uint32_t height = at32(file, 12), width = at32(file, 16);
    if (!powerOfTwo(width) || !powerOfTwo(height))
        return false;
    const size_t bytes = size_t(width / 4) * (height / 4) * 16;
    if (file.size() < HeaderBytes + bytes)
        return false;
    out->name = name;
    out->width = int(width);
    out->height = int(height);
    out->dxt3.assign(file.begin() + HeaderBytes, file.begin() + HeaderBytes + bytes);
    return true;
}

std::vector<controlspack::Picture> find(const std::string& gameFolder, std::vector<std::string>* skipped)
{
    std::vector<controlspack::Picture> found;
    for (const char* icon : Icons)
    {
        // NFSU2 Unlimiter 3.1.1.1337 Body Shop icons: a hand-placed copy first, then the release zip's
        const std::string file = std::string(IconFolder) + icon + ".dds";
        const std::string paths[2] = { overlay::path(gameFolder, std::string(HandPlacedFolder) + file),
                                       gameFolder + "/" + DataFolder + "/" + file };
        for (const std::string& path : paths)
        {
            std::vector<uint8_t> bytes;
            controlspack::Picture picture;
            if (!readFile(path, &bytes))
                continue;
            if (readDds(bytes, icon, &picture))
            {
                found.push_back(picture);
                break;
            }
            if (skipped)
                skipped->push_back(path);
        }
    }
    return found;
}

}}}
