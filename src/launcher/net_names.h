#ifndef LAUNCHER_NET_NAMES_H_
#define LAUNCHER_NET_NAMES_H_

// nfsu2.xyz from the launcher: one GET /names when the player asks, and the passphrase's PBKDF2 with mbedTLS.

#include "usernames.h"

namespace ug2 { namespace launcher { namespace net {

const long NamesTimeoutMs = 8000;

// The network must be up.
Claim checkName(const std::string& server, const std::string& name, const std::string& token);
// The Online tab's check: one small GET, timed.
bool pingServer(const std::string& server, long timeoutMs, int* ms);
bool pbkdf2(const uint8_t* password, size_t passwordBytes, const uint8_t* salt, size_t saltBytes, unsigned rounds,
            uint8_t* out, size_t outBytes);

}}}

#endif
