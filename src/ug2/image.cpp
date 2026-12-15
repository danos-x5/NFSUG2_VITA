// Inflation of the built-in executable bytes: the ranges must take every byte of the stream, and no more.

#include "image.h"

#include <zlib.h>
#include <cstdio>
#include <cstring>

namespace ug2 { namespace image {

bool inflate(uint8_t* base, const uint8_t* data, size_t bytes, const Range* ranges, size_t count, std::string* error)
{
    z_stream z;
    memset(&z, 0, sizeof(z));
    z.next_in = const_cast<Bytef*>(data);
    z.avail_in = uInt(bytes);
    if (inflateInit(&z) != Z_OK)
    {
        *error = "zlib initialisation failed";
        return false;
    }
    size_t wanted = 0;
    int result = Z_OK;
    for (size_t i = 0; i < count; ++i)
    {
        wanted += ranges[i].size;
        z.next_out = base + ranges[i].address;
        z.avail_out = ranges[i].size;
        while (z.avail_out != 0 && result == Z_OK)
            result = ::inflate(&z, Z_NO_FLUSH);
        if (z.avail_out != 0)
            break;
    }
    Bytef spare = 0;
    z.next_out = &spare;
    z.avail_out = 1;
    if (result == Z_OK)
        result = ::inflate(&z, Z_FINISH);
    const bool whole = result == Z_STREAM_END && z.avail_out == 1 && z.total_out == wanted && z.avail_in == 0;
    if (!whole)
    {
        char text[128];
        snprintf(text, sizeof(text), "zlib %d after %lu of %lu bytes, %u input bytes left", result,
                 (unsigned long)z.total_out, (unsigned long)wanted, unsigned(z.avail_in));
        *error = text;
    }
    inflateEnd(&z);
    return whole;
}

}}
