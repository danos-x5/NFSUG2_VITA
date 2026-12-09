// DEV_TOOLS checks of the built-in executable bytes: real jump tables, untouched zero-filled .text and, on the host,
// text_guard's inaccessible pages.

#ifdef DEV_TOOLS

#include "image.h"

#include <platform/config.h>
#include <platform/switches.h>
#include <platform/log.h>
#include <ug2_layout.h>
#include <cstring>
#include <vector>
#ifndef __vita__
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace ug2 { namespace image {

namespace
{

const layout::ImageSection& text()
{
    return layout::sections[0];
}

std::vector<Range> textRanges()
{
    std::vector<Range> ranges;
    for (const layout::ImageRange& r : layout::imageRanges)
        if (r.address >= text().address && r.address < text().address + text().rawSize)
            ranges.push_back(Range{ r.address, r.size });
    return ranges;
}

uint32_t read32(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

}

int checkJumpTables(const uint8_t* guest)
{
    const uint32_t start = text().address, end = start + text().rawSize;
    int bad = 0;
    for (const layout::JumpTable& t : layout::jumpTables)
        for (uint32_t i = 0; i < t.entries; ++i)
        {
            const uint32_t target = read32(guest + t.address + 4 * i);
            if (target >= start && target < end)
                continue;
            if (++bad <= 8)
                pf::logError("built-in image: jump table 0x%08x entry %u is 0x%08x, no code address", t.address, i,
                             target);
        }
    pf::logInfo("built-in image: %u jump tables checked, %d bad entries", unsigned(layout::jumpTableCount), bad);
    return bad;
}

int checkUnbakedText(const uint8_t* guest)
{
    const std::vector<Range> ranges = textRanges();
    uint32_t at = text().address, unbaked = 0;
    int bad = 0;
    for (size_t i = 0; i <= ranges.size(); ++i)
    {
        const uint32_t to = i < ranges.size() ? ranges[i].address : text().address + text().rawSize;
        for (; at < to; ++at, ++unbaked)
            if (guest[at] != 0 && ++bad <= 8)
                pf::logError("built-in image: .text byte 0x%08x is 0x%02x outside the built-in ranges: a writer "
                             "expects the executable's bytes there", at, guest[at]);
        if (i < ranges.size())
            at = ranges[i].address + ranges[i].size;
    }
    pf::logInfo("built-in image: %u .text bytes in %u ranges, %u zero-filled, %d written", unsigned(text().rawSize -
                unbaked), unsigned(ranges.size()), unsigned(unbaked), bad);
    return bad;
}

void guardText(uint8_t* guest)
{
#ifndef __vita__
    if (!NFSU_DEV_BOOL("text_guard", false))
        return;
    const std::vector<Range> ranges = textRanges();
    const uint32_t page = uint32_t(sysconf(_SC_PAGESIZE));
    const uint32_t end = text().address + text().rawSize;
    uint32_t guarded = 0, pages = 0;
    size_t next = 0;
    for (uint32_t p = (text().address + page - 1) & ~(page - 1); p + page <= end; p += page)
    {
        while (next < ranges.size() && ranges[next].address + ranges[next].size <= p)
            ++next;
        if (next < ranges.size() && ranges[next].address < p + page)
            continue;
        if (mprotect(guest + p, page, PROT_NONE) == 0)
        {
            guarded += page;
            ++pages;
        }
    }
    pf::logInfo("text_guard: %u of %u zero-filled .text bytes in %u inaccessible pages of %u bytes", guarded,
                unsigned(end - text().address), pages, page);
#else
    (void)guest;
#endif
}

}}

#endif
