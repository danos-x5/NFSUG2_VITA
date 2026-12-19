#ifndef UPDATER_NET_H_
#define UPDATER_NET_H_

// The update check and download over the launcher's libcurl transport (src/launcher/net_curl.cpp).

#include "update.h"
#include "../launcher/net.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace ug2 { namespace update { namespace net {

using launcher::net::Result;
using launcher::net::start;
using launcher::net::stop;
using launcher::net::fetch;
using launcher::net::download;

// Downloads to path + ".part" (resuming it), checks size and SHA-256, then renames it to path.
Result fetchVpk(const Manifest& manifest, const std::string& path, const std::atomic<bool>* abort,
                std::atomic<uint64_t>* done, std::string* error);

}}}

#endif
