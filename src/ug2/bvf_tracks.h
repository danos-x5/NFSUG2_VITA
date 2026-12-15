#ifndef UG2_BVF_TRACKS_H_
#define UG2_BVF_TRACKS_H_

// Endless Career's event seeds: every race track and direction of Bayview, derived from the game's track table
// (GLOBALB chunk 0x34201) and start lines (TRACKS/ROUTES<region>/TrackPosMarkersAll.bin). No game access.

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ug2 { namespace bvf { namespace tracks {

enum Family { Circuit, Sprint, Drag, DriftLot, DriftHill, StreetX, Speedway, FamilyCount };
extern const char* const FamilyNames[FamilyCount];
extern const char* const DistrictNames[5];

const size_t InfoSize = 0x128;

// A track info record's fields.
struct Info
{
    uint16_t track = 0;
    std::string name, region;           // "(4011) Short Circuit #1", "L4RA"
    int location = 0, district = 0;     // +0x68 (4 = Bayview), +0x7C (5 = special)
    int driftType = 0;                  // +0x80, 1 = downhill
    bool reverse = false;               // +0x86, a backward layout exists
    uint32_t modes = 0, length = 0;     // +0x94 race modes allowed, +0x98 metres per lap
};
Info readInfo(const uint8_t* record);

// Start lines by (track, reverse).
typedef std::map<std::pair<uint16_t, int>, std::pair<float, float>> StartLines;
// Adds the ForwardStartLine and BackwardStartLine records of a TrackPosMarkersAll.bin (chunk 0x34146).
int addStartLines(const uint8_t* data, size_t size, StartLines* lines);

struct Variant
{
    uint16_t track = 0;
    uint8_t reverse = 0;
    Family family = Circuit;
    uint32_t length = 0;
    float x = 0, y = 0;                 // start line, world metres
    int district = 0;
    std::string name;
};

// The family of a race track, -1 for none (tuning tracks, outrun-only tracks, other cities).
int familyOf(const Info& info);
// Every Bayview race track in each direction it has, with its start line. A start line's district is the game's
// district code of the city circuit or sprint whose forward start line is nearest.
std::vector<Variant> variants(const std::vector<Info>& infos, const StartLines& lines);

}}}

#endif /* !UG2_BVF_TRACKS_H_ */
