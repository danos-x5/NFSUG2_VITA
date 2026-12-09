#ifndef UG2_ONLINE_GAME_H_
#define UG2_ONLINE_GAME_H_

// Online mode in the game: the online set against the mod settings files and the saved or shipped published values,
// with online_features and a local username; no network.

#ifdef DEV_SETTINGS
#include "online_identity.h"
#endif
#include <string>
#include <vector>

namespace ug2 { namespace online {

// The unmet requirements of the folder's mod settings; savedText and shippedText as read.
std::vector<std::string> gameUnmet(const std::string& gameFolder, const std::string& savedText,
                                   const std::string& shippedText, const char* version);
// Online mode for this run; why gets what stops it.
bool gameAvailable(const std::string& gameFolder, std::vector<std::string>* why);
#ifdef DEV_SETTINGS
// The identity file and name played under, from gameAvailable.
const identity::Identity& gameIdentity();
// Our server took another automatic name (dormant).
void gameRenamed(const std::string& name);
#endif

}}

#endif
