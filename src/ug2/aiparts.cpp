// AI opponents' random parts: car geometry solid indexes and the part model hashes CarRenderInfo draws.

#include "aiparts.h"
#include <platform/log.h>
#include <recomp.h>
#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>

namespace ug2 { namespace aiparts {

bool on = true;
std::string (*hostPath)(const char* guestPath) = nullptr;

namespace
{

typedef x86::reg32 reg32;

const uint32_t SolidList = 0x80134000, SolidListHeader = 0x80134001, SolidIndex = 0x00134003;
const uint32_t PartNameBase = 0xebb03e66;   // the seed of a part whose byte 6 is 2

std::map<std::string, std::unique_ptr<std::vector<uint32_t>>> s_geometry;

reg32 hashOf(reg32 at, reg32 h)
{
    for (reg32 c; (c = rc::ld8(at)) != 0; ++at)
        h = h * 33 + c;
    return h;
}

std::string guestString(reg32 at)
{
    std::string text;
    for (char c; text.size() < 64 && (c = char(rc::ld8(at))) != 0; ++at)
        text += c;
    return text;
}

bool header(FILE* f, long at, uint32_t* id, uint32_t* size)
{
    uint32_t h[2];
    if (fseek(f, at, SEEK_SET) != 0 || fread(h, 4, 2, f) != 2)
        return false;
    *id = h[0];
    *size = h[1];
    return true;
}

// Payload of the child chunk want inside [begin, end).
bool child(FILE* f, long begin, long end, uint32_t want, long* at, uint32_t* size)
{
    uint32_t id, n;
    for (long p = begin; p + 8 <= end && header(f, p, &id, &n); p += 8 + long(n))
        if (id == want)
        {
            *at = p + 8;
            *size = n;
            return p + 8 + long(n) <= end;
        }
    return false;
}

// CarPart::GetAppliedAttributeUParam 0x61B500 (default 0).
reg32 attribute(reg32 part, reg32 key)
{
    const reg32 list = rc::ld16(part + 0xa);
    if (list == 0xffff)
        return 0;
    const reg32 tables = rc::ld32(PartTables);
    const reg32 at = rc::ld32(tables + 0x14) + 2 * list;
    const int count = int16_t(rc::ld16(at));
    for (int i = 0; i < count; ++i)
    {
        const reg32 entry = rc::ld32(tables + 0x1c) + 8 * reg32(int32_t(int16_t(rc::ld16(at + 2 + 2 * i))));
        if (rc::ld32(entry) == key)
            return rc::ld32(entry + 4);
    }
    return 0;
}

}

bool readSolids(const std::string& path, std::vector<uint32_t>* hashes)
{
    hashes->clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    bool any = false;
    long end = 0;
    if (fseek(f, 0, SEEK_END) == 0)
        end = ftell(f);
    uint32_t id, size;
    for (long p = 0; p + 8 <= end && header(f, p, &id, &size); p += 8 + long(size))
    {
        long list, index;
        uint32_t listSize, indexSize;
        if (id != SolidList || !child(f, p + 8, p + 8 + long(size), SolidListHeader, &list, &listSize)
            || !child(f, list, list + long(listSize), SolidIndex, &index, &indexSize))
            continue;
        std::vector<uint32_t> entries(indexSize / 4);
        if (fseek(f, index, SEEK_SET) != 0 || fread(entries.data(), 4, entries.size(), f) != entries.size())
            break;
        for (size_t i = 0; i + 1 < entries.size(); i += 2)
            hashes->push_back(entries[i]);
        any = true;
    }
    fclose(f);
    std::sort(hashes->begin(), hashes->end());
    return any;
}

std::vector<uint32_t> modelHashes(reg32 part)
{
    std::vector<uint32_t> out;
    const reg32 index = rc::ld16(part + 0xc);
    if (index == 0xffff)
        return out;
    const reg32 tables = rc::ld32(PartTables);
    const reg32 lod = rc::ld32(tables + 0x2c) + 0x24 * index;
    const uint8_t base = rc::ld8(part + 6);
    const reg32 seed = base == 0   ? 0xffffffffu
                       : base == 1 ? rc::ld32(rc::ld32(Collections) + 4 * rc::ld8(part + 7))
                                   : attribute(part, PartNameBase);
    for (int model = 0; model < 2; ++model)
    {
        const reg32 geometry = rc::ld32(lod + 4 + 16 * model);
        if (geometry == 0xffffffffu)
            continue;
        if (!rc::ld8(lod))
        {
            out.push_back(geometry);
            continue;
        }
        reg32 h = seed;
        const reg32 concat = rc::ld16(lod + 2);
        if (concat != 0xffff)
            h = hashOf(rc::ld32(tables + 0xc) + 4 * concat, h);
        h = hashOf(geometry, h);
        out.push_back((h * 33 + '_') * 33 + 'A');
    }
    return out;
}

void reset()
{
    s_geometry.clear();
}

Car::Car(int carType) : m_solids(nullptr)
{
    const reg32 info = rc::ld32(CarTypeInfoArray) + CarTypeInfoSize * reg32(carType);
    m_name = guestString(info);
    m_collection = hashOf(info, 0xffffffffu);
    const std::string file = guestString(info + GeometryFileOffset);
    auto found = s_geometry.find(file);
    if (found == s_geometry.end())
    {
        std::unique_ptr<std::vector<uint32_t>> solids(new std::vector<uint32_t>);
        const std::string path = hostPath ? hostPath(file.c_str()) : file;
        if (file.empty() || !readSolids(path, solids.get()))
        {
            pf::logInfo("aiparts: %s: no solid index in %s, its AI parts are not checked", m_name.c_str(),
                        file.c_str());
            solids.reset();
        }
        else
            pf::logInfo("aiparts: %s: %u models in %s", m_name.c_str(), unsigned(solids->size()), file.c_str());
        found = s_geometry.emplace(file, std::move(solids)).first;
    }
    m_solids = found->second.get();
}

bool Car::fits(reg32 part) const
{
    if (!m_solids || !(rc::ld8(part + 5) >> 5) || rc::ld32(rc::ld32(Collections) + 4 * rc::ld8(part + 7)) != m_collection)
        return true;
    const std::vector<uint32_t> models = modelHashes(part);
    if (models.empty())
        return true;
    for (uint32_t h : models)
        if (std::binary_search(m_solids->begin(), m_solids->end(), h))
            return true;
    return false;
}

}}
