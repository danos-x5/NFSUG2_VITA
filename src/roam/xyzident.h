#ifndef ROAM_XYZIDENT_H_
#define ROAM_XYZIDENT_H_

// Who this Vita is at nfsu2.xyz: the name to play under and the claim token for the switch's hello. The launcher makes
// the token from revived_passphrase; the game only reads it.

#include <string>
#include <vector>

namespace roam { namespace xyz {

std::string name();         // revived_name, else the Vita user name
std::string claimToken();   // cached token, "" without passphrase

// free_roam_blocked as the hello's block list.
std::vector<std::string> blocked();
// Changes free_roam_blocked; the next connection sends it.
bool block(const std::string& name);
bool unblock(const std::string& name);

} }

#endif
