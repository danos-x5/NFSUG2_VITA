// Stage 6 covers and unique parts joined to the game: wins counted per car, the game's own cover and unique part
// challenges put back on the map, the cover archive and its viewer.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_covers.h"
#include "bvf_guest.h"
#include "bvf_store.h"
#include "bvf_texts.h"
#include "bvf_uniques.h"

#include <lib/file.h>
#include <native/common.h>

#include <algorithm>
#include <cstring>

namespace ug2
{

void sub_54c940_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_501150_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_533680_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_541210_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_541320_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_521430_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_5419c0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace bvf
{

namespace
{

const reg32 RebuildMarkers = 0x533310, VisualRating = 0x528410, StageRecords = 0x862018, CurrentDesc = 0x837fd8;
const reg32 SmsTable = 0x838454, SmsCount = 0x838450, FindSms = 0x501310, SendDvdSms = 0x5299b0,
            QueueChallengeSms = 0x5338c0;
const reg32 ViewerNotify = 0x565b50, ScreenCap = 0x832dac, CapUpload = 0x488b10;
const uint32_t ViewerOpen = 0x35f8620b, LoadOk = 0x42317a19, LoadFailed = 0x2b46fe08, Tick = 0xc98356ba,
               PadBack = 0x911ab364, CounterObject = 0x47ff4e7c, BackObject = 0xb8a7c6d0, BackText = 0x001335f0;
const reg32 GetCarTypeIndex = 0x503ae0, PartDb = 0x8a2b68, FirstPart = 0x61ba30;
const reg32 ActiveEvents = 0x861f08;
const reg32 DeclinedReturn = 0x561793, PickedReturn = 0x561875;
enum { TextCounter = 11, TextFormat = 12 };

covers::State s_covers;
uniques::State s_uniques;
win32::MethodPtr s_viewerNotify;
int s_granted = -1;

// ---- Game tables --------------------------------------------------------------------------------------------------

std::vector<covers::Showcase> showcases(reg32* table = nullptr)
{
    std::vector<covers::Showcase> out;
    const reg32 t = rc::ld32(Showcases);
    const int count = int32_t(rc::ld32(ShowcaseCount));
    for (int i = 0; t && i < count && i < 64; ++i)
        out.push_back(covers::Showcase{ rc::ld32(t + reg32(i) * 0x40 + 0x20),
                                        covers::kindOf(rc::ld8(t + reg32(i) * 0x40 + 0x24)) });
    if (table)
        *table = t;
    return out;
}

int showcaseIndex(reg32 field, uint32_t value)
{
    reg32 t;
    const std::vector<covers::Showcase> list = showcases(&t);
    for (size_t i = 0; i < list.size(); ++i)
        if (rc::ld32(t + reg32(i) * 0x40 + field) == value)
            return int(i);
    return -1;
}

std::vector<reg32> challenges(uint8_t type)
{
    std::vector<reg32> out;
    const reg32 t = rc::ld32(WorldChallenges);
    const int count = int32_t(rc::ld32(WorldChallengeCount));
    for (int i = 0; t && i < count && i < 1000; ++i)
        if (rc::ld8(t + reg32(i) * 0x18 + 0x14) == type)
            out.push_back(t + reg32(i) * 0x18);
    return out;
}

reg32 magazineChallenge(uint32_t showcaseKey)
{
    for (reg32 c : challenges(4))
        if (rc::ld32(c + 0xc) == showcaseKey)
            return c;
    return 0;
}

std::string gameString(reg32 offset)
{
    return guestString(rc::ld32(Strings) + (offset & 0xffff), 64);
}

uint32_t currentModel()
{
    const int n = currentSlot();
    return n >= 0 ? rc::ld32(slotAddress(n) + 0x20) : 0;
}

void rebuildMarkers(win32::WinApplication* app, x86::CPU& cpu)
{
    call(app, cpu, RebuildMarkers, {}, Career);
}

// Rachel's stock message for a challenge, sent again.
void sendChallengeMessage(win32::WinApplication* app, x86::CPU& cpu, reg32 challenge)
{
    if (!call(app, cpu, FindSms, { rc::ld32(challenge + 8) }) || !cpu.eax)
        return;
    const reg32 record = cpu.eax;
    inboxRemove(record);
    call(app, cpu, QueueChallengeSms, { challenge }, Inbox);
    log("Stage 6: Rachel's message %s", inboxHas(record) ? "sent" : "not delivered (inbox full?)");
}

// ---- Covers -------------------------------------------------------------------------------------------------------

std::string coversFolder(const std::string& name)
{
    return root() + "/cover-archive/" + name;
}

bool coversState()
{
    const std::string name = profile();
    if (!store::rawNameOk(name))
        return false;
    if (name != s_covers.profile)
    {
        std::string text;
        store::readFile(coversFolder(name) + "/covers-state.txt", &text);
        s_covers.parse(text);
        s_covers.profile = name;
    }
    return true;
}

void saveCovers()
{
    if (!s_covers.profile.empty()
        && !store::writeFile(coversFolder(s_covers.profile) + "/covers-state.txt", s_covers.text(carName)))
        log("Covers: could not write covers-state.txt");
}

bool usesChallenge(uint32_t key, int kind)
{
    return stage6().magazineChallenge && kind == 1 && magazineChallenge(key);
}

void sendCoverMessage(win32::WinApplication* app, x86::CPU& cpu, int index)
{
    const std::vector<covers::Showcase> list = showcases();
    const std::string name = covers::coverName(list, index);
    if (name.empty())
        return;
    if (list[index].kind == 2)
    {
        const int n = atoi(name.c_str() + 4);
        const reg32 t = rc::ld32(SmsTable);
        const int count = int32_t(rc::ld32(SmsCount));
        for (int i = 0; t && i < count && i < 1000; ++i)
        {
            const reg32 r = t + reg32(i) * 0x14;
            if (rc::ld8(r + 2) == 0x0e && int32_t(rc::ld32(r + 8)) == n)
            {
                inboxRemove(r);
                call(app, cpu, SendDvdSms, { reg32(n) }, Inbox);
                log("Covers: Rachel's message for %s %s", name.c_str(), inboxHas(r) ? "sent" : "not delivered");
                return;
            }
        }
    }
    else if (const reg32 c = magazineChallenge(list[index].key))
        sendChallengeMessage(app, cpu, c);
}

void coverWon(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!careerFinished(app, cpu) || !coversState())
        return;
    const uint32_t model = currentModel();
    if (!model)
        return;
    const int wins = s_covers.addWin(model);
    const std::vector<covers::Showcase> list = showcases();
    const Stage6& s = stage6();
    const int dvd = s.dvdEvery > 0 && wins % s.dvdEvery == 0 ? s_covers.earn(2, model, list, s.maxWaiting) : -1;
    const int magazine = s.magazineEvery > 0 && wins % s.magazineEvery == 0 ? s_covers.earn(1, model, list, s.maxWaiting)
                                                                             : -1;
    log("Covers: race won with the %s, %d wins after the career%s%s", carName(model).c_str(), wins,
        dvd >= 0 ? ", earned " : "", dvd >= 0 ? covers::coverName(list, dvd).c_str() : "");
    if (magazine >= 0)
        log("Covers: earned %s for the %s", covers::coverName(list, magazine).c_str(), carName(model).c_str());
    saveCovers();
    if (dvd < 0 && magazine < 0)
        return;
    rebuildMarkers(app, cpu);
    if (s.coverMessage)
    {
        if (dvd >= 0)
            sendCoverMessage(app, cpu, dvd);
        if (magazine >= 0)
            sendCoverMessage(app, cpu, magazine);
    }
}

// The viewer's versions of the cover on screen.
struct Viewer
{
    reg32 screen = 0;
    uint32_t desc = 0;
    bool ready = false;
    std::string cover;
    std::vector<std::string> versions;
    int current = -1, at = -1;
    uint32_t lastBits[8] = {};
    bool primed = false;
};
Viewer s_viewer;

std::string pictureFile(const std::string& name, const std::string& cover)
{
    const std::string folder = name + " " + cover;
    return win32::File::hostPath(("C:\\save\\NFS Underground 2\\" + folder + "\\" + folder).c_str());
}

// Archives the game's picture of the cover if it is new, then lists every version, oldest first.
void prepareCover(const std::string& name, const std::string& cover)
{
    s_viewer.versions.clear();
    s_viewer.current = s_viewer.at = -1;
    const std::string folder = coversFolder(name) + "/" + cover;
    std::string game;
    const bool haveGame = store::readFile(pictureFile(name, cover), &game) && covers::validPicture(game);
    const std::vector<int> numbers = covers::archiveNumbers(store::list(folder));
    for (int n : numbers)
    {
        char file[16];
        snprintf(file, sizeof(file), "/%03d.cover", n);
        s_viewer.versions.push_back(folder + file);
        std::string head;
        if (haveGame && s_viewer.current < 0 && store::readFile(s_viewer.versions.back(), &head) && head.size() >= 0x1c
            && !memcmp(head.data() + 0x10, game.data() + 0x10, 12))
            s_viewer.current = int(s_viewer.versions.size() - 1);
    }
    if (haveGame && s_viewer.current < 0)
    {
        char file[16];
        snprintf(file, sizeof(file), "/%03d.cover", numbers.empty() ? 1 : numbers.back() + 1);
        if (store::writeFile(folder + file, game))
        {
            s_viewer.versions.push_back(folder + file);
            s_viewer.current = int(s_viewer.versions.size() - 1);
            log("Covers: archived %s%s", cover.c_str(), file);
        }
    }
    s_viewer.at = s_viewer.current;
}

bool showVersion(win32::WinApplication* app, x86::CPU& cpu, int i)
{
    std::string data;
    const reg32 buffer = rc::ld32(ScreenCap + 8);
    if (!buffer || !rc::ld32(ScreenCap + 0xc) || !store::readFile(s_viewer.versions[i], &data)
        || !covers::validPicture(data))
        return false;
    memcpy(host(buffer), data.data() + covers::FileHeader, covers::PictureBytes);
    call(app, cpu, CapUpload, {}, ScreenCap);
    return true;
}

void showCounter(win32::WinApplication* app, x86::CPU& cpu, reg32 screen)
{
    const int counter = stage6().counter;
    if (!counter || s_viewer.versions.size() <= 1 || s_viewer.at < 0)
        return;
    if (!call(app, cpu, 0x5379c0, { rc::ld32(screen + 4), counter == 2 ? BackObject : CounterObject }) || !cpu.eax
        || rc::ld32(cpu.eax + 0x18) != 2)
        return;
    const reg32 object = cpu.eax;
    const Texts& t = texts(language());
    char text[160];
    if (counter == 2)
        snprintf(text, sizeof(text), " ^ %s ^%s %d/%u  %s", localized(app, cpu, BackText).c_str(), t.photo,
                 s_viewer.at + 1, unsigned(s_viewer.versions.size()), t.upDown);
    else
        snprintf(text, sizeof(text), "%s %d/%u  %s", t.photo, s_viewer.at + 1, unsigned(s_viewer.versions.size()),
                 t.upDown);
    call(app, cpu, 0x535fe0, { guestText(TextCounter, text) }, object);
    rc::st32(object + 0x1c, rc::ld32(object + 0x1c) | 2);
}

int padStep()
{
    const reg32 manager = rc::ld32(FeManager);
    const reg32 feng = manager ? rc::ld32(manager + 8) : 0;
    if (!feng)
        return 0;
    const reg32 pads = rc::ld32(feng + 8), count = std::min<reg32>(rc::ld32(feng + 0xd4), 8);
    int step = 0;
    for (reg32 i = 0; pads && i < count; ++i)
    {
        const reg32 bits = rc::ld32(pads + i * 0x88 + 4);
        const reg32 pressed = s_viewer.primed ? bits & ~s_viewer.lastBits[i] : 0;
        s_viewer.lastBits[i] = bits;
        if (pressed & 1)
            step = -1;
        if (pressed & 2)
            step = 1;
    }
    s_viewer.primed = true;
    return step;
}

// The cover viewer's Notify (thiscall: screen, message, a, b, c; ret 0x10). [Covers.Viewer]: UP/DOWN browse versions.
void viewerNotify(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx, message = native::argument(cpu, 0);
    s_viewerNotify(app, cpu);
    if (cpu.terminate)
        return;
    const Kept kept(cpu);
    if (message == ViewerOpen)
    {
        const uint32_t desc = rc::ld32(CurrentDesc);
        if (screen == s_viewer.screen && desc == s_viewer.desc && s_viewer.ready)
            return;
        s_viewer.screen = screen;
        s_viewer.desc = desc;
        s_viewer.ready = s_viewer.primed = false;
        s_viewer.versions.clear();
        s_viewer.cover = covers::coverName(showcases(), showcaseIndex(0x28, desc));
        if (!s_viewer.cover.empty() && store::rawNameOk(profile()))
            prepareCover(profile(), s_viewer.cover);
    }
    else if (message == LoadOk && screen == s_viewer.screen)
    {
        s_viewer.ready = true;
        s_viewer.at = s_viewer.current;
        showCounter(app, cpu, screen);
    }
    else if ((message == LoadFailed || message == PadBack) && screen == s_viewer.screen)
        s_viewer.ready = false;
    else if (message == Tick && screen == s_viewer.screen && s_viewer.ready && rc::ld8(screen + 0x50)
             && rc::ld8(screen + 0x51))
    {
        const int step = padStep();
        const int count = int(s_viewer.versions.size());
        if (!step || count <= 1)
            return;
        int at = s_viewer.at < 0 ? (step < 0 ? 0 : count - 1) : s_viewer.at;
        for (int tries = 0; tries < count; ++tries)
        {
            at = (at + step + count) % count;
            if (showVersion(app, cpu, at))
            {
                s_viewer.at = at;
                showCounter(app, cpu, screen);
                return;
            }
        }
    }
}

// ---- Unique parts -------------------------------------------------------------------------------------------------

std::string uniquesFile(const std::string& name)
{
    return root() + "/endless-career/" + name + "/unique-parts.txt";
}

bool uniquesState()
{
    const std::string name = profile();
    if (!store::rawNameOk(name))
        return false;
    if (name != s_uniques.profile)
    {
        std::string text;
        store::readFile(uniquesFile(name), &text);
        s_uniques.parse(text, stage6().outrunsPerPart);
        s_uniques.profile = name;
    }
    return true;
}

void saveUniques()
{
    if (!s_uniques.profile.empty() && !store::writeFile(uniquesFile(s_uniques.profile), s_uniques.text(carName)))
        log("Unique Parts: could not write unique-parts.txt");
}

void flags(reg32 slot, bool has[uniques::Categories])
{
    for (int c = 0; c < uniques::Categories; ++c)
        has[c] = slot && rc::ld32(slot + 0x2f4 + reg32(c) * 4) != 0;
}

reg32 pickPerformance(reg32 slot)
{
    const std::vector<reg32> list = challenges(uniques::TypePerformance);
    std::vector<const uint8_t*> parts;
    for (reg32 c : list)
        parts.push_back(host(c + 0x15));
    bool has[uniques::Categories];
    flags(slot, has);
    const int i = uniques::pickPerformance(parts, has);
    return i < 0 ? 0 : list[i];
}

reg32 visualChallenge(int kind)
{
    for (reg32 c : challenges(uniques::TypeVisual))
        if (uniques::visualKindOf(rc::ld8(c + 0x15)) == kind)
            return c;
    return 0;
}

bool carHasVisual(win32::WinApplication* app, x86::CPU& cpu, reg32 slot, int kind)
{
    const int partSlot = uniques::Visuals[kind].partSlot;
    if (partSlot < 0)
        return true;
    if (!call(app, cpu, GetCarTypeIndex, {}, slot) || int32_t(cpu.eax) < 0)
        return false;
    const reg32 type = cpu.eax;
    return call(app, cpu, FirstPart, { type, reg32(partSlot), 0, 4 }, PartDb) && cpu.eax != 0;
}

bool startTaken(reg32 challenge)
{
    const uint32_t trigger = stringHash(gameString(rc::ld16(challenge + 2)));
    for (int i = 0; i < 64; ++i)
    {
        const reg32 race = rc::ld32(ActiveEvents + reg32(i) * 4);
        if (race && rc::ld32(race + 0x28) == trigger)
            return true;
    }
    return false;
}

reg32 pickVisual(win32::WinApplication* app, x86::CPU& cpu, reg32 slot, int next, bool free)
{
    for (int i = 0; i < uniques::VisualKinds; ++i)
    {
        const int k = (next + i) % uniques::VisualKinds;
        const reg32 c = visualChallenge(k);
        if (c && carHasVisual(app, cpu, slot, k) && !(free && startTaken(c)))
            return c;
    }
    return 0;
}

void outrunWon(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!careerFinished(app, cpu) || !uniquesState())
        return;
    const int n = currentSlot();
    const reg32 slot = n >= 0 ? slotAddress(n) : 0;
    const uint32_t model = slot ? rc::ld32(slot + 0x20) : 0;
    if (!model)
        return;
    bool has[uniques::Categories];
    flags(slot, has);
    int missing = 0;
    for (bool h : has)
        missing += !h;
    bool visual = false;
    for (int k = 0; k < uniques::VisualKinds && !visual; ++k)
        visual = visualChallenge(k) && carHasVisual(app, cpu, slot, k);
    const int kind = s_uniques.outrunWon(model, stage6().outrunsPerPart, missing, visual);
    const int i = s_uniques.index(model, false);
    log("Unique Parts: outrun won with the %s (%d after the career)%s", carName(model).c_str(),
        i >= 0 ? s_uniques.cars[i].outruns : 0,
        kind == uniques::TypePerformance ? ", earned a performance part" : (kind ? ", earned a visual part" : ""));
    saveUniques();
    if (!kind || !stage6().raceToShop)
        return;
    rebuildMarkers(app, cpu);
    const reg32 c = kind == uniques::TypePerformance ? pickPerformance(slot)
                                                      : pickVisual(app, cpu, slot, s_uniques.cars[i].nextVisual, true);
    if (stage6().partMessage && c)
        sendChallengeMessage(app, cpu, c);
}

void pickDone(reg32 state, bool picked)
{
    const reg32 c = rc::ld32(state + 8);
    int type = 0;
    for (uint8_t t : { uniques::TypePerformance, uniques::TypeVisual })
        for (reg32 x : challenges(t))
            if (x == c)
                type = t;
    if (!type || state != ChallengeState || !uniquesState())
        return;
    const uint32_t model = currentModel();
    const int kind = uniques::visualKindOf(rc::ld8(c + 0x15));
    if (s_uniques.used(model, type, kind))
    {
        saveUniques();
        log("Unique Parts: %s with the %s (%s)", gameString(rc::ld16(c)).c_str(), carName(model).c_str(),
            picked ? "picked" : "declined");
    }
}

}

void coversConfigure(win32::WinApplication& app)
{
    if (stage6().covers)
        s_viewerNotify = app.replaceMethod(ViewerNotify, viewerNotify);
}

void coversAfterProfileLoad()
{
    s_covers.profile.clear();
}

void uniquesAfterProfileLoad()
{
    s_uniques.profile.clear();
}

void coversAfterRebuild(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!stage6().magazineChallenge || runningChallenge() || !careerFinished(app, cpu) || !coversState())
        return;
    const uint32_t model = currentModel();
    const std::vector<covers::Showcase> list = showcases();
    for (const covers::State::Cover& c : s_covers.covers)
    {
        if (!model || c.waitingFor != model)
            continue;
        const int i = showcaseIndex(0x20, c.key);
        if (i < 0 || !usesChallenge(c.key, list[i].kind))
            continue;
        if (addActiveChallenge(magazineChallenge(c.key)) < 0)
            break;
    }
}

void uniquesAfterRebuild(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!stage6().raceToShop || !careerFinished(app, cpu) || runningChallenge() || !uniquesState())
        return;
    const int n = currentSlot();
    const reg32 slot = n >= 0 ? slotAddress(n) : 0;
    const int i = slot ? s_uniques.index(rc::ld32(slot + 0x20), false) : -1;
    if (i < 0)
        return;
    const uniques::Car car = s_uniques.cars[i];
    if (car.waitingPerformance > 0)
        if (const reg32 c = pickPerformance(slot))
            addActiveChallenge(c);
    if (car.waitingVisual > 0)
        if (const reg32 c = pickVisual(app, cpu, slot, car.nextVisual, true))
            addActiveChallenge(c);
}

// Before Career_OnEnterShop (bvf::addShopHooks, as the mod chains its hook before Respawn at Garage's).
void uniquesEnterShop(win32::WinApplication* app, x86::CPU& cpu, uint32_t shop)
{
    if (!stage6().uniqueParts || !running() || stage6().raceToShop || cpu.ecx != Career || !shop || runningChallenge())
        return;
    const reg32 eax = cpu.eax, ecx = cpu.ecx, edx = cpu.edx;
    const Kept kept(cpu);
    if (careerFinished(app, cpu) && uniquesState())
    {
        const int n = currentSlot();
        const reg32 slot = n >= 0 ? slotAddress(n) : 0;
        const int i = slot ? s_uniques.index(rc::ld32(slot + 0x20), false) : -1;
        const uint32_t key = rc::ld32(shop + 0x38);
        reg32 c = 0;
        if (i >= 0 && s_uniques.cars[i].waitingPerformance > 0)
        {
            c = pickPerformance(slot);
            if (c && rc::ld32(c + 0xc) != key)
                c = 0;
        }
        for (int k = 0; !c && i >= 0 && s_uniques.cars[i].waitingVisual > 0 && k < uniques::VisualKinds; ++k)
        {
            const int kind = (s_uniques.cars[i].nextVisual + k) % uniques::VisualKinds;
            const reg32 v = visualChallenge(kind);
            if (v && carHasVisual(app, cpu, slot, kind) && rc::ld32(v + 0xc) == key)
                c = v;
        }
        if (c)
        {
            // Bayview Forever 0.2.9 [UniqueParts] RaceToShop = 0: the challenge counts as run and arrived
            rc::st8(ChallengeState, 0);
            rc::st32(ChallengeState + 4, native::bits(float(int32_t(rc::ld32(c + 0x10)))));
            rc::st32(ChallengeState + 8, c);
            rc::st32(ChallengeState + 0x11c, 1);
            log("Unique Parts: the pick screen opens in this shop");
        }
    }
    cpu.eax = eax;
    cpu.ecx = ecx;
    cpu.edx = edx;
}

}

namespace native
{

using bvf::reg32;

// Career_ApplyRaceResult (fastcall: career).
void sub_54c940(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 career = cpu.ecx;
    const bool armed = bvf::stage6().covers && bvf::running() && career == bvf::Career && rc::ld8(career + 0xd25)
                       && !rc::ld8(career + 0xd28);
    sub_54c940_guest(app, cpu);
    if (armed && !cpu.terminate && rc::ld8(career + 0xd28))
    {
        const bvf::Kept kept(cpu);
        // Bayview Forever 0.2.9 [Covers.Earn]: a race won counts for the car driven
        bvf::coverWon(app, cpu);
    }
}

// Showcase_IsOffered (thiscall: object, showcase; ret 4; al).
void sub_501150(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 self = cpu.ecx;
    if (bvf::stage6().covers && bvf::running())
    {
        const reg32 showcase = argument(cpu, 0);
        const bvf::Kept kept(cpu);
        reg32 table;
        const std::vector<bvf::covers::Showcase> list = bvf::showcases(&table);
        const int i = showcase >= table ? int((showcase - table) / 0x40) : -1;
        if (i >= 0 && i < int(list.size()) && showcase == table + reg32(i) * 0x40 && bvf::careerFinished(app, cpu)
            && bvf::coversState())
        {
            const reg32 running = bvf::runningChallenge();
            const uint32_t key = list[i].key, waiting = bvf::s_covers.waitingFor(key);
            // Bayview Forever 0.2.9 [Covers.Earn]: a cover earned by the car driven, or the running challenge's shoot
            if ((running && rc::ld32(running + 0xc) == key)
                || (waiting && waiting == bvf::currentModel() && !bvf::usesChallenge(key, list[i].kind)))
            {
                cpu.eax = (cpu.eax & ~0xffu) | 1;
                cpu.esp += 8;
                return;
            }
        }
        cpu.ecx = self;
    }
    sub_501150_guest(app, cpu);
}

// Showcase_MarkDone (thiscall: 0x85EF50, showcase key at +8): the photo is taken.
void sub_533680(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 self = cpu.ecx;
    if (bvf::stage6().covers && bvf::running())
    {
        const bvf::Kept kept(cpu);
        const uint32_t key = rc::ld32(self + 8);
        if (bvf::careerFinished(app, cpu) && bvf::coversState() && bvf::s_covers.waitingFor(key))
        {
            // Bayview Forever 0.2.9 [Covers.Viewer]: the old picture is archived before the game saves the new one
            const std::string cover = bvf::covers::coverName(bvf::showcases(), bvf::showcaseIndex(0x20, key));
            if (!cover.empty())
                bvf::prepareCover(bvf::s_covers.profile, cover);
            bvf::s_covers.shot(key);
            bvf::saveCovers();
            bvf::log("Covers: %s shot", cover.c_str());
        }
        cpu.ecx = self;
    }
    sub_533680_guest(app, cpu);
}

// The cover photo's pay (thiscall: career, showcase; ret 4).
void sub_541210(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 career = cpu.ecx, showcase = argument(cpu, 0);
    const int perStarSetting = bvf::stage6().cashPerStar;
    if (!bvf::stage6().covers || !bvf::running() || career != bvf::Career || !showcase || !perStarSetting)
    {
        sub_541210_guest(app, cpu);
        return;
    }
    uint16_t old = 0;
    bool set = false;
    {
        const bvf::Kept kept(cpu);
        if (bvf::careerFinished(app, cpu))
        {
            const reg32 depth = cpu.fpu.count;
            bvf::call(app, cpu, bvf::VisualRating, {}, bvf::Career);
            const float stars = cpu.fpu.count > depth ? float(cpu.fpu.pop()) : 0.0f;
            const int stage = int32_t(rc::ld32(bvf::CurrentStage));
            int perStar = 0;
            if (stage >= 0 && stage < 8)
            {
                const reg32 data = rc::ld32(bvf::StageRecords + reg32(stage) * 0x104 + 0x100);
                if (data)
                    perStar = int16_t(rc::ld16(data + 4));
            }
            const int gameBonus = int(perStar * stars + 0.005f);
            const int total = int(perStarSetting * (stars < 1.0f ? 1.0f : stars) + 0.5f);
            int value = total - gameBonus;
            value = value > 32767 ? 32767 : (value < -32768 ? -32768 : value);
            old = rc::ld16(showcase + 0x26);
            // Bayview Forever 0.2.9 [Covers.Earn] CashPerStar: the pay is that times the car's stars
            rc::st16(showcase + 0x26, uint16_t(int16_t(value)));
            set = true;
            bvf::log("Covers: photo pay %.2f stars x $%d = $%d", stars, perStarSetting, total);
        }
        cpu.ecx = career;
    }
    sub_541210_guest(app, cpu);
    if (set)
        rc::st16(showcase + 0x26, old);
}

// Career_OnOutrunFinished (thiscall: career, won; ret 4).
void sub_541320(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 career = cpu.ecx, won = argument(cpu, 0);
    sub_541320_guest(app, cpu);
    if (!cpu.terminate && bvf::stage6().uniqueParts && bvf::running() && career == bvf::Career && (won & 0xff)
        && bvf::careerMode())
    {
        const bvf::Kept kept(cpu);
        const reg32 eax = cpu.eax;
        // Bayview Forever 0.2.9 [UniqueParts] OutrunsPerPart: an outrun won counts for the car driven
        bvf::outrunWon(app, cpu);
        cpu.eax = eax;
    }
}

// FECarSession_GrantUniquePerfPart (thiscall: session, category; ret 4).
void sub_521430(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 category = argument(cpu, 0);
    sub_521430_guest(app, cpu);
    bvf::s_granted = int(category);
}

// WorldChallenge_Complete (fastcall: challenge state), from the unique part screen: declined or picked.
void sub_5419c0(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 state = cpu.ecx, back = rc::ld32(cpu.esp);
    if (bvf::stage6().uniqueParts && bvf::running() && (back == bvf::DeclinedReturn || back == bvf::PickedReturn))
    {
        const bvf::Kept kept(cpu);
        // Bayview Forever 0.2.9 [UniqueParts]: the reward is used before the game completes the challenge
        if (bvf::careerFinished(app, cpu))
            bvf::pickDone(state, back == bvf::PickedReturn);
        cpu.ecx = state;
    }
    bvf::s_granted = -1;
    sub_5419c0_guest(app, cpu);
}

}

}
