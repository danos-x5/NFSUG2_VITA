// Stand-in for the translated server.dll's layout: no file (an empty SHA-256), nothing to map.
#ifndef UG2SRV_LAYOUT_H_
#define UG2SRV_LAYOUT_H_
#include <x86.h>

namespace ug2srv { namespace layout {

constexpr const char* exeSha256 = "";
constexpr x86::reg32 exeSize = 0;
constexpr x86::reg32 imageBase = 0x300000;
constexpr x86::reg32 headerSize = 0x1000;
constexpr x86::reg32 entryPoint = 0;
constexpr x86::reg32 preferredBase = 0x10000000;
constexpr x86::reg32 sizeOfImage = 0;

struct ImageSection
{
    const char* name;
    x86::reg32  address;
    x86::reg32  virtualSize;
    x86::reg32  fileOffset;
    x86::reg32  rawSize;
    const char* sha256;
};
constexpr ImageSection sections[] = { { "", 0, 0, 0, 0, "" } };

struct Export
{
    const char* name;
    x86::reg32  ordinal;
    x86::reg32  address;
};
constexpr Export exports[] = { { "", 0, 0 } };

struct ImportSlot
{
    x86::reg32  slot;
    x86::reg32  shim;
};
constexpr ImportSlot imports[] = { { 0, 0 } };

}}

#endif /* !UG2SRV_LAYOUT_H_ */
