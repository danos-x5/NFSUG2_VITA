#ifndef LAUNCHER_NET_NAME_H_
#define LAUNCHER_NET_NAME_H_

// Claims an online name at the free-roam server: NameClaim, Challenge, Prove, NameAnswer (src/roam/relay.h) over UDP.

#include "usernames.h"

namespace ug2 { namespace launcher { namespace net {

const int ClaimTimeoutMs = 3000;

// The network must be up.
Claim claimName(const std::string& address, const identity::Identity& identity, const std::string& name, int timeoutMs);

}}}

#endif
