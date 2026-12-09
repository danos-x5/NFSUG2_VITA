#ifndef UG2_CLOUD_SAVES_H_
#define UG2_CLOUD_SAVES_H_

// The game's cloud saves: with cloud_saves on, C:\save is the folder the launcher synced for this username; builds
// with TLS upload each save (src/cloud/uploader.h).

#include <string>

namespace ug2 { namespace cloud {

// At boot, before guest code runs.
void configureGame(const std::string& dataFolder);

}}

#endif
