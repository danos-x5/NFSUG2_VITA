// The players' names in a trip's race (racenames.h), where MOD_SWITCHES redirects the game's calls. A LAN race of the game
// itself shows the car on the HUD's leaderboard instead.

#include "../racenames.h"
#include "../../roam/game.h"
#include <lib/memmap.h>
#include <native/common.h>

#include <algorithm>
#include <cstring>

namespace ug2
{

void sub_50bce0(win32::WinApplication* app, x86::CPU& cpu);
void sub_50c960(win32::WinApplication* app, x86::CPU& cpu);
void sub_51bd70(win32::WinApplication* app, x86::CPU& cpu);
void sub_537b80(win32::WinApplication* app, x86::CPU& cpu);
void sub_537be0(win32::WinApplication* app, x86::CPU& cpu);
void sub_542600(win32::WinApplication* app, x86::CPU& cpu);

namespace racenames { bool on = false; }

#ifdef DEV_SETTINGS

namespace
{

using x86::reg32;

const reg32 NetPlayers = 0x89cf50;      // by car slot
const reg32 NetPlayerName = 0x12;
const int Slots = 6, LanSize = 16, NameSize = 32;

enum Place { Leaderboard, Screen, Tag, Places };
const reg32 Fonts[Places] = { 0x5b9d84db, 0x5b9d88b9, 0x5b9d84db };     // ConduitMdITC TT14i, TT21i, TT14i
const float Limits[Places] = { racenames::LeaderboardWidth, racenames::ScreenWidth, racenames::TagWidth };
const size_t Letters[Places] = { racenames::MaxLetters, racenames::MaxLetters, racenames::TagLetters };
const float UnknownGlyph = 13.0f;

struct Slot
{
    char lan[LanSize];
    bool made[Places];
};

Slot s_slots[Slots];
reg32 s_block = 0;      // NetPlayerName bytes before each text, then the measured text

reg32 textAt(int slot, int place)
{
    return s_block + reg32(slot * Places + place) * 2 * NameSize + NameSize;
}

reg32 measureAt()
{
    return textAt(Slots, 0);
}

float width(win32::WinApplication* app, x86::CPU& cpu, reg32 font, const std::string& text)
{
    if (!font)
        return UnknownGlyph * float(text.size());
    const size_t n = std::min(text.size(), size_t(NameSize - 1));
    for (size_t i = 0; i < n; ++i)
        rc::st16(measureAt() + reg32(2 * i), x86::reg16(uint8_t(text[i])));
    rc::st16(measureAt() + reg32(2 * n), 0);
    const x86::CPU saved = cpu;
    cpu.esp -= 0x14;
    rc::st32(cpu.esp + 4, measureAt());
    rc::st32(cpu.esp + 8, 0);
    rc::st32(cpu.esp + 12, 0);
    rc::st32(cpu.esp + 16, 0);
    cpu.ecx = font;
    sub_50bce0(app, cpu);
    const float result = float(cpu.fpu.st(0));
    cpu = saved;
    return result;
}

void make(win32::WinApplication* app, x86::CPU& cpu, int slot, int place)
{
    char name[NameSize] = "";
    roam::game::raceName(s_slots[slot].lan, name, sizeof name);
    const x86::CPU saved = cpu;
    cpu.esp -= 8;
    rc::st32(cpu.esp + 4, Fonts[place]);
    sub_51bd70(app, cpu);
    const reg32 font = cpu.eax;
    cpu = saved;
    const std::string text = racenames::fit(name, Limits[place], Letters[place],
                                            [&](const std::string& t) { return width(app, cpu, font, t); });
    for (size_t i = 0; i <= text.size(); ++i)
        rc::st8(textAt(slot, place) + reg32(i), x86::reg8(text.c_str()[i]));
    s_slots[slot].made[place] = true;
}

// The text's address, 0 without a player there.
reg32 textOf(win32::WinApplication* app, x86::CPU& cpu, reg32 slot, int place)
{
    if (slot >= reg32(Slots))
        return 0;
    Slot& s = s_slots[slot];
    if (const reg32 player = rc::ld32(NetPlayers + 4 * slot))
    {
        char lan[LanSize];
        for (int i = 0; i < LanSize; ++i)
            lan[i] = char(rc::ld8(player + NetPlayerName + reg32(i)));
        lan[LanSize - 1] = 0;
        if (strcmp(lan, s.lan) != 0)
        {
            s = Slot();
            memcpy(s.lan, lan, sizeof s.lan);
        }
    }
    if (!s.lan[0])
        return 0;
    if (!s_block)
        s_block = (new win32::MemMap((Slots * Places + 2) * 2 * NameSize))->getBlockStart();
    if (!s.made[place])
        make(app, cpu, int(slot), place);
    return textAt(int(slot), place);
}

reg32 slotOfName(reg32 text)
{
    for (reg32 k = 0; k < reg32(Slots); ++k)
        if (text == rc::ld32(NetPlayers + 4 * k) + NetPlayerName)
            return k;
    return reg32(Slots);
}

void swapArgument(win32::WinApplication* app, x86::CPU& cpu, int n, reg32 slot, int place)
{
    if (const reg32 text = textOf(app, cpu, slot, place))
        rc::st32(cpu.esp + 4 + 4 * reg32(n), text);
}

}

namespace racenames
{

void set(bool trip)
{
    if (trip && !on)
        for (Slot& s : s_slots)
            s = Slot();
    on = trip;
}

}

namespace native
{

// For 0x5F00F0 on the leaderboard: names, not cars.
void raceNamesShown(win32::WinApplication*, x86::CPU& cpu)
{
    cpu.eax = 0;
    cpu.esp += 4;
}

// For 0x5F0220 in the leaderboard's rows 0x4C6F30.
void raceNamesRow(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 slot = argument(cpu, 0);
    const reg32 text = textOf(app, cpu, slot, Leaderboard);
    cpu.eax = text ? text - NetPlayerName : rc::ld32(NetPlayers + 4 * slot);
    cpu.esp += 8;
}

// For 0x50C960 in a drift leaderboard's rows 0x4C6EC0.
void raceNamesDriftRow(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 2, rc::ld32(cpu.esi + 8), Leaderboard);
    sub_50c960(app, cpu);
}

// For 0x542600 in UI_OLPreRaceStart's 0x4BC300.
void raceNamesStart(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 2, slotOfName(argument(cpu, 2)), Screen);
    sub_542600(app, cpu);
}

// For 0x537B80 in UI_PostRaceResults' 0x4BF290.
void raceNamesResult(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 3, rc::ld16(cpu.ebx + 0xa), Screen);
    sub_537b80(app, cpu);
}

// For 0x537B80 in its downhill drifts' 0x4BF140.
void raceNamesDriftResult(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 3, slotOfName(argument(cpu, 3)), Screen);
    sub_537b80(app, cpu);
}

// For 0x537B80 in UI_PostRaceStats' title 0x4E9C00.
void raceNamesStats(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 4, rc::ld32(rc::ld32(cpu.esi + 0x18c) + 4), Screen);
    sub_537b80(app, cpu);
}

// For 0x537BE0 in the HUD's online part 0x4F80E0.
void raceNamesTag(win32::WinApplication* app, x86::CPU& cpu)
{
    swapArgument(app, cpu, 2, slotOfName(argument(cpu, 2)), Tag);
    sub_537be0(app, cpu);
}

}

#else

namespace racenames { void set(bool) {} }

namespace native
{

void raceNamesShown(win32::WinApplication*, x86::CPU&) {}
void raceNamesRow(win32::WinApplication*, x86::CPU&) {}
void raceNamesDriftRow(win32::WinApplication*, x86::CPU&) {}
void raceNamesStart(win32::WinApplication*, x86::CPU&) {}
void raceNamesResult(win32::WinApplication*, x86::CPU&) {}
void raceNamesDriftResult(win32::WinApplication*, x86::CPU&) {}
void raceNamesStats(win32::WinApplication*, x86::CPU&) {}
void raceNamesTag(win32::WinApplication*, x86::CPU&) {}

}

#endif

}
