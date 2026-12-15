#ifndef UG2_BVF_GUEST_H_
#define UG2_BVF_GUEST_H_

// Game-side helpers of the Stage 6 links (bvf_*link.cpp): guest calls, game addresses, the shared state.

#include "bvf.h"
#include "bvf_settings.h"

#include <lib/guest.h>
#include <lib/winapp.h>
#include <native.h>
#include <recomp.h>

#include <initializer_list>
#include <string>

namespace ug2 { namespace bvf {

typedef x86::reg32 reg32;
typedef void (*Guest)(win32::WinApplication*, x86::CPU&);

// The game's places the features read.
const reg32 Career = 0x85ad40, CurrentStage = 0x862838, GameMode = 0x850078, ProfileName = 0x83a9e0;
const reg32 CareerSlots = 0x8406e4, CurrentSlotHash = 0x863480, Cash = 0x861e74;
const reg32 CarTypeTable = 0x8a1ccc, CarTypeSize = 0x890;
const reg32 LanguageEntries = 0x8383d8, LanguageCount = 0x8383d0;
const reg32 Inbox = 0x860a60;
const reg32 ChallengeState = 0x85b940;      // +8: the world challenge running, +0x11C its step
const reg32 ChallengeList = 0x861e88;       // 32 active world challenges
const reg32 WorldChallenges = 0x838424, WorldChallengeCount = 0x838420;
const reg32 Showcases = 0x83840c, ShowcaseCount = 0x838408;
const reg32 Strings = 0x838428, StringsSize = 0x83842c;
const reg32 FeManager = 0x8384c4;

// Keeps ebx, esi, edi, ebp across guest calls, as the code around a native expects.
class Kept
{
public:
    explicit Kept(x86::CPU& cpu) : m_cpu(cpu), m_ebx(cpu.ebx), m_esi(cpu.esi), m_edi(cpu.edi), m_ebp(cpu.ebp) {}
    ~Kept()
    {
        m_cpu.ebx = m_ebx;
        m_cpu.esi = m_esi;
        m_cpu.edi = m_edi;
        m_cpu.ebp = m_ebp;
    }

private:
    x86::CPU& m_cpu;
    const reg32 m_ebx, m_esi, m_edi, m_ebp;
};

// A guest function by address: ecx = self, stack words pushed right to left; false on terminate. eax holds the result.
inline bool call(win32::WinApplication* app, x86::CPU& cpu, reg32 address, std::initializer_list<reg32> words,
                 reg32 self = 0)
{
    const Kept kept(cpu);
    const reg32 saved = cpu.esp;
    for (const reg32* w = words.end(); w != words.begin();)
    {
        cpu.esp -= 4;
        rc::st32(cpu.esp, *--w);
    }
    cpu.ecx = self;
    ::native::callGuest(app, cpu, address);
    cpu.esp = saved;
    return !cpu.terminate;
}

inline uint32_t stringHash(const std::string& text)
{
    uint32_t h = 0xffffffff;
    for (unsigned char c : text)
        h = h * 33 + c;
    return h;
}

inline std::string guestString(reg32 address, size_t max = 512)
{
    std::string text;
    if (!address)
        return text;
    for (; text.size() < max; ++address)
    {
        const char c = char(rc::ld8(address));
        if (!c)
            break;
        text += c;
    }
    return text;
}

inline uint8_t* host(reg32 address)
{
    return rc::host(address);
}

// The Stage 6 features' settings (bvf::Settings).
inline const Stage6& stage6() { return settings().stage6; }
bool running();                 // the mod is on and a Stage 6 feature with it
void log(const char* format, ...) __attribute__((format(printf, 1, 2)));
// <data folder>/BayviewForever.
const std::string& root();
std::string profile();
// The game's language index (0 English .. 7 Danish), -1 unknown.
int language();
// A copy of text in guest memory that lives until the next call with the same slot (0-15).
reg32 guestText(int slot, const std::string& text);
reg32 textAddress(int slot);
// Guest scratch memory of bytes, by slot (0-3), 16-byte aligned, at most 0x2000 bytes.
reg32 scratch(int slot);
bool careerMode();
// Current stage 6, or the game's Career_IsFinished.
bool careerFinished(win32::WinApplication* app, x86::CPU& cpu);
// The garage slot the career drives, -1 for none.
int currentSlot();
reg32 slotAddress(int n);
// The car type entry of a model hash (0x610130), 0 if not in play.
reg32 carType(win32::WinApplication* app, x86::CPU& cpu, uint32_t model);
std::string carName(uint32_t model);
// A language table entry's text pointer slot, 0 if the table lacks the hash.
reg32 languageEntry(uint32_t hash);
std::string localized(win32::WinApplication* app, x86::CPU& cpu, uint32_t hash);
// Takes an SMS record out of the inbox; true if it was there.
bool inboxRemove(reg32 record);
bool inboxHas(reg32 record);
// Puts a world challenge into the active list: 1 added, 0 there already, -1 full.
int addActiveChallenge(reg32 challenge);
reg32 runningChallenge();

// Links of each feature.
void endlessAfterRebuild(win32::WinApplication* app, x86::CPU& cpu);
void garageConfigure(win32::WinApplication& app);
void garageAfterProfileLoad();
void coversConfigure(win32::WinApplication& app);
void coversAfterRebuild(win32::WinApplication* app, x86::CPU& cpu);
void uniquesAfterRebuild(win32::WinApplication* app, x86::CPU& cpu);
void uniquesAfterProfileLoad();
void coversAfterProfileLoad();
void uniquesEnterShop(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop);

}}

#endif /* !UG2_BVF_GUEST_H_ */
