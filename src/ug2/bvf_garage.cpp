// Virtual Garage; see bvf_garage.h.
// Behaviour after Bayview Forever 0.2.9 by Broski280 (GPLv3); no code used.

#include "bvf_garage.h"
#include "bvf_store.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ug2 { namespace bvf { namespace garage {

namespace
{

uint32_t word(const uint8_t* p, size_t at)
{
    uint32_t v;
    memcpy(&v, p + at, 4);
    return v;
}

void setWord(uint8_t* p, size_t at, uint32_t v)
{
    memcpy(p + at, &v, 4);
}

}

void putCar(uint8_t* slot, const uint8_t* image)
{
    memcpy(slot + CopyFrom, image + CopyFrom, CopyTo - CopyFrom);
    slot[Occupied] = 1;
}

std::string encode(const uint8_t* slot, const std::string& profile)
{
    uint8_t header[HeaderSize] = {};
    memcpy(header, Magic, 8);
    setWord(header, 8, 1);
    setWord(header, 12, word(slot, Model));
    setWord(header, 16, SlotSize);
    memcpy(header + 20, profile.data(), std::min<size_t>(profile.size(), 31));
    return std::string(reinterpret_cast<const char*>(header), HeaderSize)
           + std::string(reinterpret_cast<const char*>(slot), SlotSize);
}

bool decode(const std::string& data, uint8_t* slot)
{
    if (data.size() < HeaderSize + SlotSize)
        return false;
    const uint8_t* h = reinterpret_cast<const uint8_t*>(data.data());
    if (memcmp(h, Magic, 8) || word(h, 8) != 1 || word(h, 16) != SlotSize)
        return false;
    const uint8_t* s = h + HeaderSize;
    const uint32_t model = word(s, Model);
    if (s[Occupied] != 1 || !word(s, InUse) || word(s, SlotKind) != 4 || !model || model != word(h, 12))
        return false;
    memcpy(slot, s, SlotSize);
    return true;
}

long fileNumber(const std::string& name)
{
    if (name.size() < 7 || name.compare(name.size() - 6, 6, ".vgcar") != 0)
        return -1;
    char* end = nullptr;
    const long n = strtol(name.c_str(), &end, 10);
    return end == name.c_str() ? -1 : n;
}

std::string formatPrice(int value, char separator)
{
    const std::string digits = std::to_string(value);
    std::string out;
    for (size_t i = 0; i < digits.size(); ++i)
    {
        out += digits[i];
        const size_t left = digits.size() - i - 1;
        if (left && left % 3 == 0 && digits[i] != '-')
            out += separator;
    }
    return out;
}

Garage::Garage(std::string root, std::function<std::string(uint32_t)> name, std::function<void(const std::string&)> log)
    : m_root(std::move(root)), m_name(std::move(name)), m_log(std::move(log))
{
}

void Garage::log(const std::string& line) const
{
    if (m_log)
        m_log(line);
}

void Garage::setProfile(const std::string& profile)
{
    m_profile = profile;
}

std::string Garage::folder() const
{
    const std::string name = store::safeName(m_profile);
    return name.empty() || m_root.empty() ? std::string() : m_root + "/virtual-garage/" + name;
}

std::vector<Stored> Garage::files(const std::string& folder) const
{
    std::vector<Stored> out;
    for (const std::string& name : store::list(folder))
    {
        const long n = fileNumber(name);
        if (n >= 0)
            out.push_back(Stored{ n, folder + "/" + name, -1 });
    }
    std::sort(out.begin(), out.end(), [](const Stored& a, const Stored& b) { return a.number < b.number; });
    return out;
}

std::vector<Stored> Garage::list() const
{
    const std::string f = folder();
    std::vector<Stored> out;
    if (f.empty())
        return out;
    for (const Stored& s : files(f))
        if (std::find(m_deletes.begin(), m_deletes.end(), s.path) == m_deletes.end())
            out.push_back(s);
    long next = 0;
    for (const Stored& s : out)
        next = std::max(next, s.number + 1);
    for (const Write& w : m_writes)
        if (w.folder == f)
            out.push_back(Stored{ next++, std::string(), w.id });
    return out;
}

bool Garage::load(const Stored& car, uint8_t* slot) const
{
    if (car.pending < 0)
    {
        std::string data;
        return store::readFile(car.path, &data) && decode(data, slot);
    }
    for (const Write& w : m_writes)
        if (w.id == car.pending)
        {
            memcpy(slot, w.image.data(), SlotSize);
            return true;
        }
    return false;
}

bool Garage::queueStore(const uint8_t* slot, const char* why, const char* tag)
{
    const std::string f = folder();
    if (f.empty())
    {
        log(std::string("no profile name: a car could not be stored (") + why + ")");
        return false;
    }
    m_writes.push_back(Write{ m_nextId++, f, std::vector<uint8_t>(slot, slot + SlotSize), why, tag });
    log("stored at the next save: " + (m_name ? m_name(word(slot, Model)) : std::string()) + " (" + why + ")");
    return true;
}

void Garage::queueRemove(const Stored& car)
{
    if (car.pending >= 0)
        m_writes.erase(std::remove_if(m_writes.begin(), m_writes.end(),
                                      [&](const Write& w) { return w.id == car.pending; }),
                       m_writes.end());
    else
        m_deletes.push_back(car.path);
}

void Garage::queueRachelMarker()
{
    const std::string f = folder();
    if (!f.empty())
        m_marker = f + "/" + RachelMarker;
}

bool Garage::rachelGiven() const
{
    const std::string f = folder();
    return f.empty() || !m_marker.empty() || store::exists(f + "/" + RachelMarker);
}

bool Garage::hasPending() const
{
    return !m_writes.empty() || !m_deletes.empty() || !m_marker.empty();
}

int Garage::flush()
{
    int changes = 0;
    for (const std::string& path : m_deletes)
    {
        if (store::removeFile(path))
            ++changes;
        else
            log("could not delete " + path);
    }
    for (const Write& w : m_writes)
    {
        const std::vector<Stored> existing = files(w.folder);
        const long number = existing.empty() ? 0 : existing.back().number + 1;
        char head[16];
        snprintf(head, sizeof(head), "%06ld_", number);
        const std::string path = w.folder + "/" + head + (m_name ? m_name(word(w.image.data(), Model)) : "CAR") + w.tag
                                 + ".vgcar";
        if (store::writeFile(path, encode(w.image.data(), m_profile)))
        {
            ++changes;
            log("stored " + path + " (" + w.why + ")");
        }
        else
            log("could not write " + path);
    }
    if (!m_marker.empty())
    {
        if (store::writeFile(m_marker, "Rachel lent her cars to this profile. Delete this file to have them lent again.\n"))
            ++changes;
    }
    m_writes.clear();
    m_deletes.clear();
    m_marker.clear();
    return changes;
}

void Garage::discard()
{
    if (hasPending())
        log("unsaved store changes dropped: the profile was loaded again");
    m_writes.clear();
    m_deletes.clear();
    m_marker.clear();
}

bool Garage::previewing() const
{
    for (const Preview& p : m_preview)
        if (p.active)
            return true;
    return false;
}

bool Garage::step(uint8_t* const slots[Slots], int n, int direction, const std::function<bool(const uint8_t*)>& usable)
{
    if (n < 0 || n >= Slots)
        return false;
    if (!previewing())
    {
        m_list.clear();
        uint8_t image[SlotSize];
        for (const Stored& s : list())
            if (load(s, image) && (!usable || usable(image)))
                m_list.push_back(s);
    }
    const int count = static_cast<int>(m_list.size());
    if (!count)
        return false;
    Preview& p = m_preview[n];
    int at = p.active ? p.index : -1;
    for (int tries = 0; tries <= count; ++tries)
    {
        at += direction;
        if (at >= count)
            at = -1;
        if (at < -1)
            at = count - 1;
        bool taken = false;
        for (int i = 0; i < Slots; ++i)
            taken |= i != n && m_preview[i].active && m_preview[i].index == at;
        if (at == -1 || !taken)
            break;
    }
    if (at == -1)
    {
        if (p.active)
            putCar(slots[n], p.original);
        p.active = false;
        return true;
    }
    uint8_t image[SlotSize];
    if (!load(m_list[at], image))
        return false;
    if (!p.active)
        memcpy(p.original, slots[n], SlotSize);
    p.active = true;
    p.index = at;
    putCar(slots[n], image);
    return true;
}

void Garage::revert(uint8_t* const slots[Slots], const char* why)
{
    for (int i = 0; i < Slots; ++i)
        if (m_preview[i].active)
        {
            putCar(slots[i], m_preview[i].original);
            m_preview[i].active = false;
            log(std::string("preview reverted (") + why + ")");
        }
    m_list.clear();
}

void Garage::commit(uint8_t* const slots[Slots])
{
    for (int i = 0; i < Slots; ++i)
    {
        Preview& p = m_preview[i];
        if (!p.active)
            continue;
        if (queueStore(p.original, "swapped out in car select"))
            queueRemove(m_list[p.index]);
        else
            putCar(slots[i], p.original);
        p.active = false;
    }
    m_list.clear();
}

void Garage::beginSave(uint8_t* const slots[Slots])
{
    for (int i = 0; i < Slots; ++i)
    {
        Preview& p = m_preview[i];
        p.swapped = p.active;
        if (!p.active)
            continue;
        memcpy(p.shown, slots[i], SlotSize);
        putCar(slots[i], p.original);
    }
}

void Garage::endSave(uint8_t* const slots[Slots])
{
    for (int i = 0; i < Slots; ++i)
        if (m_preview[i].swapped)
        {
            putCar(slots[i], m_preview[i].shown);
            m_preview[i].swapped = false;
        }
}

}}}
