// Pack car geometry (GEOMETRY.BIN) whose models B to D copy model A: simpler ones made from A at install with
// meshoptimizer.
#pragma once
#include "../binary/bytes.h"
#include <functional>
#include <string>

namespace ug2 { namespace carpack { namespace lods {

// The rule's version; another one outdates a car set.
const int Version = 1;

inline std::string conversion()
{
    return "lods " + std::to_string(Version);
}

// A stamp's conversion without this rule's part (none before 0.9.9).
inline std::string without(const std::string& convert)
{
    return convert.substr(0, convert.find(" lods "));
}

// Model B, C and D targets: share of model A's triangles (stock medians), most error in metres, seams movable.
struct Targets
{
    float ratio[3] = { 0.55f, 0.22f, 0.09f };
    float error[3] = { 0.05f, 0.10f, 0.20f };
    bool permissive[3] = { false, true, true };
};

struct MeshStats
{
    unsigned trisBefore = 0, trisAfter = 0, groupsBefore = 0, groupsAfter = 0, vertsBefore = 0, vertsAfter = 0;
};

struct Report
{
    unsigned solids = 0, rebuilt = 0, kept = 0;
    unsigned trisBefore[3] = {}, trisAfter[3] = {};      // rebuilt models B, C, D
    unsigned groupsBefore[3] = {}, groupsAfter[3] = {};
    uint64_t solidBytesBefore = 0, solidBytesAfter = 0;  // rebuilt models, unpacked
    float kitCopied = 0;                                 // default kit's model A triangles copied at B or C
    std::string firstKept;                               // a copied model left as it was, and why
};

// Rebuilds a solid's mesh with about target triangles; false keeps it.
bool simplifySolid(const bin::Bytes& solid, unsigned target, float error, bool permissive, bin::Bytes* out,
                   MeshStats* stats, std::string* why);

// Called per rebuilt model; false cancels.
using Tick = std::function<bool(unsigned done, unsigned total)>;

// Rebuilds in's copied models into out; converted stays false (out untouched) for a car with real lower models. The
// same bytes and report for any number of threads.
bool lodFile(const std::string& in, const std::string& out, bool* converted, Report* report, std::string* why,
             const Tick& tick = nullptr, const Targets& targets = Targets(), unsigned threads = 1);

} } }
