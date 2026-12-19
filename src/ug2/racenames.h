#ifndef UG2_RACENAMES_H_
#define UG2_RACENAMES_H_

// The players' online names in a trip's race: leaderboard, over the cars, start screen, results. The game's LAN names
// there are 12 letters.

#include <algorithm>
#include <string>

namespace ug2 { namespace racenames {

extern bool on;     // the generated code's call switches: only while a trip runs

const float LeaderboardWidth = 143.0f;  // the field's "wwwwwwwwwww" in its font
const float ScreenWidth = 310.0f;       // the results' name column at scale 0.75
const float TagWidth = 192.0f;          // the widest LAN name, "WWWWWWWWWWWW", in its font
const size_t MaxLetters = 23;           // the start screen's text buffer
const size_t TagLetters = 19;           // the objects' strings

void set(bool trip);

// name, or its start and "..", within limit and letters.
template< typename Width >
std::string fit(const std::string& name, float limit, size_t letters, Width width)
{
    if (name.size() <= letters && width(name) <= limit)
        return name;
    for (size_t n = std::min(name.size(), letters - 1); n-- > 1;)
        if (width(name.substr(0, n) + "..") <= limit)
            return name.substr(0, n) + "..";
    return name.substr(0, 1);
}

}}

#endif
