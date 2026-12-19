// The Virtual Garage joined to the game: car lot trade-ins and prices, car select browsing, the store written with the
// profile save, and Rachel's cars and message.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_garage.h"
#include "bvf_guest.h"
#include "bvf_link.h"
#include "bvf_texts.h"

#include <native/common.h>

#include <cstring>
#include <functional>
#include <memory>
#include <strings.h>

namespace ug2
{

void sub_496050_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_54d4b0_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_52a450_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_4b0140_guest(win32::WinApplication* app, x86::CPU& cpu);
void sub_558790(win32::WinApplication* app, x86::CPU& cpu);

namespace bvf
{

namespace
{

// Screens and their fields.
const reg32 CarSelectVtable = 0x795d00, CarSelectNotify = 0x4dfc50, CarSelectDestructor = 0x4dfc30;
const reg32 CarLotNotify = 0x4ed9e0, EngageNotify = 0x499690, TuningNotify = 0x55d910;
const reg32 CarSelectScroll = 0x4b04c0;
const reg32 SelPackageName = 0x04, SelPackage = 0x18, SelFirst = 0x4c, SelLast = 0x50, SelHighlighted = 0x54,
            SelIndex = 0x5c, SelReady = 0x194;
const reg32 EntryDirty = 0x914, EntryType = 0x918, EntryValue = 0x91c, EntryHandle = 0x920, EntryLocked = 0x930,
            EntryEmpty = 0x931, EntryLink = 0x10;
const reg32 LotMode = 0x4c, LotHighlighted = 0x58, LotNewCar = 0x64, LotReady = 0x1bc, LotPlayer = 0xec;
// Messages and texts.
const uint32_t PadAccept = 0x406415e3, PadBack = 0x911ab364, PadLeft = 0x9120409e, PadRight = 0xb5971bf1;
const uint32_t ObjectAccept = 0x0c407210, DriveThisCar = 0xd05fc3a3, Undim = 0x34dc1bec, NotEnoughCash = 0xd1ac60be;
const uint32_t TradeOrChoose = 0x3192f5d1, TradeIn = 0x85215bc6, TradeButton = 0xfb75e78f, SlotWord = 0x93475966;
const uint32_t EngageAccept = 0xd72f002a, EngageCancel = 0x63857de0, EngageQuestion = 0x04a04e7c, LabelOk = 0x639;
// Functions.
const reg32 FindObject = 0x5379c0, SetText = 0x535fe0, SetLabel = 0x50c900, FePrintf = 0x537b80;
const reg32 MessageDialog = 0x558430, DialogText = 0x558680, OneButtonDialog = 0x558490, DialogClose = 0x838970;
const reg32 UnlockTable = 0x838438, UnlockCount = 0x83843c, UnlockAlternate = 0x864f24, FindRace = 0x4ffc90;
const reg32 Catalogue = 0x83ad90, CatalogueCount = 0x83b2d0;
const reg32 FindPreset = 0x61c460, RideMemberInit = 0x5ac6e0, RideInit = 0x610270, RideSkins = 0x61c280,
            RideStockParts = 0x637040, RideLoadPreset = 0x637270, RideRating = 0x5b6990, RecordFromRide = 0x503950,
            TuningDefaults = 0x59afe0;
// Guest text slots of this file.
enum { TextRachel, TextButton, TextDialog, TextFormat, TextTitle, TextHandsOff, TextSmallDialog, TextInGameDialog };

win32::MethodPtr s_carSelectNotify, s_carSelectDestructor, s_carLotNotify, s_engageNotify, s_tuningNotify;
std::unique_ptr<garage::Garage> s_garage;
reg32 s_carSelect = 0, s_carLot = 0, s_buttonOriginal = 0;
bool s_dialogOpen = false;

struct Rachel
{
    const char* preset;
    bool evo, built, ok;
    uint8_t image[garage::SlotSize];
};
Rachel s_rachel[3] = { { "DDAY_PLAYER_CAR", false, false, false, {} },
                       { "DDAY_PLAYER_CAR_OLD_RX8", false, false, false, {} },
                       { "DDAY_PLAYER_CAR_OLD", true, false, false, {} } };

const Texts& t()
{
    return texts(language());
}

garage::Garage& store()
{
    if (s_garage->profile() != profile())
        s_garage->setProfile(profile());
    return *s_garage;
}

void slots(uint8_t* out[garage::Slots])
{
    for (int n = 0; n < garage::Slots; ++n)
        out[n] = host(slotAddress(n));
}

int slotOfHandle(uint32_t handle)
{
    for (int n = 0; n < garage::Slots; ++n)
        if (rc::ld32(slotAddress(n) + 8) == handle)
            return n;
    return -1;
}

bool revealed(win32::WinApplication* app, x86::CPU& cpu)
{
    return careerMode() && careerFinished(app, cpu);
}

bool liveCarSelect(reg32 screen)
{
    return screen && rc::ld32(screen) == CarSelectVtable;
}

void setTextObject(win32::WinApplication* app, x86::CPU& cpu, reg32 object, int slot, const std::string& text)
{
    call(app, cpu, SetText, { guestText(slot, text) }, object);
    rc::st32(object + 0x1c, rc::ld32(object + 0x1c) | 2);
}

reg32 findObject(win32::WinApplication* app, x86::CPU& cpu, reg32 packageName, uint32_t hash)
{
    return call(app, cpu, FindObject, { packageName, hash }) ? cpu.eax : 0;
}

// ---- Rachel's cars --------------------------------------------------------------------------------------------------

// A store image of a preset ride, or of the stock car of its model. False if the preset or its car type is missing.
bool buildRide(win32::WinApplication* app, x86::CPU& cpu, reg32 preset, bool withPreset, uint32_t presetHash,
               uint8_t* image)
{
    const reg32 type = carType(app, cpu, stringHash(guestString(preset + 8, 32)));
    if (!type)
        return false;
    const reg32 index = rc::ld32(type + 0x840);
    const reg32 ride = scratch(0), slot = scratch(1);
    memset(host(ride), 0, 0x1000);
    call(app, cpu, RideMemberInit, {}, ride + 0x10);
    call(app, cpu, RideInit, { 0xffffffff, 0, 0, 0 }, ride);
    call(app, cpu, RideInit, { index, 1, 0, 0 }, ride);
    call(app, cpu, RideSkins, { 1 }, ride);
    call(app, cpu, RideStockParts, { 0 }, ride);
    if (withPreset)
        call(app, cpu, RideLoadPreset, { presetHash }, ride);
    const reg32 depth = cpu.fpu.count;
    call(app, cpu, RideRating, { 0, native::bits(-1.0f) }, ride + 0x10);
    const float rating = cpu.fpu.count > depth ? float(cpu.fpu.pop()) : 0.0f;
    memset(host(slot), 0, garage::SlotSize);
    rc::st32(slot + garage::Rating, native::bits(rating));
    rc::st32(slot + garage::InUse, 1);
    rc::st32(slot + garage::SlotKind, 4);
    call(app, cpu, RecordFromRide, { ride }, slot + 0x18);
    for (reg32 i = 0; i < 5; ++i)
        call(app, cpu, TuningDefaults, { 0xffffffff }, slot + 0x360 + i * 0x29);
    rc::st8(slot + garage::Occupied, 1);
    memcpy(image, host(slot), garage::SlotSize);
    return !cpu.terminate;
}

// Her cars from the game's presets; the Evo's preset leaves part positions empty (no lights): the stock Evo's fill them.
void buildRachel(win32::WinApplication* app, x86::CPU& cpu)
{
    for (Rachel& r : s_rachel)
    {
        if (r.built)
            continue;
        r.built = true;
        const uint32_t hash = stringHash(r.preset);
        if (!call(app, cpu, FindPreset, { hash }) || !cpu.eax)
        {
            log("Virtual Garage: preset %s not found", r.preset);
            continue;
        }
        const reg32 preset = cpu.eax;
        r.ok = buildRide(app, cpu, preset, true, hash, r.image);
        if (r.ok && r.evo)
        {
            uint8_t stock[garage::SlotSize];
            int filled = 0;
            if (buildRide(app, cpu, preset, false, hash, stock))
                for (size_t i = 0; i < 170; ++i)
                {
                    const size_t at = garage::Parts + i * 4;
                    uint32_t mine, theirs;
                    memcpy(&mine, r.image + at, 4);
                    memcpy(&theirs, stock + at, 4);
                    if (!mine && theirs)
                    {
                        memcpy(r.image + at, &theirs, 4);
                        ++filled;
                    }
                }
            log("Virtual Garage: Rachel's Evo, %d empty part positions from the stock Evo", filled);
        }
    }
}

int rachelIndex(const uint8_t* slot)
{
    for (int i = 0; i < 3; ++i)
        if (s_rachel[i].ok && !memcmp(slot + garage::Model, s_rachel[i].image + garage::Model, 4)
            && !memcmp(slot + garage::Parts, s_rachel[i].image + garage::Parts, 170 * 4))
            return i;
    return -1;
}

bool drivingRachels(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!stage6().rachelCars || !careerMode())
        return false;
    const int n = currentSlot();
    if (n < 0)
        return false;
    buildRachel(app, cpu);
    return rachelIndex(host(slotAddress(n))) >= 0;
}

void giveRachel(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!stage6().rachelCars || !careerMode() || !careerFinished(app, cpu) || store().rachelGiven())
        return;
    buildRachel(app, cpu);
    int given = 0;
    for (const Rachel& r : s_rachel)
        if (r.ok && (!r.evo || stage6().rachelEvo) && store().queueStore(r.image, "Rachel's car", "_RACHEL"))
            ++given;
    if (given)
    {
        store().queueRachelMarker();
        log("Virtual Garage: Rachel lends %d cars, stored at the next save", given);
    }
}

// Her end-of-career message: the "no more events" part follows Endless Career, and her P.S. follows her cars.
void setRachelMessage(win32::WinApplication* app, x86::CPU& cpu)
{
    const bool endless = stage6().endlessCareer && !onlineSession();
    if (!endless && !stage6().rachelCars)
        return;
    const reg32 entry = languageEntry(stringHash("SMS_END_OF_GAME_MESSAGE_BODY"));
    if (!entry || rc::ld32(entry) == textAddress(TextRachel))
        return;
    std::string text = guestString(rc::ld32(entry), 2000);
    const int lang = language();
    if (endless && lang >= 0 && lang < 8)
    {
        int sentences = 0;
        for (size_t i = 0; i + 1 < text.size(); ++i)
            if ((text[i] == '.' || text[i] == '!' || text[i] == '?') && text[i + 1] == ' ' && ++sentences == t().endKeep)
            {
                text = text.substr(0, i + 1) + " " + t().endNew;
                break;
            }
    }
    if (stage6().rachelCars)
        text += std::string("^^") + t().rachelPs;
    rc::st32(entry, guestText(TextRachel, text));
    (void)app;
    (void)cpu;
}

// ---- Car lot ------------------------------------------------------------------------------------------------------

// The stage of the race that unlocks a car (the car lot's unlock table); 0 when always there.
int unlockStage(win32::WinApplication* app, x86::CPU& cpu, uint32_t nameHash)
{
    const reg32 table = rc::ld32(UnlockTable);
    const int count = int32_t(rc::ld32(UnlockCount));
    const bool alternate = rc::ld32(UnlockAlternate) != 0;
    for (int i = 0; table && i < count && i < 512; ++i)
    {
        const reg32 e = table + reg32(i) * 12;
        if (rc::ld32(e) != nameHash)
            continue;
        if (!call(app, cpu, FindRace, { rc::ld32(e + (alternate ? 8 : 4)) }) || !cpu.eax)
            return 0;
        return rc::ld8(cpu.eax + 0x37);
    }
    return 0;
}

int priceOf(win32::WinApplication* app, x86::CPU& cpu, reg32 type)
{
    if (!type)
        return -1;
    int stage = unlockStage(app, cpu, rc::ld32(type + 0xd0));
    stage = stage < 0 ? 0 : (stage > 5 ? 5 : stage);
    return stage6().tierPrice[stage];
}

bool pricesActive(win32::WinApplication* app, x86::CPU& cpu)
{
    return stage6().pricesEnabled && revealed(app, cpu);
}

reg32 typeOfCatalogueKey(win32::WinApplication* app, x86::CPU& cpu, uint32_t key)
{
    const int count = int32_t(rc::ld32(CatalogueCount));
    const reg32 table = rc::ld32(CarTypeTable);
    for (int i = 0; table && i < count && i < 48; ++i)
    {
        const reg32 record = Catalogue + reg32(i) * 0x1c;
        if (rc::ld32(record + 8) != key)
            continue;
        if (!call(app, cpu, rc::ld32(rc::ld32(record) + 4), {}, record))
            return 0;
        return int32_t(cpu.eax) >= 0 ? table + cpu.eax * CarTypeSize : 0;
    }
    return 0;
}

reg32 newCarOfTrade(win32::WinApplication* app, x86::CPU& cpu, reg32 screen)
{
    const int mode = int32_t(rc::ld32(screen + LotMode));
    if (mode == 5)
        return typeOfCatalogueKey(app, cpu, rc::ld32(screen + LotNewCar));
    const reg32 entry = rc::ld32(screen + LotHighlighted);
    return (mode == 3 || mode == 4) && entry ? rc::ld32(entry + EntryType) : 0;
}

void showNotEnoughCash(win32::WinApplication* app, x86::CPU& cpu, reg32 screen)
{
    call(app, cpu, MessageDialog, { rc::ld32(screen + 4), guestText(TextSmallDialog, "GenericDialog_SMALL.fng"), NotEnoughCash });
    rc::st32(DialogClose, Undim);
}

// "Put this car in storage?" on the full garage's question after the career, the game's text otherwise.
void setTradeButton(bool store)
{
    const reg32 entry = languageEntry(TradeButton);
    if (!entry)
        return;
    const reg32 ours = guestText(TextButton, t().button);
    if (rc::ld32(entry) != ours)
        s_buttonOriginal = rc::ld32(entry);
    const reg32 want = store ? ours : s_buttonOriginal;
    if (want)
        rc::st32(entry, want);
}

// ---- Car select ---------------------------------------------------------------------------------------------------

std::function<bool(const uint8_t*)> usable(win32::WinApplication* app, x86::CPU& cpu)
{
    return [app, &cpu](const uint8_t* slot) {
        uint32_t model;
        memcpy(&model, slot + garage::Model, 4);
        return carType(app, cpu, model) != 0;
    };
}

void applySlotTitle(win32::WinApplication* app, x86::CPU& cpu, reg32 screen)
{
    if (!liveCarSelect(screen) || !revealed(app, cpu))
        return;
    const reg32 entry = rc::ld32(screen + SelHighlighted);
    if (!entry || rc::ld8(entry + EntryLocked) || rc::ld8(entry + EntryEmpty))
        return;
    const int n = slotOfHandle(rc::ld32(entry + EntryHandle));
    if (n < 0)
        return;
    const reg32 object = findObject(app, cpu, rc::ld32(screen + SelPackageName), stringHash("SLOT_TITLE"));
    if (!object || rc::ld32(object + 0x18) != 2)
        return;
    char text[200];
    garage::Garage& g = store();
    if (g.previewing(n))
        snprintf(text, sizeof(text), (std::string(t().storedAt) + "  %s").c_str(), g.previewIndex(n) + 1,
                 g.previewCount(), t().upDown);
    else
    {
        int count = g.previewCount();
        if (!g.previewing())
        {
            count = 0;
            uint8_t image[garage::SlotSize];
            const auto ok = usable(app, cpu);
            for (const garage::Stored& s : g.list())
                count += g.load(s, image) && ok(image);
        }
        std::string word = localized(app, cpu, SlotWord);
        if (word.empty())
            word = "Slot";
        snprintf(text, sizeof(text), "%s %d  %s: ", word.c_str(), int32_t(rc::ld32(screen + SelIndex)), t().upDown);
        const size_t len = strlen(text);
        snprintf(text + len, sizeof(text) - len, t().storedCount, count);
    }
    setTextObject(app, cpu, object, TextTitle, text);
}

// Redraws the highlighted entry with the screen's own scroll: onto a neighbour and back.
void redraw(win32::WinApplication* app, x86::CPU& cpu, reg32 screen, reg32 entry, int n)
{
    const reg32 type = carType(app, cpu, rc::ld32(slotAddress(n) + garage::Model));
    if (!type)
        return;
    rc::st32(entry + EntryType, type);
    rc::st32(entry + EntryValue, rc::ld32(slotAddress(n) + garage::Rating));
    rc::st8(entry + EntryDirty, 1);
    const reg32 first = rc::ld32(screen + SelFirst), last = rc::ld32(screen + SelLast);
    const int32_t index = int32_t(rc::ld32(screen + SelIndex));
    if (first && entry != first - EntryLink)
    {
        rc::st32(screen + SelHighlighted, rc::ld32(entry + EntryLink + 4) - EntryLink);
        rc::st32(screen + SelIndex, reg32(index - 1));
        call(app, cpu, CarSelectScroll, { PadRight }, screen);
    }
    else if (last && entry != last - EntryLink)
    {
        rc::st32(screen + SelHighlighted, rc::ld32(entry + EntryLink) - EntryLink);
        rc::st32(screen + SelIndex, reg32(index + 1));
        call(app, cpu, CarSelectScroll, { PadLeft }, screen);
    }
}

void previewStep(win32::WinApplication* app, x86::CPU& cpu, reg32 screen, int direction)
{
    if (!careerMode() || !careerFinished(app, cpu))
        return;
    const reg32 entry = rc::ld32(screen + SelHighlighted);
    if (!entry || rc::ld8(entry + EntryLocked) || rc::ld8(entry + EntryEmpty))
        return;
    const int n = slotOfHandle(rc::ld32(entry + EntryHandle));
    if (n < 0 || !rc::ld8(slotAddress(n) + garage::Occupied) || rc::ld32(slotAddress(n) + garage::SlotKind) != 4)
        return;
    uint8_t* s[garage::Slots];
    slots(s);
    if (!store().step(s, n, direction, usable(app, cpu)))
    {
        if (!store().previewCount())
            call(app, cpu, FePrintf, { rc::ld32(screen + SelPackageName), stringHash("SLOT_TITLE"),
                                      guestText(TextFormat, "%s"), guestText(TextTitle, t().storedNone) });
        return;
    }
    log("Virtual Garage: slot %d shows %s", n + 1, carName(rc::ld32(slotAddress(n) + garage::Model)).c_str());
    redraw(app, cpu, screen, entry, n);
    applySlotTitle(app, cpu, screen);
}

// ---- Menu hooks ---------------------------------------------------------------------------------------------------

// Car select Notify (thiscall: screen, message, a, b, c; ret 0x10).
void carSelectNotify(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx, message = native::argument(cpu, 0);
    {
        const Kept kept(cpu);
        if (screen != s_carSelect && liveCarSelect(screen))
        {
            s_carSelect = screen;
            setRachelMessage(app, cpu);
            giveRachel(app, cpu);
        }
        if (store().previewing())
        {
            uint8_t* s[garage::Slots];
            slots(s);
            if (message == PadAccept || message == ObjectAccept)
            {
                const reg32 entry = rc::ld32(screen + SelHighlighted);
                const bool ok = rc::ld8(screen + SelReady) && entry && !rc::ld8(entry + EntryLocked)
                                && !rc::ld8(entry + EntryEmpty);
                if (ok && rc::ld32(entry + EntryHandle) == rc::ld32(CurrentSlotHash))
                {
                    // Bayview Forever 0.2.9 [Features] VirtualGarage: the slot already driven: keep and drive it
                    store().commit(s);
                    rc::st32(cpu.esp + 4, DriveThisCar);
                }
            }
            else if (message == DriveThisCar)
                store().commit(s);
            else if (message == PadBack)
                store().revert(s, "BACK");
        }
    }
    cpu.ecx = screen;
    s_carSelectNotify(app, cpu);
}

// Car select destructor (thiscall: screen, flags; ret 4).
void carSelectDestructor(win32::WinApplication* app, x86::CPU& cpu)
{
    if (cpu.ecx == s_carSelect)
    {
        uint8_t* s[garage::Slots];
        slots(s);
        store().revert(s, "car select closed");
        s_carSelect = 0;
    }
    s_carSelectDestructor(app, cpu);
}

// Car lot Notify (thiscall: screen, message, a, b, c; ret 0x10).
void carLotNotify(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx, message = native::argument(cpu, 0);
    if (message == PadAccept || message == ObjectAccept)
    {
        const Kept kept(cpu);
        const int mode = int32_t(rc::ld32(screen + LotMode));
        if ((mode == 3 || mode == 4 || mode == 5) && rc::ld8(screen + LotReady) && pricesActive(app, cpu))
        {
            const int price = priceOf(app, cpu, newCarOfTrade(app, cpu, screen));
            if (price > 0 && int32_t(rc::ld32(Cash)) < price)
            {
                // Bayview Forever 0.2.9 [VirtualGarage.Prices]: not enough cash, the game never sees the accept
                showNotEnoughCash(app, cpu, screen);
                cpu.esp += 4 + 0x10;
                return;
            }
        }
    }
    const reg32 before = s_carLot;
    s_carLot = screen;
    cpu.ecx = screen;
    s_carLotNotify(app, cpu);
    s_carLot = before;
}

bool engageIsShop()
{
    if (rc::ld32(0x85b948) && rc::ld8(0x85b940))
        return false;
    const reg32 place = rc::ld32(0x86344c);
    return rc::ld32(0x863444) && place && rc::ld8(place + 0x50);
}

// Shop entrance dialog Notify (thiscall: screen, message, a, b, c; ret 0x10).
void engageNotify(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx, message = native::argument(cpu, 0), a = native::argument(cpu, 1);
    {
        const Kept kept(cpu);
        if (engageIsShop() && drivingRachels(app, cpu))
        {
            // Bayview Forever 0.2.9 [VirtualGarage.Rachel] Cars: her car stays as it is; OK closes like Cancel
            const reg32 package = rc::ld32(screen + 4);
            const reg32 button = findObject(app, cpu, package, EngageAccept);
            if (button && rc::ld32(button + 0x18) == 2 && rc::ld32(button + 0x60) != LabelOk)
            {
                call(app, cpu, SetLabel, { button, LabelOk });
                const reg32 question = findObject(app, cpu, package, EngageQuestion);
                if (question && rc::ld32(question + 0x18) == 2)
                {
                    call(app, cpu, SetLabel, { question, 0 });
                    setTextObject(app, cpu, question, TextHandsOff, t().handsOff);
                }
            }
            if (message == ObjectAccept && a && rc::ld32(a + 0x10) == EngageAccept)
            {
                const reg32 cancel = scratch(3);
                memset(host(cancel), 0, 0x20);
                rc::st32(cancel + 0x10, EngageCancel);
                rc::st32(cpu.esp + 8, cancel);
            }
        }
    }
    cpu.ecx = screen;
    s_engageNotify(app, cpu);
}

// Performance tuning menu Notify (thiscall: screen, message, a, b, c; ret 0x10).
void tuningNotify(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx, message = native::argument(cpu, 0);
    bool refuse = false;
    {
        const Kept kept(cpu);
        if (message == ObjectAccept && drivingRachels(app, cpu))
        {
            // Bayview Forever 0.2.9 [VirtualGarage.Rachel] Cars: no tuning on her car
            const reg32 args = scratch(3) + 0x40;
            rc::st32(args, guestText(TextHandsOff, t().handsOff));
            call(app, cpu, OneButtonDialog, { rc::ld32(screen + 4), guestText(TextInGameDialog, "UI_InGameDialog.fng"),
                                              LabelOk, Undim, Undim, 1, guestText(TextFormat, "%s"), args });
            refuse = true;
        }
    }
    if (refuse)
    {
        cpu.esp += 4 + 0x10;
        return;
    }
    cpu.ecx = screen;
    s_tuningNotify(app, cpu);
}

}

void garageConfigure(win32::WinApplication& app)
{
    if (!stage6().virtualGarage)
        return;
    s_garage.reset(new garage::Garage(root(), carName, [](const std::string& line) {
        log("Virtual Garage: %s", line.c_str());
    }));
    s_carSelectNotify = app.replaceMethod(CarSelectNotify, carSelectNotify);
    s_carSelectDestructor = app.replaceMethod(CarSelectDestructor, carSelectDestructor);
    s_carLotNotify = app.replaceMethod(CarLotNotify, carLotNotify);
    s_engageNotify = app.replaceMethod(EngageNotify, engageNotify);
    s_tuningNotify = app.replaceMethod(TuningNotify, tuningNotify);
}

void garageAfterProfileLoad()
{
    if (!s_garage)
        return;
    s_garage->discard();
    s_garage->setProfile(profile());
    log("Virtual Garage: profile %s, %u stored cars", profile().c_str(), unsigned(s_garage->list().size()));
}

}

namespace native
{

using bvf::reg32;

// CarLot_ReplaceCar (thiscall: screen, slot handle, catalogue key; ret 8).
void sub_496050(win32::WinApplication* app, x86::CPU& cpu)
{
    if (bvf::garageHooks && bvf::s_garage)
    {
        const reg32 screen = cpu.ecx, handle = argument(cpu, 0), key = argument(cpu, 1);
        const bvf::Kept kept(cpu);
        const int n = bvf::slotOfHandle(handle);
        if (rc::ld32(screen + bvf::LotPlayer) == 0)
        {
            if (bvf::pricesActive(app, cpu))
            {
                const int price = bvf::priceOf(app, cpu, bvf::typeOfCatalogueKey(app, cpu, key));
                const int32_t cash = int32_t(rc::ld32(bvf::Cash));
                if (price > 0 && cash < price)
                {
                    // Bayview Forever 0.2.9 [VirtualGarage.Prices]: the last check before paying
                    bvf::showNotEnoughCash(app, cpu, screen);
                    cpu.esp += 4 + 8;
                    return;
                }
                if (price > 0)
                {
                    // Bayview Forever 0.2.9 [VirtualGarage.Prices]: a car past the 5 slots costs its stage's price
                    rc::st32(bvf::Cash, reg32(cash - price));
                    bvf::log("Virtual Garage: bought a car for $%d", price);
                }
            }
            // Bayview Forever 0.2.9 [Features] VirtualGarage: the traded-in car goes into the store
            if (n >= 0 && rc::ld8(bvf::slotAddress(n) + bvf::garage::Occupied))
                bvf::store().queueStore(bvf::host(bvf::slotAddress(n)), "traded in");
        }
        cpu.ecx = screen;
    }
    sub_496050_guest(app, cpu);
}

// The profile save's serialisation 0x52A450 (thiscall: manager, buffer, size; ret 8): previews are never saved, and the
// store follows the save.
void sub_52a450(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!bvf::garageHooks || !bvf::s_garage)
    {
        sub_52a450_guest(app, cpu);
        return;
    }
    uint8_t* s[bvf::garage::Slots];
    bvf::slots(s);
    // Bayview Forever 0.2.9 [Features] VirtualGarage: store changes are written with the profile
    bvf::s_garage->beginSave(s);
    sub_52a450_guest(app, cpu);
    bvf::s_garage->endSave(s);
    if (bvf::s_garage->hasPending())
        bvf::log("Virtual Garage: profile saved, %d store changes written", bvf::s_garage->flush());
}

// UICareerCribCarSelect_UpdateTexts (fastcall: screen).
void sub_4b0140(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 screen = cpu.ecx;
    sub_4b0140_guest(app, cpu);
    if (!cpu.terminate && bvf::garageHooks && bvf::s_garage)
    {
        const bvf::Kept kept(cpu);
        const reg32 eax = cpu.eax;
        // Bayview Forever 0.2.9 [Features] VirtualGarage: the slot title tells about the stored cars
        bvf::applySlotTitle(app, cpu, screen);
        cpu.eax = eax;
    }
}

// FEng_ProcessPadsForPackage (thiscall: menu engine, package; ret 4): UP/DOWN in car select browse the store.
void sub_54d4b0(win32::WinApplication* app, x86::CPU& cpu)
{
    if (!bvf::garageHooks || !bvf::s_garage)
    {
        sub_54d4b0_guest(app, cpu);
        return;
    }
    const reg32 feng = cpu.ecx, package = argument(cpu, 0);
    int step = 0;
    if (package == rc::ld32(feng + 0xe4))
    {
        bvf::s_dialogOpen = false;
        for (reg32 p = package, guard = 0; p && guard < 64; p = rc::ld32(p + 4), ++guard)
            bvf::s_dialogOpen |= bvf::guestString(rc::ld32(p + 0xc), 64).find("Dialog") != std::string::npos;
    }
    if (!strcasecmp(bvf::guestString(rc::ld32(package + 0xc), 64).c_str(), "UI_CareerCarSelect.fng"))
    {
        const reg32 mask = rc::ld32(package + 0x24), pads = rc::ld32(feng + 8), count = rc::ld32(feng + 0xd4);
        for (reg32 i = 0; mask && pads && i < count && i < 32; ++i)
        {
            if (!(mask & (1u << i)))
                continue;
            const reg32 e = pads + i * 0x88;
            const reg32 pressed = rc::ld32(e + 4) & ~rc::ld32(e);
            if (pressed & 1)
                step = 1;
            if (pressed & 2)
                step = -1;
        }
        if (step && (bvf::s_dialogOpen || !bvf::liveCarSelect(bvf::s_carSelect)
                     || rc::ld32(bvf::s_carSelect + bvf::SelPackage) != package))
            step = 0;
    }
    sub_54d4b0_guest(app, cpu);
    if (step && !cpu.terminate)
    {
        const bvf::Kept kept(cpu);
        // Bayview Forever 0.2.9 [Features] VirtualGarage: UP/DOWN on a slot shows the stored cars in it
        bvf::previewStep(app, cpu, bvf::s_carSelect, step);
    }
}

// The car lot's trade-in question, a call of 0x558790 (cdecl: package, dialog, a, b, yes, no, no2, flag, text, ...).
void bvfTradeDialog(win32::WinApplication* app, x86::CPU& cpu)
{
    reg32 a[11];
    for (int i = 0; i < 11; ++i)
        a[i] = argument(cpu, i);
    const uint32_t text = a[8];
    bool ours = false;
    if (bvf::s_garage && (text == bvf::TradeOrChoose || text == bvf::TradeIn))
    {
        const bvf::Kept kept(cpu);
        const bool shown = bvf::s_carLot && bvf::revealed(app, cpu);
        if (text == bvf::TradeOrChoose)
            bvf::setTradeButton(shown);
        if (shown && a[9] && a[10])
        {
            // Bayview Forever 0.2.9 [Features] VirtualGarage: the question says the old car is stored, and its price
            const bvf::Texts& t = bvf::t();
            const std::string oldName = bvf::guestString(a[9]), newName = bvf::guestString(a[10]);
            const int price = bvf::pricesActive(app, cpu)
                                  ? bvf::priceOf(app, cpu, bvf::newCarOfTrade(app, cpu, bvf::s_carLot)) : 0;
            char body[600];
            if (price > 0)
                snprintf(body, sizeof(body), t.question, newName.c_str(),
                         bvf::garage::formatPrice(price, t.separator).c_str(), oldName.c_str());
            else
                snprintf(body, sizeof(body), t.questionFree, newName.c_str(), oldName.c_str());
            std::string question = body;
            if (text == bvf::TradeOrChoose)
            {
                const std::string game = bvf::localized(app, cpu, bvf::TradeOrChoose);
                const size_t last = game.rfind('^');
                if (last != std::string::npos)
                    question += game.substr(last);
            }
            const reg32 args = bvf::scratch(3) + 0x80;
            rc::st32(args, bvf::guestText(bvf::TextDialog, question));
            bvf::call(app, cpu, bvf::DialogText,
                      { a[0], a[1], a[2], a[3], a[4], a[5], a[6], 1, a[7], bvf::guestText(bvf::TextFormat, "%s"), args });
            ours = true;
        }
    }
    if (ours)
    {
        cpu.esp += 4;
        return;
    }
    sub_558790(app, cpu);
}

}

}
