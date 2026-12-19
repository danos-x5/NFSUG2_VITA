#ifndef PLATFORM_TEXMEM_H_
#define PLATFORM_TEXMEM_H_

// Texture memory policy shared by the Vita and host devices: whom a texture is for, its pool, the counts and the log.

#include <cstdint>

namespace pf { namespace texmem {

enum Owner : uint8_t
{
    OwnerGame,          // the game: the world, its own cars, the HUD and the front end
    OwnerCar,           // free roam's other players' cars (their loads and paints)
    OwnerUi,            // the port's overlays (online menu, trip cover)
    OwnerTarget,        // render targets and depth buffers
    Owners
};

enum Pool : uint8_t
{
    PoolCdram,          // video memory
    PoolMain,           // main memory mapped for the GPU (slower to sample)
    PoolHost,           // no GPU memory at all: the CPU's copy only, drawn black
    Pools
};

enum
{
    Slots = 16          // free roam car slots counted apart
};

struct Tag
{
    uint8_t owner = OwnerGame;
    int8_t  slot = -1;  // OwnerCar: free roam's slot that loaded it, -1 none
};

// Game thread: the owner of textures made from now on.
Tag current();
void set(const Tag& tag);

class Scope
{
public:
    explicit Scope(const Tag& tag) : m_was(current()) { set(tag); }
    ~Scope() { set(m_was); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    Tag m_was;
};

// The pools to try, in order, into out; returns their count.
uint32_t order(const Tag& tag, bool target, bool placeholder, bool mainPool, uint32_t cdramRoom, uint32_t reserve,
               Pool* out);

// Bytes and textures by owner, car slot and pool.
struct Counts
{
    uint32_t ownerBytes[Owners] = {};
    uint32_t slotBytes[Slots] = {};
    uint32_t poolBytes[Pools] = {};
    uint32_t poolCount[Pools] = {};

    void add(const Tag& tag, uint8_t pool, uint32_t bytes);
    void remove(const Tag& tag, uint8_t pool, uint32_t bytes);
};

// What a car slot holds now, for the memory log's split.
enum SlotKind
{
    SlotOther,          // loading, free or not known
    SlotShown,
    SlotAhead,
    SlotKept
};
typedef int (*SlotKindOf)(int slot);
void setSlotKinds(SlotKindOf fn);
// Game thread: a free roam car's texture whose slot is not shown now (loading, loaded ahead or kept).
bool unshownCar(const Tag& tag);

// The memory log's columns.
enum Split
{
    SplitGame,
    SplitShown,
    SplitAhead,
    SplitKept,
    SplitCarsOther,
    SplitUi,
    SplitTargets,
    Splits
};
void split(const Counts& counts, uint32_t out[Splits]);

// Textures that did not get video memory, summed for a log line at most once a minute.
struct FallbackLog
{
    uint32_t count = 0, bytes = 0, largest = 0, cars = 0, host = 0;
    uint64_t lastUs = 0;
    bool     logged = false;

    // A texture went outside video memory; true: log, then reset.
    bool note(uint8_t pool, uint32_t bytes, const Tag& tag, uint64_t nowUs);
    void reset(uint64_t nowUs);
};

}}

#endif
