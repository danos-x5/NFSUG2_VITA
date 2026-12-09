#ifndef DEV_OFFLOAD_COUNT_H_
#define DEV_OFFLOAD_COUNT_H_

// Offload counters (offload_count=on): per frame draws and game-thread time of the world, crowd, car and other
// submissions, and the guest cache hits across flush and category boundaries. DEV_TOOLS only.

#include <cstdint>

namespace ug2 { namespace offload {

extern bool g_on;

// Reads offload_count.
void configure();
inline bool counting() { return g_on; }

// A world, crowd or car pass: the entries submitted inside belong to its category; timed as emit.
struct Pass
{
    Pass(Category category, uint32_t id);
    ~Pass();

private:
    uint32_t m_start, m_previous;
    bool m_active;
};

// A direct-draw pass (particles, flares, post): game-thread time outside the flushes; the outermost call counts.
struct Direct
{
    Direct();
    ~Direct();

private:
    uint32_t m_start;
    bool m_active;
};

// After SubmitMesh (0x5ceb30): tags the entry it queued, from the texture info argument.
void submitted(uint32_t textureInfo);
void flushBegin();
void flushEnd();
void listBegin();
void listEnd();
// A bucket of a list: its first entry decides the category the texture step is counted under.
void bucketBegin(uint32_t bucket);
void bucketEnd();
void entryBegin(uint32_t entry);
void entryEnd();
// Draw calls issued for the entry (one per pass).
void issued(uint32_t passes);
// A lazily created vertex buffer.
void created();
// 0x5bcc30, 0x5bdde0 and the stream and index binding: whether the guest cache hit, and the keys asked for.
void textureStep(bool hit, uint32_t texture, uint32_t group);
void matrixStep(bool hit, uint32_t world, uint32_t group, uint32_t view);
void streamStep(bool streamHit, bool indexHit, uint32_t stream, uint32_t indices);
// A segment opens (begin) or closes: called before the guest caches are reset, it keeps the keys the game would
// still hold, to count the hits the reset takes away.
void boundary(bool begin);
// A flush ran on a context, or fell back to the direct flush.
void contextRun(bool ran);
// Instructions this thread has run; 0 if off.
uint64_t instructions();
// Flush parts: prepare, clone, snapshot, segment, write-back, close.
void parts(const uint64_t* instructions);
// Instructions to open and close a restore log segment.
void logParts(uint64_t open, uint64_t close);

}}

#endif /* !DEV_OFFLOAD_COUNT_H_ */
