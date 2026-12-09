#ifndef ROAM_WORLDS_H_
#define ROAM_WORLDS_H_

// Free roam's worlds as th0mk's page has them: main, World 1-4, own by name. Pure: name rules
// and the bytes of nfsu2.xyz's /players?rooms= counts.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace roam { namespace worlds
{

const int Fixed = 4;
const int NoGhost = 4;          // th0mk: Ghost mode off for everyone in World 4
const int NameMax = 32;         // characters
const int NameBytes = 63;       // th0mk's ROOM_BYTES
extern const char* const Names[Fixed];

// rc_room_hash: capitals and blanks ignored; 0 the main world.
uint32_t hash(const std::string& name);
// World number 1-4 however typed; 0 otherwise.
int numberOf(const std::string& name);
bool same(const std::string& a, const std::string& b);

enum class Check : uint8_t { Ok, Empty, Long, Sign, Blocked };
// Checks a typed name; the tidied one goes into name.
Check check(const std::string& typed, std::string* name);

// Rooms th0mk's page counts: main, World 1-4, own current.
std::vector<uint32_t> rooms(const std::string& current);
std::string countsPath(const std::vector<uint32_t>& rooms);
std::string countsRequest(const std::string& host, uint16_t port, bool secure, const std::string& path,
                          const std::string& userAgent);
// HTTP/1.1 answer: 1 whole, 0 wants more, -1 broken.
int httpAnswer(const std::string& bytes, bool closed, int* status, std::string* body);
// /players' spots, else rooms, in asked order; -1 missing.
bool countsOf(const std::string& body, size_t asked, std::vector<int>* counts);

}}

#endif
