#ifndef ROAM_CARUNPACK_H_
#define ROAM_CARUNPACK_H_

#include <cstdint>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace roam { namespace unpack
{

// Game thread, all of it. A car file's read is being ended: the calls below time themselves.
extern bool g_carRead;

// Before the read service of a car's load: 1 its data is unpacked on the other thread, this call waits.
bool ahead(win32::WinApplication* app, x86::CPU& cpu);
// Early in a frame: the first read's work posted.
void prepare(win32::WinApplication* app, x86::CPU& cpu);
// Around it; car: the call is for a car's load.
void begin(bool car);
void end();
// ...keep: the read goes on, its blocks made ahead kept.
void end(bool keep);
// Hold the read service: copies into a read not made yet.
bool busy();
// A merged car read first and in: reads left, the next one's bytes.
uint32_t parts(uint32_t* bytes, int* kind);
// Its next read ended now (docs section 29); false: not now.
bool endPart(win32::WinApplication* app, x86::CPU& cpu);

// 0x574670: true: the block was unpacked ahead, into its destination now.
bool take(uint32_t block, uint32_t to, uint32_t& size);
// Developer: the game unpacks and colours as well; check: a block just taken against the game's.
bool checking();
// The game unpacks it too; check() gets its result.
bool recheck();
void check(uint32_t to, uint32_t result);
// 0x48CF90's allocation without the pool's fill; allocated() fills the rest.
bool allocating(win32::WinApplication* app, x86::CPU& cpu);
void allocated(win32::WinApplication* app, x86::CPU& cpu);
// Around 0x48CF90 (a section read's end): its record, its pack, the allocations so far.
struct Section
{
    explicit Section(const x86::CPU& cpu);
    ~Section();
    uint32_t record, pack, allocs;
    Section* outer;
};
// 0x5CE170, all of it: true: made here, its colours on the other thread (publish).
bool texture(win32::WinApplication* app, x86::CPU& cpu, void (*guest)(win32::WinApplication*, x86::CPU&));
void timed(uint32_t magic, uint32_t size, uint64_t us, bool taken);
void timedTexture(bool indexed, uint64_t us);

// Developer: parts of a car read's end timed.
enum Part { PartNone, PartCopy, PartAlloc, PartFree, PartBuffer, PartOpen };
uint64_t partBegin();
void partEnd(uint64_t token, Part part, uint32_t bytes);

// Textures whose colours are there are written; wait: all of them.
void publish(bool wait);
bool pending();

}}

#endif
