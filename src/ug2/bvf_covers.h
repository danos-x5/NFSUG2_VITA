#ifndef UG2_BVF_COVERS_H_
#define UG2_BVF_COVERS_H_

// Stage 6 covers: after the career, race wins earn DVD and magazine covers per car model, and every version of a
// cover picture is kept in <root>/cover-archive/<profile>/<cover>/NNN.cover. State per profile in
// <root>/cover-archive/<profile>/covers-state.txt, as the PC mod keeps it. No game access.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace bvf { namespace covers {

const size_t PictureBytes = 0x100000, FileHeader = 0x24, FileSize = FileHeader + PictureBytes;

// The game's MC02 checksum (0x6FE173).
uint32_t checksum(const uint8_t* p, size_t n);
// A whole, undamaged cover picture file.
bool validPicture(const std::string& data);

// A showcase's cover kind from its photo type (+0x24): 1 magazine, 2 DVD, 0 neither.
int kindOf(uint8_t photoType);

struct Showcase
{
    uint32_t key = 0;
    int kind = 0;
};

class State
{
public:
    std::string profile;                // "" = none loaded
    int seq = 0;
    struct Wins { uint32_t model; int wins; };
    struct Cover { uint32_t key; uint32_t waitingFor; int lastShot; };
    std::vector<Wins> wins;
    std::vector<Cover> covers;

    std::string text(const std::function<std::string(uint32_t)>& carName) const;
    void parse(const std::string& text);

    int coverIndex(uint32_t key, bool add);
    // One race won with model: its win count.
    int addWin(uint32_t model);
    // Earns a cover of kind for model: the one shot longest ago, not waiting already. Index into showcases or -1.
    int earn(int kind, uint32_t model, const std::vector<Showcase>& showcases, int maxWaiting);
    uint32_t waitingFor(uint32_t key) const;
    void shot(uint32_t key);
};

// "Magazine 7" / "DVD 3" for showcase index i, counted as the game names its picture files.
std::string coverName(const std::vector<Showcase>& showcases, int index);

// Archive versions (NNN.cover numbers, oldest first) of a folder's file names.
std::vector<int> archiveNumbers(const std::vector<std::string>& names);

}}}

#endif /* !UG2_BVF_COVERS_H_ */
