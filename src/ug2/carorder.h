#ifndef UG2_CARORDER_H_
#define UG2_CARORDER_H_

// Car lists in unlock order: each car pack's car right after the stock car whose career unlock it shares. Display
// order only.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ug2 { namespace carorder {

struct CarType
{
    uint32_t hash = 0;          // bStringHash of its name, as GCarUnlocks names it
    bool racer = false;         // CarTypeInfo usage 0
    bool added = false;         // a car of an active car pack
};

// A GCarUnlocks record: car hash, then the North America and rest-of-world events.
struct Unlock
{
    uint32_t car = 0;
    uint32_t events[2] = { 0, 0 };
};

// GCarUnlocks as the last career chunk loaded them, before the port changes any.
inline std::vector<Unlock>& loadedUnlocks()
{
    static std::vector<Unlock> unlocks;
    return unlocks;
}

// Per car type: the stock racer it follows, else -1.
std::vector<int> partners(const std::vector<CarType>& types, const std::vector<Unlock>& unlocks, int region);
// Per car type: its place in the lists.
std::vector<int> ranks(const std::vector<CarType>& types, const std::vector<Unlock>& unlocks, int region);

struct Entry
{
    bool stock = false;         // made from a record of the player's stock car table
    int rank = 0;
};
// Entry per position: stock entries by rank, the rest kept.
std::vector<size_t> order(const std::vector<Entry>& entries);

// Game side, native/carorder.cpp.
extern bool on;                 // MOD_SWITCHES flag
// At start-up, after the overlay starts.
void configure();

}}

#endif /* !UG2_CARORDER_H_ */
