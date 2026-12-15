// Endless Career's event seeds; see bvf_tracks.h.

#include "bvf_tracks.h"

#include <cstring>

namespace ug2 { namespace bvf { namespace tracks {

const char* const FamilyNames[FamilyCount] = { "circuit", "sprint", "drag", "lot drift", "downhill drift", "street X",
                                               "speedway" };
const char* const DistrictNames[5] = { "Jackson Heights", "City Core", "Beacon Hill", "Coal Harbor", "Airport" };

namespace
{

template <typename T>
T at(const uint8_t* p, size_t offset)
{
    T value;
    memcpy(&value, p + offset, sizeof(T));
    return value;
}

std::string text(const uint8_t* p, size_t size)
{
    size_t n = 0;
    while (n < size && p[n])
        ++n;
    return std::string(reinterpret_cast<const char*>(p), n);
}

uint32_t hash(const char* s)
{
    uint32_t h = 0xffffffff;
    while (*s)
        h = h * 33 + static_cast<unsigned char>(*s++);
    return h;
}

const uint32_t ModesCircuit = 0x71, ModesSprint = 0x34, ModesDrag = 0x02, ModesDrift = 0x08, ModesStreetX = 0x800,
               ModesSpeedway = 0x2010;

}

Info readInfo(const uint8_t* r)
{
    Info i;
    i.name = text(r, 0x20);
    i.region = text(r + 0x40, 8);
    i.location = at<int32_t>(r, 0x68);
    i.district = at<int32_t>(r, 0x7c);
    i.driftType = at<int32_t>(r, 0x80);
    i.reverse = r[0x86] != 0;
    i.track = at<uint16_t>(r, 0x8a);
    i.modes = at<uint32_t>(r, 0x94);
    i.length = at<uint32_t>(r, 0x98);
    return i;
}

int addStartLines(const uint8_t* data, size_t size, StartLines* lines)
{
    if (size < 8 || at<uint32_t>(data, 0) != 0x34146)
        return 0;
    size_t end = 8 + at<uint32_t>(data, 4);
    if (end > size)
        end = size;
    size_t o = 8;
    while (o < end && data[o] == 0x11)
        ++o;
    static const uint32_t forward = hash("ForwardStartLine"), backward = hash("BackwardStartLine");
    int added = 0;
    for (; o + 0x30 <= end; o += 0x30)
    {
        const uint32_t name = at<uint32_t>(data, o + 8);
        if (name != forward && name != backward)
            continue;
        const auto key = std::make_pair(at<uint16_t>(data, o + 0x24), name == backward ? 1 : 0);
        if (lines->count(key))
            continue;
        (*lines)[key] = std::make_pair(at<float>(data, o + 0x10), at<float>(data, o + 0x14));
        ++added;
    }
    return added;
}

int familyOf(const Info& i)
{
    if (i.location != 4 || i.district < 0 || i.district > 4 || i.length == 0)
        return -1;
    switch (i.modes)
    {
    case ModesCircuit: return Circuit;
    case ModesSprint: return Sprint;
    case ModesDrag: return Drag;
    case ModesDrift: return i.driftType == 1 ? DriftHill : DriftLot;
    case ModesStreetX: return StreetX;
    case ModesSpeedway: return Speedway;
    default: return -1;
    }
}

std::vector<Variant> variants(const std::vector<Info>& infos, const StartLines& lines)
{
    struct Anchor
    {
        float x, y;
        int district;
    };
    std::vector<Anchor> anchors;
    for (const Info& i : infos)
    {
        const int f = familyOf(i);
        const auto line = lines.find(std::make_pair(i.track, 0));
        if ((f == Circuit || f == Sprint) && line != lines.end())
            anchors.push_back({ line->second.first, line->second.second, i.district });
    }
    std::vector<Variant> out;
    for (const Info& i : infos)
    {
        const int f = familyOf(i);
        if (f < 0)
            continue;
        for (int reverse = 0; reverse < (i.reverse ? 2 : 1); ++reverse)
        {
            const auto line = lines.find(std::make_pair(i.track, reverse));
            if (line == lines.end())
                continue;
            Variant v;
            v.track = i.track;
            v.reverse = static_cast<uint8_t>(reverse);
            v.family = static_cast<Family>(f);
            v.length = i.length;
            v.x = line->second.first;
            v.y = line->second.second;
            const size_t close = i.name.find(") ");
            v.name = i.name[0] == '(' && close != std::string::npos ? i.name.substr(close + 2) : i.name;
            float best = -1;
            v.district = i.district;
            for (const Anchor& a : anchors)
            {
                const float d = (a.x - v.x) * (a.x - v.x) + (a.y - v.y) * (a.y - v.y);
                if (best < 0 || d < best)
                {
                    best = d;
                    v.district = a.district;
                }
            }
            out.push_back(v);
        }
    }
    return out;
}

}}}
