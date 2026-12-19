// Car lists in unlock order (carorder.h): the list sort of the career car lot and the car select, which MOD_SWITCHES
// calls here.

#include "../carorder.h"
#include "../overlay.h"
#include <native/common.h>
#include <platform/log.h>
#include <string>

namespace ug2
{

void sub_43e650(win32::WinApplication* app, x86::CPU& cpu);

namespace carorder {

bool on = false;

void configure()
{
    const overlay::Status& set = overlay::current();
    bool cars = false;
    if (overlay::active() && set.carSet)
        for (const overlay::StampPack& pack : set.stamp.packs)
            cars = cars || !pack.cars.empty();
#ifdef DEV_TOOLS
    on = true;
#else
    on = cars;
#endif
    if (cars)
        pf::logInfo("carorder: car pack cars listed after the stock cars they unlock with");
}

namespace
{

typedef x86::reg32 reg32;

const reg32 CarDb = 0x83ad90, CarDbSize = 0xab4c, StockCount = 0x540, Region = 0x864f24;
const reg32 StockStride = 0x1c, StockHandle = 0x8, StockSlots = 48;
const reg32 ItemLink = 0x10, ItemPlayer = 0x910, ItemType = 0x918, ItemHandle = 0x920;
const reg32 CarTypeInfos = 0x8a1ccc, TypeSize = 0x890, TypeIndex = 0x840, TypeUsage = 0x844, TypeSuv = 0x88a, MaxTypes = 256;
const size_t MaxItems = 1024;

std::string typeName(reg32 type)
{
    std::string name;
    for (reg32 a = type; name.size() < 32 && rc::ld8(a); ++a)
        name += char(rc::ld8(a));
    return name;
}

// The car types as loaded: the array's chunk size, less 8.
std::vector<CarType> carTypes()
{
    const overlay::Status& set = overlay::current();
    std::vector<CarType> types;
    const reg32 base = rc::ld32(CarTypeInfos);
    const reg32 count = base ? (rc::ld32(base - 0xc) - 8) / TypeSize : 0;
    for (reg32 i = 0; i < count && i < MaxTypes; ++i)
    {
        CarType t;
        const std::string name = typeName(base + i * TypeSize);
        reg32 hash = 0xffffffff;
        for (unsigned char c : name)
            hash = hash * 33 + c;
        t.hash = hash;
        t.name = name;
        t.suv = rc::ld8(base + i * TypeSize + TypeSuv) != 0;
        t.racer = rc::ld32(base + i * TypeSize + TypeUsage) == 0;
        if (overlay::active() && set.carSet)
            for (const overlay::StampPack& pack : set.stamp.packs)
                t.added = t.added || pack.cars.count(name);
        types.push_back(t);
    }
    return types;
}

bool stockHandle(reg32 player, reg32 handle)
{
    if (player >= 2)
        return false;
    const reg32 db = CarDb + player * CarDbSize;
    const reg32 count = rc::ld32(db + StockCount);
    for (reg32 r = 0; r < count && r < StockSlots; ++r)
        if (rc::ld32(db + r * StockStride + StockHandle) == handle)
            return true;
    return false;
}

#ifdef DEV_TOOLS
void logList(const char* list, reg32 head)
{
    std::string text;
    for (reg32 link = rc::ld32(head); link != head && link; link = rc::ld32(link))
    {
        const reg32 item = link - ItemLink;
        const std::string name = typeName(rc::ld32(item + ItemType));
        const bool stock = stockHandle(rc::ld32(item + ItemPlayer), rc::ld32(item + ItemHandle));
        text += (text.empty() ? "" : " ") + (stock ? name : "[" + name + "]");
    }
    pf::logInfo("carorder: %s: %s", list, text.c_str());
}
#endif

// The list at head in unlock order.
void reorder(reg32 head)
{
    std::vector<CarType> types = carTypes();
    bool added = false;
    for (const CarType& t : types)
        added = added || t.added;
    if (!added)
        return;
    const std::vector<int> rank = ranks(types, loadedUnlocks(), rc::ld32(Region) ? 1 : 0);
    std::vector<reg32> links;
    std::vector<Entry> entries;
    for (reg32 link = rc::ld32(head); link != head && link && links.size() < MaxItems; link = rc::ld32(link))
    {
        const reg32 item = link - ItemLink;
        const reg32 type = rc::ld32(rc::ld32(item + ItemType) + TypeIndex);
        Entry e;
        e.stock = type < rank.size() && stockHandle(rc::ld32(item + ItemPlayer), rc::ld32(item + ItemHandle));
        e.rank = e.stock ? rank[type] : 0;
        links.push_back(link);
        entries.push_back(e);
    }
    const std::vector<size_t> to = order(entries);
    bool same = true;
    for (size_t i = 0; i < to.size(); ++i)
        same = same && to[i] == i;
    if (same)
        return;
    reg32 prev = head;
    for (size_t i : to)
    {
        rc::st32(prev, links[i]);
        rc::st32(links[i] + 4, prev);
        prev = links[i];
    }
    rc::st32(prev, head);
    rc::st32(head + 4, prev);
}

}

int standIn(uint32_t type)
{
    const std::vector<CarType> types = carTypes();
    if (type >= types.size() || !types[type].added)
        return -1;
    return standIns(types, loadedUnlocks(), rc::ld32(Region) ? 1 : 0)[type];
}

namespace
{

// The game's sort 0x43E650 (thiscall, ret 4), then the unlock order.
void sort(win32::WinApplication* app, x86::CPU& cpu, const char* list)
{
    const reg32 head = cpu.ecx, compare = native::argument(cpu, 0);
    const reg32 saved = cpu.esp;
    cpu.esp -= 4;
    rc::st32(cpu.esp, compare);
    cpu.esp -= 4;
    sub_43e650(app, cpu);
    cpu.esp = saved;
    if (cpu.terminate)
        return;
    reorder(head);
#ifdef DEV_TOOLS
    logList(list, head);
#else
    (void)list;
#endif
    cpu.esp += 8;
}

}

}

namespace native
{

// The career car lot's list build 0x4DF9C0: its sort.
void carOrderLot(win32::WinApplication* app, x86::CPU& cpu)
{
    carorder::sort(app, cpu, "career car lot");
}

// The car select's BuildCarList 0x4E22E0: its sort.
void carOrderSelect(win32::WinApplication* app, x86::CPU& cpu)
{
    carorder::sort(app, cpu, "car select");
}

}

}
