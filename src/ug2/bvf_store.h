#ifndef UG2_BVF_STORE_H_
#define UG2_BVF_STORE_H_

// Bayview Forever's side files: <game folder>/BayviewForever/<feature>/<profile>/..., as the PC mod lays them out.
// Host paths only; no game access.

#include <string>
#include <vector>

namespace ug2 { namespace bvf { namespace store {

// The folder name the Virtual Garage and Endless Career use: letters, digits, space, - and _ kept, others _.
std::string safeName(const std::string& profile);
// Covers and Unique Parts use the name as it is; false for a name a folder can't have.
bool rawNameOk(const std::string& profile);

bool makeFolders(const std::string& path);
bool exists(const std::string& path);
bool readFile(const std::string& path, std::string* data);
// Through a temporary file renamed over the old one.
bool writeFile(const std::string& path, const std::string& data);
bool removeFile(const std::string& path);
// File names in a folder (no folders, no . or ..).
std::vector<std::string> list(const std::string& folder);

}}}

#endif /* !UG2_BVF_STORE_H_ */
