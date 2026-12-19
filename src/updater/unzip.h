#ifndef UPDATER_UNZIP_H_
#define UPDATER_UNZIP_H_

// Unpacks a VPK: a plain zip of stored and deflated entries, read with zlib. No zip64, encryption or unsafe names.

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace update {

struct ZipEntry
{
    std::string name;
    uint16_t method = 0;
    uint32_t crc = 0;
    uint64_t packed = 0, size = 0;
    uint64_t offset = 0;        // of the local header
};

// The entries of the central directory; at most maxTotal bytes unpacked.
bool listZip(const std::string& path, uint64_t maxTotal, std::vector<ZipEntry>* entries, std::string* error);
bool unzip(const std::string& path, const std::vector<ZipEntry>& entries, const std::string& dir,
           const std::atomic<bool>& abort, std::atomic<uint64_t>& done, std::string* error);
bool safeName(const std::string& name);

}}

#endif
