#ifndef LAUNCHER_ACCOUNT_NET_H_
#define LAUNCHER_ACCOUNT_NET_H_

// nfsu2.xyz accounts from the launcher (th0mk's server-rs names.rs and vault.rs): a name's claim, and a new
// passphrase's box and claim, through curl.

#include "../ug2/xyz_web.h"
#ifdef NFSU_XYZ_ACCOUNTS
#include "../cloud/vault.h"
#endif
#include "usernames.h"

namespace ug2 { namespace launcher { namespace net {

const long AccountTimeoutMs = 15000;

// "https://nfsu2.xyz" or a test server's "http://127.0.0.1:port".
std::string baseUrl(const xyzweb::Server& server);
// GET /names?name= with the token as Bearer.
Claim askName(const std::string& base, const std::string& name, const std::string& token);
#ifdef NFSU_XYZ_ACCOUNTS
// PUT /vault an empty box, then POST /names; network up.
Created makeAccount(const std::string& base, const std::string& phrase, const std::string& name, std::string* token,
                    cloud::Random random);
#endif
// The JSON body of a claim.
std::string claimBody(const std::string& name);

}}}

#endif
