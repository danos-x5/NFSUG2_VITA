#ifndef UG2_AIPARTS_H_
#define UG2_AIPARTS_H_

// AI opponents' random parts (issue #40): an upgrade whose model the car's own geometry lacks is never picked.
// Stock cars' picks are unchanged. docs/carpack.md, "AI opponents' parts".

#include <x86.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace aiparts {

const uint32_t CarPartDatabase = 0x8a2b68, CarTypeInfoArray = 0x8a1ccc, CarTypeInfoSize = 0x890;
const uint32_t Collections = 0x8a1cb8, PartNames = 0x8a1cb0, PartTables = 0x8a1cc8, RandomSeed = 0x7ea624;
const uint32_t GeometryFileOffset = 0x40;   // CarTypeInfo's GeometryFilename

extern bool on;                                         // MOD_SWITCHES flag, always true
extern std::string (*hostPath)(const char* guestPath);  // set by the natives (File::hostPath) or a test

// Sorted solid hashes of a GEOMETRY.BIN; false when unreadable.
bool readSolids(const std::string& hostPath, std::vector<uint32_t>* hashes);

// A CarPart's LOD A model hashes as CarRenderInfo builds them.
std::vector<uint32_t> modelHashes(x86::reg32 part);

// Forgets the cached geometry indexes.
void reset();

// One car type's geometry, read once per session.
class Car
{
public:
    explicit Car(int carType);
    // False for an upgrade whose models the car's geometry lacks.
    bool fits(x86::reg32 part) const;
    const std::string& name() const { return m_name; }

private:
    std::string m_name;
    uint32_t m_collection;
    const std::vector<uint32_t>* m_solids;   // null: geometry unreadable, every part fits
};

}}

#endif
