// GPU heaps (gpu_heap.h).

#include "gpu_heap.h"
#include <platform/log.h>
#include <platform/perf.h>
#include <algorithm>
#include <cstring>

namespace pf { namespace gxm {

namespace
{

uint32_t alignUp(uint32_t value, uint32_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

void growth(uint32_t bytes, uint32_t us)
{
    perf::event(perf::EventGpuGrowths, 1);
    perf::event(perf::EventGpuGrowthKb, bytes / 1024);
    perf::event(perf::EventGpuGrowthUs, us);
}

}

GpuHeap::GpuHeap(const char* name, SceKernelMemBlockType type, uint32_t chunkSize, uint32_t attributes,
                 uint32_t keepFree)
    :   m_name(name), m_types{ Type{ type, keepFree } }, m_chunkSize(chunkSize), m_attributes(attributes)
{
}

GpuHeap::~GpuHeap()
{
    for (Chunk* c : m_chunks)
    {
        sceGxmUnmapMemory(c->base);
        sceKernelFreeMemBlock(c->uid);
        delete c;
    }
}

void GpuHeap::addType(SceKernelMemBlockType type, uint32_t keepFree)
{
    m_types.push_back(Type{ type, keepFree });
}

namespace
{

uint32_t granularityOf(SceKernelMemBlockType type)
{
    return type == SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW ? 256 * 1024
         : type == SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW ? 1024 * 1024 : 4096;
}

uint32_t systemFree(const SceKernelFreeMemorySizeInfo& info, SceKernelMemBlockType type)
{
    const int free = type == SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW ? info.size_cdram
                   : type == SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW ? info.size_phycont : info.size_user;
    return uint32_t(std::max(free, 0));
}

bool freeMemory(SceKernelFreeMemorySizeInfo* info)
{
    memset(info, 0, sizeof(*info));
    info->size = sizeof(*info);
    return sceKernelGetFreeMemorySize(info) >= 0;
}

}

void* GpuHeap::addBlock(const Type& type, uint32_t minimum, uint32_t size, SceUID* uid, uint32_t* got)
{
    const uint32_t granularity = granularityOf(type.type);
    const uint32_t least = alignUp(minimum, granularity);
    size = alignUp(size, granularity);
    if (m_limit && m_totalBytes + size > m_limit)
        size = m_limit > m_totalBytes ? (m_limit - m_totalBytes) / granularity * granularity : 0;
    SceKernelFreeMemorySizeInfo info;
    if (type.keepFree && freeMemory(&info))
    {
        const uint32_t free = systemFree(info, type.type);
        size = std::min(size, free > type.keepFree ? (free - type.keepFree) / granularity * granularity : 0);
    }
    if (size < least)
        return nullptr;
    const uint32_t smallest = std::max<uint32_t>(least, 1024 * 1024);
    *uid = sceKernelAllocMemBlock(m_name, type.type, size, nullptr);
    while (*uid < 0 && size > smallest)
    {
        size = std::max(smallest, alignUp(size / 2, granularity));
        *uid = sceKernelAllocMemBlock(m_name, type.type, size, nullptr);
    }
    if (*uid < 0)
        return nullptr;
    void* base = nullptr;
    sceKernelGetMemBlockBase(*uid, &base);
    if (sceGxmMapMemory(base, size, SceGxmMemoryAttribFlags(m_attributes)) < 0)
    {
        sceKernelFreeMemBlock(*uid);
        return nullptr;
    }
    *got = size;
    return base;
}

bool GpuHeap::addChunk(uint32_t minimum)
{
    const uint32_t size = std::max(minimum, m_chunkSize);
    const bool timed = perf::hitch();
    const uint32_t start = timed ? perf::now() : 0;
    for (const Type& type : m_types)
    {
        SceUID uid = -1;
        uint32_t got = 0;
        void* base = addBlock(type, minimum, size, &uid, &got);
        if (!base)
            continue;
        Chunk* c = new Chunk{ uid, static_cast<uint8_t*>(base), got, {} };
        c->holes[0] = got;
        m_chunks.push_back(c);
        m_totalBytes += got;
        m_full = false;
        if (timed)
            growth(got, perf::now() - start);
        logInfo("gxm: %s heap +%u KB%s, %u of %u KB in use", m_name, got / 1024,
                type.type == SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW ? " (phycont)"
                : type.type == SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_NC_RW ? " (main)" : "",
                m_usedBytes / 1024, m_totalBytes / 1024);
        return true;
    }
    m_full = true;
    return false;
}

uint32_t GpuHeap::room() const
{
    uint64_t system = 0;
    SceKernelFreeMemorySizeInfo info;
    if (freeMemory(&info))
        for (const Type& type : m_types)
        {
            const uint32_t free = systemFree(info, type.type), granularity = granularityOf(type.type);
            system += free > type.keepFree ? (free - type.keepFree) / granularity * granularity : 0;
        }
    if (m_limit)
        system = std::min<uint64_t>(system, m_limit > m_totalBytes ? m_limit - m_totalBytes : 0);
    return uint32_t(std::min<uint64_t>(uint64_t(m_totalBytes - m_usedBytes) + system, 0xffffffffu));
}

void* GpuHeap::allocate(uint32_t size, uint32_t alignment, bool quiet)
{
    // Whole alignment units: smaller sizes leave a sliver hole per block that every search walks.
    size = alignUp(size ? size : 1, std::max<uint32_t>(alignment, 16));
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        for (Chunk* c : m_chunks)
        {
            for (auto it = c->holes.begin(); it != c->holes.end(); ++it)
            {
                const uint32_t start = alignUp(it->first, alignment);
                if (start + size > it->first + it->second)
                    continue;
                const uint32_t holeStart = it->first, holeEnd = it->first + it->second;
                c->holes.erase(it);
                if (start > holeStart)
                    c->holes[holeStart] = start - holeStart;
                if (start + size < holeEnd)
                    c->holes[start + size] = holeEnd - (start + size);
                void* p = c->base + start;
                m_used[p] = std::make_pair(c, size);
                m_usedBytes += size;
                return p;
            }
        }
        if (attempt == 0 && !addChunk(size + alignment))
            break;
    }
    if (!quiet)
        failed(size);
    return nullptr;
}

void GpuHeap::failed(uint32_t size)
{
    // A log line costs about 20 ms on the Vita without log_async: the first few, then every 64th.
    if (++m_failures <= 4 || m_failures % 64 == 0)
        logError("gxm: %s heap: no memory for %u KB (%u of %u KB in use, largest hole %u KB, failure %u)", m_name,
                 size / 1024, m_usedBytes / 1024, m_totalBytes / 1024, largestHole() / 1024, m_failures);
}

uint32_t GpuHeap::largestHole() const
{
    uint32_t largest = 0;
    for (const Chunk* c : m_chunks)
        for (const auto& hole : c->holes)
            largest = std::max(largest, hole.second);
    return largest;
}

uint32_t GpuHeap::sizeOf(void* pointer) const
{
    const auto it = m_used.find(pointer);
    return it == m_used.end() ? 0 : it->second.second;
}

void GpuHeap::free(void* pointer)
{
    auto it = m_used.find(pointer);
    if (it == m_used.end())
        return;
    Chunk* c = it->second.first;
    uint32_t start = uint32_t(static_cast<uint8_t*>(pointer) - c->base);
    uint32_t size = it->second.second;
    m_usedBytes -= size;
    m_used.erase(it);
    auto next = c->holes.lower_bound(start);
    if (next != c->holes.end() && next->first == start + size)
    {
        size += next->second;
        next = c->holes.erase(next);
    }
    if (next != c->holes.begin())
    {
        auto previous = std::prev(next);
        if (previous->first + previous->second == start)
        {
            start = previous->first;
            size += previous->second;
            c->holes.erase(previous);
        }
    }
    c->holes[start] = size;
    if (m_shrink && size == c->size)
        trim(c);
}

// Frees an empty chunk when another empty one stays as a spare.
void GpuHeap::trim(Chunk* chunk)
{
    bool spare = false;
    for (const Chunk* c : m_chunks)
        spare = spare || (c != chunk && c->holes.size() == 1 && c->holes.begin()->second == c->size);
    if (!spare)
        return;
    sceGxmUnmapMemory(chunk->base);
    sceKernelFreeMemBlock(chunk->uid);
    m_totalBytes -= chunk->size;
    m_full = false;
    m_chunks.erase(std::find(m_chunks.begin(), m_chunks.end(), chunk));
    logInfo("gxm: %s heap -%u KB, %u of %u KB in use", m_name, chunk->size / 1024, m_usedBytes / 1024,
            m_totalBytes / 1024);
    delete chunk;
}

void GpuHeap::trimEmpty()
{
    for (size_t i = m_chunks.size(); m_shrink && i-- > 0;)
    {
        Chunk* c = m_chunks[i];
        if (c->holes.size() != 1 || c->holes.begin()->second != c->size)
            continue;
        sceGxmUnmapMemory(c->base);
        sceKernelFreeMemBlock(c->uid);
        m_totalBytes -= c->size;
        m_full = false;
        m_chunks.erase(m_chunks.begin() + i);
        logInfo("gxm: %s heap -%u KB, %u of %u KB in use", m_name, c->size / 1024, m_usedBytes / 1024,
                m_totalBytes / 1024);
        delete c;
    }
}

}}
