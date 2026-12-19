#ifndef ROAM_CARTEX_H_
#define ROAM_CARTEX_H_

// Online free roam: a car read's textures made in their place, their levels written later in the lane, before the car
// is used (free_roam_texture_split, docs section 29).

#include <cstdint>
#include <initializer_list>
#include <vector>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace roam { namespace cartex
{

// Guest calls through the guest stack (cdecl or stdcall) and the renderer's upload batch; tests set their own.
struct Env
{
    uint32_t (*call)(win32::WinApplication* app, x86::CPU& cpu, uint32_t fn, std::initializer_list<uint32_t> args);
    void (*batch)(bool begin);
};
extern Env g_env;

// Levels queued: game thread.
extern bool g_pending;
// Under a loading screen: textures made whole, as the game makes them.
extern bool g_atOnce;

// A read service call: lane true for free roam's car loads, whose levels the lane writes.
struct Read
{
    explicit Read(bool lane);
    ~Read();
    bool outer;
};

// 0x5CE170 in 0x494A50's loop: true: made, its levels queued.
bool create(win32::WinApplication* app, x86::CPU& cpu);

// Around 0x494C10 (data, record, owner) in a car read: what its end resolves to textures it queued.
struct Section
{
    Section(const x86::CPU& cpu, bool car);
    ~Section();
    uint32_t data, pack, serial;
    bool own;                                           // in the lane's read, of a car type only our loads want
    Section* outer;
    std::vector<uint32_t> solids;                       // car: solid packs and their change counts
};
// After it: queued textures used elsewhere now are written.
void sectionEnd(win32::WinApplication* app, x86::CPU& cpu, const Section& section);

// A car's load begins.
void load();
// A car read made this solid pack.
void solidMade(uint32_t pack);
// Solid packs in [from, from + bytes) are unloaded.
void solidsGone(uint32_t from, uint32_t bytes);

// The current level's bytes left.
uint32_t next();
// At most this many of them copied; the level unlocked once done.
uint32_t write(win32::WinApplication* app, x86::CPU& cpu, uint32_t most);
// Every queued level written now.
enum Why { WhyUnload, WhyFree, WhyAgain, WhyReferred, WhyWorld, WhyKinds };
void flush(win32::WinApplication* app, x86::CPU& cpu, Why why);
// Before 0x5CE170 on this texture record.
void creating(win32::WinApplication* app, x86::CPU& cpu, uint32_t info);
// Before the guest frees block p.
void freeing(win32::WinApplication* app, x86::CPU& cpu, uint32_t p);

struct Stats
{
    uint32_t textures, levels, levelBytes, flushed[WhyKinds], flushedLevels, lost, checked, differ, refused, own, others;
};
const Stats& stats();

}}

#endif
