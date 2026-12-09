#ifndef PLATFORM_GXM_GPU_HEAP_H_
#define PLATFORM_GXM_GPU_HEAP_H_

// GPU-mapped memory sub-allocated in chunks of one or more memory types (gxm_render.cpp's texture and buffer heaps).

#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

namespace pf { namespace gxm {

// Sub-allocates GPU-mapped memory blocks (first fit, coalescing free list); callers serialise calls.
class GpuHeap
{
public:
    GpuHeap(const char* name, SceKernelMemBlockType type, uint32_t chunkSize, uint32_t attributes, uint32_t keepFree = 0);
    ~GpuHeap();
    // Null when no block can be added; quiet: no failure counted or logged.
    void* allocate(uint32_t size, uint32_t alignment, bool quiet = false);
    // Counts and logs a failed allocation.
    void failed(uint32_t size);
    void free(void* pointer);
    uint32_t usedBytes() const { return m_usedBytes; }
    uint32_t totalBytes() const { return m_totalBytes; }
    uint32_t largestHole() const;
    uint32_t sizeOf(void* pointer) const;
    // Most bytes of chunks (0: no limit); the last chunk takes what is left.
    void setLimit(uint32_t bytes) { m_limit = bytes; }
    // Empty chunks beyond one spare go back to the system.
    void setShrink(bool on) { m_shrink = on; }
    // Every empty chunk goes back, the spare too.
    void trimEmpty();
    // Tried after earlier types, leaving keepFree bytes of it.
    void addType(SceKernelMemBlockType type, uint32_t keepFree);
    // Free bytes in chunks plus what limit and system allow.
    uint32_t room() const;

private:
    struct Chunk
    {
        SceUID                          uid;
        uint8_t*                        base;
        uint32_t                        size;
        std::map<uint32_t, uint32_t>    holes;      // offset -> size
    };
    struct Type
    {
        SceKernelMemBlockType           type;
        uint32_t                        keepFree;
    };
    bool addChunk(uint32_t minimum);
    void* addBlock(const Type& type, uint32_t minimum, uint32_t size, SceUID* uid, uint32_t* got);
    void trim(Chunk* chunk);

    const char*                         m_name;
    std::vector<Type>                   m_types;
    uint32_t                            m_chunkSize;
    uint32_t                            m_attributes;
    std::vector<Chunk*>                 m_chunks;
    std::unordered_map<void*, std::pair<Chunk*, uint32_t>> m_used;   // pointer -> chunk, size
    uint32_t                            m_usedBytes = 0;
    uint32_t                            m_totalBytes = 0;
    uint32_t                            m_limit = 0;
    uint32_t                            m_failures = 0;
    bool                                m_full = false;     // the last chunk asked for could not be had
    bool                                m_shrink = false;
};

}}

#endif
