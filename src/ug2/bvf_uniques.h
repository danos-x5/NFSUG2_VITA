#ifndef UG2_BVF_UNIQUES_H_
#define UG2_BVF_UNIQUES_H_

// Stage 6 unique parts: after the career, every OutrunsPerPart outrun wins with a car model earn it a unique part,
// performance and visual in turn, collected through the game's own unique part challenges. State per profile in
// <root>/endless-career/<profile>/unique-parts.txt, as the PC mod keeps it. No game access.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace bvf { namespace uniques {

const int Categories = 9;           // career slot +0x2F4: one u32 per performance category
const int VisualKinds = 5;          // hood, rims, spoiler, vinyl, widebody
const int MaxVisualWaiting = 5;
const uint8_t TypeVisual = 1, TypePerformance = 2;

// The challenge part byte (WorldChallenge +0x15) of each visual kind, its car part slot (-1: every car has some).
struct VisualKind
{
    uint8_t id;
    int partSlot;
    const char* name;
};
extern const VisualKind Visuals[VisualKinds];
// Unique performance part id 1-10 to category (UniquePerf_IdToCategory 0x502240), -1 for none.
int category(int id);
int visualKindOf(uint8_t partByte);

struct Car
{
    uint32_t model = 0;
    int outruns = 0, waitingPerformance = 0, waitingVisual = 0, earned = 0, nextVisual = 0;
};

class State
{
public:
    std::string profile;
    std::vector<Car> cars;

    std::string text(const std::function<std::string(uint32_t)>& carName) const;
    // every: OutrunsPerPart, for lines of older versions.
    void parse(const std::string& text, int every);
    int index(uint32_t model, bool add);

    // An outrun won with model: missing = performance categories the car lacks; visual = it has a visual kind.
    // Returns the type earned (TypePerformance, TypeVisual) or 0.
    int outrunWon(uint32_t model, int every, int missing, bool visual);
    // The pick screen of a challenge of type closed; visualKind for a visual one. False when nothing was waiting.
    bool used(uint32_t model, int type, int visualKind);
};

// The performance challenge to offer: the one with most categories the car lacks, -1 when none lacks any.
// parts: each challenge's 3 part bytes; has: the car's unique flags.
int pickPerformance(const std::vector<const uint8_t*>& parts, const bool has[Categories]);

}}}

#endif /* !UG2_BVF_UNIQUES_H_ */
