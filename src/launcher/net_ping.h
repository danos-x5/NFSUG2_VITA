#ifndef LAUNCHER_NET_PING_H_
#define LAUNCHER_NET_PING_H_

// The Online tab's ping of the free-roam server: one relay ServerPing over UDP (src/roam/relay.h), no join.

#include <string>

namespace ug2 { namespace launcher { namespace net {

// a.b.c.d:port; false when it is not one.
bool parseAddress(const std::string& text, unsigned* ip, unsigned* port);
// The round trip in *ms; false with *error when no ServerPong comes within timeoutMs. The network must be up.
bool ping(const std::string& address, int timeoutMs, int* ms, std::string* error);

}}}

#endif
