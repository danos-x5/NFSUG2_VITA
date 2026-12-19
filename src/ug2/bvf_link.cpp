// Bayview Forever's Stage 6 features joined to the game: start-up, the shared helpers of bvf_guest.h and Endless
// Career's hooks (Career_RebuildActiveEvents, Career_OnRaceWon, RaceSession_Init).
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_link.h"
#include "bvf_endless.h"
#include "bvf_guest.h"
#include "bvf_store.h"
#include "bvf_tracks.h"

#include <lib/file.h>
#include <lib/memmap.h>
#include <native/common.h>
#include <platform/log.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <map>
#include <memory>

namespace ug2
{

void sub_527d30_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_532ea0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_541420(win32::WinApplication* app, x86::CPU& cpu);

namespace bvf
{

bool endlessHooks = false, garageHooks = false;

namespace
{

const reg32 Races = 0x8383e0, RaceCount = 0x8383e4, TrackInfos = 0x883da0, TrackInfoCount = 0x883da4;
const reg32 Pickups = 0x838430, PickupCount = 0x838434;
const reg32 ActiveEvents = 0x861f08, EventList = Career + 0x7148, Stage5Data = Career + 0x78ec;
const reg32 CurrentCarBought = 0x86347d;
const reg32 IsFinished = 0x513880, FindTrigger = 0x4ffc50, NextTrigger = 0x5d9c70, Triggers = 0x88f298;
const reg32 AddActive = 0x5007a0, BuildLivePickups = 0x5141b0, FindCarType = 0x610130;
const reg32 LanguageIds = 0x7f7020, LanguageIdsEnd = 0x7f70d0, CurrentLanguage = 0x7f70d0;
const reg32 PickupTriggerMask = 1u << 19;

bool s_running = false;
std::string s_root;
win32::MemMap* s_block = nullptr;
const reg32 TextSlots = 16, TextBytes = 0x1000, ScratchSlots = 4, ScratchBytes = 0x2000;

std::unique_ptr<endless::Endless> s_endless;
bool s_endlessTried = false;
reg32 s_raceBase = 0;
win32::WinApplication* s_app = nullptr;
x86::CPU* s_cpu = nullptr;
std::map<uint32_t, std::pair<float, float>> s_pickupSpots;

bool readHostFile(const std::string& guestPath, std::string* data)
{
    return store::readFile(win32::File::hostPath(guestPath.c_str(), true), data);
}

std::vector<tracks::Variant> deriveVariants()
{
    std::vector<tracks::Info> infos;
    const reg32 table = rc::ld32(TrackInfos);
    const int count = int32_t(rc::ld32(TrackInfoCount));
    for (int i = 0; table && i < count && i < 1000; ++i)
        infos.push_back(tracks::readInfo(host(table + i * reg32(tracks::InfoSize))));
    tracks::StartLines lines;
    std::vector<std::string> regions;
    for (const tracks::Info& i : infos)
        if (tracks::familyOf(i) >= 0 && std::find(regions.begin(), regions.end(), i.region) == regions.end())
            regions.push_back(i.region);
    for (const std::string& region : regions)
    {
        std::string data;
        if (readHostFile("C:\\TRACKS\\ROUTES" + region + "\\TrackPosMarkersAll.bin", &data))
            tracks::addStartLines(reinterpret_cast<const uint8_t*>(data.data()), data.size(), &lines);
        else
            log("Endless Career: no start lines for %s", region.c_str());
    }
    std::vector<tracks::Variant> out = tracks::variants(infos, lines);
    int perDistrict[5] = {};
    for (const tracks::Variant& v : out)
        ++perDistrict[v.district];
    log("Endless Career: %u track variants from %d track records (by district %d %d %d %d %d)", unsigned(out.size()),
        count, perDistrict[0], perDistrict[1], perDistrict[2], perDistrict[3], perDistrict[4]);
    return out;
}

bool markerPosition(uint32_t hash, float* x, float* y)
{
    if (!call(s_app, *s_cpu, FindTrigger, { hash }) || !s_cpu->eax)
        return false;
    const reg32 trigger = s_cpu->eax;
    *x = rc::ldf32(trigger + 4);
    *y = rc::ldf32(trigger + 8);
    return true;
}

bool pickupPosition(uint32_t hash, float* x, float* y)
{
    const auto known = s_pickupSpots.find(hash);
    if (known == s_pickupSpots.end())
    {
        reg32 trigger = 0;
        for (int guard = 0; guard < 4096; ++guard)
        {
            if (!call(s_app, *s_cpu, NextTrigger, { 0, PickupTriggerMask, trigger }, Triggers) || !s_cpu->eax)
                return false;
            trigger = s_cpu->eax;
            s_pickupSpots[rc::ld32(trigger + 0x30)] = std::make_pair(rc::ldf32(trigger + 4), rc::ldf32(trigger + 8));
            if (rc::ld32(trigger + 0x30) == hash)
                break;
        }
    }
    const auto found = s_pickupSpots.find(hash);
    if (found == s_pickupSpots.end())
        return false;
    *x = found->second.first;
    *y = found->second.second;
    return true;
}

endless::Endless* endlessCareer()
{
    if (s_endless || s_endlessTried)
        return s_endless.get();
    const reg32 races = rc::ld32(Races), strings = rc::ld32(Strings);
    const int count = int32_t(rc::ld32(RaceCount)), size = int32_t(rc::ld32(StringsSize));
    if (!races || count <= 0 || !strings || size <= 0 || !rc::ld32(TrackInfos))
        return nullptr;
    s_endlessTried = true;
    endless::Game game;
    game.markerPosition = markerPosition;
    game.pickupPosition = pickupPosition;
    game.rebuildLivePickups = []() {
        s_cpu->ecx = Career;
        call(s_app, *s_cpu, BuildLivePickups, {}, Career);
    };
    game.log = [](const std::string& line) { log("Endless Career: %s", line.c_str()); };
    std::unique_ptr<endless::Endless> e(new endless::Endless(stage6(), deriveVariants(), game,
                                                             uint32_t(time(nullptr)) ^ 0x9e3779b9u));
    e->setRoot(s_root);
    if (!e->setRaces(host(races), count, reinterpret_cast<const char*>(host(strings)), size))
        return nullptr;
    e->setPickups(host(rc::ld32(Pickups)), int32_t(rc::ld32(PickupCount)));
    s_raceBase = races;
    s_endless = std::move(e);
    return s_endless.get();
}

// The game's SUV test for the career's car (EventList_PickRandomCandidate).
bool currentCarIsSuv(win32::WinApplication* app, x86::CPU& cpu)
{
    const int n = currentSlot();
    if (!rc::ld8(CurrentCarBought) || n < 0)
        return false;
    const reg32 type = carType(app, cpu, rc::ld32(slotAddress(n) + 0x20));
    return type && rc::ld8(type + 0x88a) != 0;
}

}

bool running()
{
    return s_running;
}

void log(const char* format, ...)
{
    char line[600];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    pf::logInfo("bvf: %s", line);
}

const std::string& root()
{
    return s_root;
}

std::string profile()
{
    return guestString(ProfileName, 32);
}

int language()
{
    const reg32 id = rc::ld32(CurrentLanguage);
    for (reg32 e = LanguageIds; e < LanguageIdsEnd; e += 16)
        if (rc::ld32(e) == id)
            return int((e - LanguageIds) / 16);
    return -1;
}

reg32 textAddress(int slot)
{
    return s_block && slot >= 0 && slot < int(TextSlots) ? s_block->getBlockStart() + reg32(slot) * TextBytes : 0;
}

reg32 guestText(int slot, const std::string& text)
{
    const reg32 at = textAddress(slot);
    if (!at)
        return 0;
    const size_t n = std::min<size_t>(text.size(), TextBytes - 1);
    for (size_t i = 0; i < n; ++i)
        rc::st8(at + reg32(i), uint8_t(text[i]));
    rc::st8(at + reg32(n), 0);
    return at;
}

reg32 scratch(int slot)
{
    if (!s_block || slot < 0 || slot >= int(ScratchSlots))
        return 0;
    return s_block->getBlockStart() + TextSlots * TextBytes + reg32(slot) * ScratchBytes;
}

bool careerMode()
{
    return int32_t(rc::ld32(GameMode)) == 1;
}

bool careerFinished(win32::WinApplication* app, x86::CPU& cpu)
{
    if (int32_t(rc::ld32(CurrentStage)) >= 6)
        return true;
    const reg32 stage5 = rc::ld32(Stage5Data);
    return stage5 && call(app, cpu, IsFinished, {}, Career) && (cpu.eax & 0xff);
}

reg32 slotAddress(int n)
{
    return CareerSlots + reg32(n) * 0x7f8;
}

int currentSlot()
{
    const reg32 handle = rc::ld32(CurrentSlotHash);
    for (int n = 0; n < 5; ++n)
        if (rc::ld32(slotAddress(n) + 8) == handle && rc::ld8(slotAddress(n) + 0x7f5))
            return n;
    return -1;
}

reg32 carType(win32::WinApplication* app, x86::CPU& cpu, uint32_t model)
{
    return model && call(app, cpu, FindCarType, { model }) ? cpu.eax : 0;
}

std::string carName(uint32_t model)
{
    const reg32 table = rc::ld32(CarTypeTable);
    const reg32 count = table ? (rc::ld32(table - 0xc) - 8) / CarTypeSize : 0;
    for (reg32 i = 0; i < count && i < 1024; ++i)
        if (rc::ld32(table + i * CarTypeSize + 0xd0) == model)
            return guestString(table + i * CarTypeSize, 32);
    return "unknown";
}

reg32 languageEntry(uint32_t hash)
{
    const reg32 table = rc::ld32(LanguageEntries);
    const int count = int32_t(rc::ld32(LanguageCount));
    for (int i = 0; table && i < count && i < 100000; ++i)
        if (rc::ld32(table + reg32(i) * 8) == hash)
            return table + reg32(i) * 8 + 4;
    return 0;
}

std::string localized(win32::WinApplication* app, x86::CPU& cpu, uint32_t hash)
{
    (void)app;
    (void)cpu;
    const reg32 entry = languageEntry(hash);
    return entry ? guestString(rc::ld32(entry), 4096) : std::string();
}

bool inboxHas(reg32 record)
{
    const int count = int32_t(rc::ld32(Inbox + 0x1400));
    for (int i = 0; i < count && i < 0x100; ++i)
        if (rc::ld32(Inbox + reg32(i) * 0x14) == record)
            return true;
    return false;
}

bool inboxRemove(reg32 record)
{
    const int count = int32_t(rc::ld32(Inbox + 0x1400));
    if (count < 0 || count > 0x100)
        return false;
    for (int i = 0; i < count; ++i)
    {
        const reg32 e = Inbox + reg32(i) * 0x14;
        if (rc::ld32(e) != record)
            continue;
        if (!rc::ld8(e + 4))
            rc::st32(Inbox + 0x1404, rc::ld32(Inbox + 0x1404) - 1);
        memmove(host(e), host(e + 0x14), size_t(count - i - 1) * 0x14);
        memset(host(Inbox + reg32(count - 1) * 0x14), 0, 0x14);
        rc::st32(Inbox + 0x1400, reg32(count - 1));
        return true;
    }
    return false;
}

int addActiveChallenge(reg32 challenge)
{
    int free = -1;
    for (int k = 0; k < 32; ++k)
    {
        const reg32 at = rc::ld32(ChallengeList + reg32(k) * 4);
        if (at == challenge)
            return 0;
        if (!at && free < 0)
            free = k;
    }
    if (free < 0)
        return -1;
    rc::st32(ChallengeList + reg32(free) * 4, challenge);
    return 1;
}

reg32 runningChallenge()
{
    return rc::ld32(ChallengeState + 8);
}

void endlessAfterRebuild(win32::WinApplication* app, x86::CPU& cpu)
{
    s_app = app;
    s_cpu = &cpu;
    endless::Endless* e = stage6().endlessCareer ? endlessCareer() : nullptr;
    if (e)
    {
        const bool finished = rc::ld32(Stage5Data) && call(app, cpu, IsFinished, {}, Career) && (cpu.eax & 0xff);
        const std::vector<int> add = e->afterRebuild(host(Career), profile(), finished, currentCarIsSuv(app, cpu),
                                                     !endlessCareerActive());
        for (int r : add)
        {
            const reg32 race = s_raceBase + reg32(r) * reg32(endless::race::Size);
            bool present = false;
            for (int j = 0; j < 64; ++j)
                present |= rc::ld32(ActiveEvents + reg32(j) * 4) == race;
            if (!present)
                call(app, cpu, AddActive, { race }, EventList);
        }
    }
    if (onlineSession() && !stage6().challengesOnline)
        return;
    if (stage6().uniqueParts)
        uniquesAfterRebuild(app, cpu);
    if (stage6().covers)
        coversAfterRebuild(app, cpu);
}

void startStage6(win32::WinApplication& app)
{
    const Stage6& s = stage6();
    s_running = settings().enabled && (s.virtualGarage || s.endlessCareer || s.covers || s.uniqueParts);
    if (!s_running)
        return;
    s_root = dataPath("x");
    s_root.resize(s_root.size() - 2);
    s_block = new win32::MemMap(TextSlots * TextBytes + ScratchSlots * ScratchBytes);
    endlessHooks = s.endlessCareer;
    garageHooks = s.virtualGarage;
    log("Virtual Garage %s, Endless Career %s, Covers %s, Unique Parts %s; files in %s", s.virtualGarage ? "on" : "off",
        s.endlessCareer ? "on" : "off", s.covers ? "on" : "off", s.uniqueParts ? "on" : "off", s_root.c_str());
    garageConfigure(app);
    coversConfigure(app);
    if (s.uniqueParts && !s.raceToShop)
        addShopHooks(uniquesEnterShop, nullptr);
}

void afterProfileLoad()
{
    if (!s_running)
        return;
    garageAfterProfileLoad();
    coversAfterProfileLoad();
    uniquesAfterProfileLoad();
}

}

namespace native
{

using bvf::reg32;

// Career_RebuildActiveEvents (fastcall: career).
void sub_527d30(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 career = cpu.ecx;
    sub_527d30_guest(app, cpu);
    // Bayview Forever 0.2.9 [Features] EndlessCareer: after the game's rebuild, Stage 6 races and challenges
    if (!cpu.terminate && bvf::endlessHooks && career == bvf::Career)
    {
        const bvf::Kept kept(cpu);
        const reg32 eax = cpu.eax, edx = cpu.edx;
        bvf::endlessAfterRebuild(app, cpu);
        cpu.eax = eax;
        cpu.edx = edx;
    }
}

// RaceSession_Init (thiscall: session, race; ret 4).
void sub_532ea0(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 session = cpu.ecx, race = argument(cpu, 0);
    sub_532ea0_guest(app, cpu);
    // Bayview Forever 0.2.9 [Features] EndlessCareer: a Stage 6 race is a fresh race, not a replay
    if (cpu.terminate || !bvf::endlessHooks || session != bvf::Career + bvf::endless::career::Session || !bvf::s_endless
        || race < bvf::s_raceBase)
        return;
    const reg32 index = (race - bvf::s_raceBase) / reg32(bvf::endless::race::Size);
    if (bvf::s_endless->sessionStarted(int(index), bvf::host(session)))
        bvf::log("Endless Career: a Stage 6 race starts as a fresh race");
}

// Career_OnRaceWon (thiscall: career, race key; ret 4), from the race result and 0x541680.
void bvfRaceWon(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 career = cpu.ecx, key = argument(cpu, 0);
    // Bayview Forever 0.2.9 [Features] EndlessCareer: a won Stage 6 race is replaced in its district
    const bool ours = career == bvf::Career && bvf::s_endless && bvf::s_endless->beforeRaceWon(key);
    sub_541420(app, cpu);
    if (ours && !cpu.terminate)
    {
        const bvf::Kept kept(cpu);
        bvf::s_app = app;
        bvf::s_cpu = &cpu;
        bvf::s_endless->afterRaceWon(bvf::host(bvf::Career));
    }
}

}

}
