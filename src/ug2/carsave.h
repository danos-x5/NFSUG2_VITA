#ifndef UG2_CARSAVE_H_
#define UG2_CARSAVE_H_

// A loaded profile's car records against the car types in play: added cars merged, unknown cars parked in a side
// file and returned later. No game access.

#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace carsave {

// FEPlayerCarDB (0x83AD90): records keep their vtable at +0; the profile saves each one from +4.
const uint32_t StockSlots = 48, StockStride = 0x1C, StockBytes = 24;
const uint32_t TunedSlots = 20, TunedStride = 0x434, TunedBytes = 0x430;
const uint32_t CareerSlots = 5, CareerStride = 0x7F8, CareerBytes = 0x7F2;
const uint32_t StockCountOffset = 0x540, TunedOffset = 0x544, CareerOffset = 0x5954;

// Record fields, from the record's start.
const uint32_t Handle = 0x8;            // STOCK_<car>, TUNED_CAR_<slot> or CAREER_SLOT_<slot>, bStringHash
const uint32_t StockType = 0x18;        // stock record: CarTypeInfo index
const uint32_t TypeHash = 0x20;         // tuned and career record: bStringHash of the CarTypeInfo name
const uint32_t CareerLocked = 0x7F4, CareerOwned = 0x7F5;

enum Kind { Stock, Tuned, Career };

// A CarTypeInfo in play.
struct CarType
{
    std::string name;
    uint32_t hash;          // CarTypeInfo +0xD0, bStringHash of the name
};

// The player's car records as the game holds them.
struct Tables
{
    std::vector<uint8_t> stock;     // StockSlots * StockStride
    uint32_t stockCount = 0;
    std::vector<uint8_t> tuned;     // TunedSlots * TunedStride
    std::vector<uint8_t> career;    // CareerSlots * CareerStride
    uint32_t driven = 0;            // the career's car, a CAREER_SLOT handle

    Tables();
};

// One record kept out of the profile.
struct Parked
{
    Kind kind = Stock;
    uint32_t slot = 0;              // where it was
    std::vector<uint8_t> bytes;     // the record from +4, as the profile saves it (field f at bytes[f - 4])
    bool returned = false;          // put back; dropped once the profile file is saved again
    uint64_t stamp = 0;             // the profile file's stamp when it was put back
    bool driven = false;            // career: the career's car when it was parked
    uint32_t replacement = 0;       // career: the handle driven in its place, 0 for none
};

struct Outcome
{
    int added = 0, parked = 0, returned = 0, remapped = 0, dropped = 0;
    std::vector<std::string> notes;     // one line per change or refusal
    bool tablesChanged = false, sideChanged = false;
};

// bStringHash (0x43DB50).
uint32_t stringHash(const std::string& text);

// Merges, parks and returns; types below stockTypes are stock.
Outcome apply(Tables& tables, const Tables& defaults, const std::vector<CarType>& types, uint32_t stockTypes,
              std::vector<Parked>& side, uint64_t profileStamp);

const char* const Extension = ".vita-cars";
std::string serialize(const std::vector<Parked>& side);
// False for anything but a whole, valid file.
bool parse(const std::string& text, std::vector<Parked>* side);

}}

#endif /* !UG2_CARSAVE_H_ */
