#ifndef UG2_SPEECHLOAD_CORE_H_
#define UG2_SPEECHLOAD_CORE_H_

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Checks of the speech sets' files (.evt, .idx, .csi), and what to do with a load that ended without its file.
namespace ug2 { namespace speechload
{

enum Part { Events, Index, Csi, PartCount };
enum Action { Pass, Reload, Drop };

inline uint32_t le(const uint8_t* p, int bytes)
{
    uint32_t value = 0;
    for (int i = bytes; i-- > 0;)
        value = (value << 8) | p[i];
    return value;
}

inline uint32_t be32(const uint8_t* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// Fresh memory of the game's allocator, nothing read into it.
inline bool unread(const uint8_t* data, size_t size)
{
    for (size_t i = 0; i < size; ++i)
    {
        if (data[i] != 0xaa)
            return false;
    }
    return size != 0;
}

const size_t CsiHeader = 0x28;

// A .csi as 0x734E70 takes it, before its relocation.
inline bool validCsi(const uint8_t* data, size_t size)
{
    if (size < CsiHeader || memcmp(data, "MOIR", 4) != 0)
        return false;
    const size_t small = size_t(le(data + 0xa, 2)) + le(data + 0xc, 2), large = le(data + 0xe, 2);
    const size_t names = CsiHeader + 12 * small + 16 * large;
    if (names > size)
        return false;
    for (size_t i = 0; i < small + large; ++i)
    {
        const size_t field = i < small ? CsiHeader + 12 * i + 4 : CsiHeader + 12 * small + 16 * (i - small) + 8;
        const size_t at = le(data + field, 4);
        if (at < names || at >= size || !memchr(data + at, 0, size - at))
            return false;
    }
    return true;
}

// Offset and size of a file in a .viv archive's directory.
inline bool findEntry(const uint8_t* directory, size_t size, const char* name, uint32_t* offset, uint32_t* bytes)
{
    if (size < 16 || (memcmp(directory, "BIG4", 4) != 0 && memcmp(directory, "BIGF", 4) != 0))
        return false;
    const uint32_t count = be32(directory + 8);
    size_t at = 16;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (at + 8 >= size)
            return false;
        const char* entry = reinterpret_cast<const char*>(directory + at + 8);
        const void* end = memchr(entry, 0, size - at - 8);
        if (!end)
            return false;
        size_t k = 0;
        const auto folded = [](char c) { return c == '\\' ? '/' : char(tolower(static_cast<unsigned char>(c))); };
        while (entry[k] && folded(entry[k]) == folded(name[k]))
            ++k;
        if (!entry[k] && !name[k])
        {
            *offset = be32(directory + at);
            *bytes = be32(directory + at + 4);
            return true;
        }
        at = size_t(static_cast<const uint8_t*>(end) - directory) + 1;
    }
    return false;
}

// Loads asked for again when the file cannot be read beside the game: each part once, the .csi after the others.
class Set
{
public:
    Action loaded(Part part, bool bad)
    {
        if (part == Events && !(m_pending & 1u))
            *this = Set();
        const uint32_t bit = 1u << part;
        m_pending &= ~bit;
        if (m_dropped)
            return Drop;
        if (!bad && (part != Csi || !m_pending))
            return Pass;
        if (bad && (m_tried & bit))
        {
            m_dropped = true;
            return Drop;
        }
        if (bad)
            m_tried |= bit;
        m_pending |= bit;
        return Reload;
    }

    void drop() { m_dropped = true; }

private:
    uint32_t m_pending = 0;
    uint32_t m_tried = 0;
    bool m_dropped = false;
};

}}

#endif /* !UG2_SPEECHLOAD_CORE_H_ */
