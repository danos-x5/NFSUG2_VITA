// server.dll as a second guest module. Ported from th0mk/nfsu2-web runtime/module.c (archived 9 Nov 2026, 9e02302,
// MIT, src/roam/LICENSE.nfsu2-web); port changes: C++ over our kernel32 hooks, its base 0x300000 (his 0xA00000 is our
// heap), the import slots bound to shims at fake addresses, no socket bookkeeping or srvcycle test. DEV_SETTINGS builds
// only for now: a release build installs nothing (LoadLibraryA("server") fails as before).
#include "guestmodule.h"

#ifdef DEV_SETTINGS

#include <server/ug2srv.h>
#include <server/ug2srv_layout.h>

#include <lib/guest.h>
#include <lib/winapp.h>
#include <platform/filesystem.h>
#include <platform/log.h>
#include <platform/sha256.h>
#include <recomp.h>
#include <winapi/kernel32.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ug2 { namespace guestmodule
{

namespace
{

namespace L = ug2srv::layout;
using win32::DWORD;
using win32::HMODULE;

const x86::reg32 DllProcessDetach = 0, DllProcessAttach = 1;
const x86::reg32 ModNotFound = 126, ProcNotFound = 127, BadExeFormat = 193, DllInitFailed = 1114;
const char* const Name = "server.dll";
const char* const GuestPath = "C:\\server.dll";

std::string s_folder;
int s_refs, s_loads, s_refused;
bool s_mapped;

bool isTranslated()
{
    return L::exeSha256[0] != 0;
}

// "server", "SERVER.DLL", "C:\\x\\server.dll": "server.dll" (Windows adds ".dll" without an extension).
std::string normalName(const char* in)
{
    const char* b = in;
    for (const char* p = in; *p; ++p)
        if (*p == '\\' || *p == '/')
            b = p + 1;
    std::string n(b);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(tolower(c)); });
    if (!n.empty() && n.back() == '.')
        n.pop_back();
    else if (n.find('.') == std::string::npos)
        n += ".dll";
    return n;
}

bool known(const char* name)
{
    return normalName(name) == Name;
}

// The DLL's stdcall entry with three arguments, on the caller's thread, the CPU put back after.
x86::reg32 callEntry(win32::WinApplication* app, x86::CPU& cpu, x86::reg32 reason)
{
    const x86::CPU save = cpu;
    cpu.esp = (cpu.esp - 1024u) & ~15u;
    const x86::reg32 args[3] = { L::imageBase, reason, 0 };
    for (int i = 2; i >= 0; --i)
    {
        cpu.esp -= 4;
        rc::st32(cpu.esp, args[i]);
    }
    native::callGuest(app, cpu, L::entryPoint);
    const x86::reg32 result = cpu.eax;
    cpu = save;
    return result;
}

bool readFile(std::vector<uint8_t>* data, std::string* path)
{
    *path = s_folder + "/" + pf::resolveCase(s_folder + "/", Name);
    FILE* f = fopen(path->c_str(), "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data->resize(size > 0 ? size_t(size) : 0);
    const bool ok = size > 0 && fread(data->data(), 1, data->size(), f) == data->size();
    fclose(f);
    return ok;
}

// Headers and sections at the base, the rest zero; the file's HIGHLOW relocations moved; the import slots bound.
bool map(x86::reg32* error)
{
    std::vector<uint8_t> file;
    std::string path;
    if (!readFile(&file, &path))
    {
        pf::logInfo("module: %s not found in the game folder: LAN hosting is not available", Name);
        *error = ModNotFound;
        return false;
    }
    const std::string sha = pf::sha256Hex(file.data(), file.size());
    if (sha != L::exeSha256 || file.size() != L::exeSize)
    {
        if (!s_refused++)
            pf::logError("module: %s (%u bytes, SHA-256 %s) is not the file this build was translated from (%u bytes, "
                         "SHA-256 %s): not loaded, LAN hosting is not available", path.c_str(), unsigned(file.size()),
                         sha.c_str(), unsigned(L::exeSize), L::exeSha256);
        *error = BadExeFormat;
        return false;
    }
    x86::reg8* const image = native::host(L::imageBase);
    memset(image, 0, L::sizeOfImage);
    memcpy(image, file.data(), std::min<size_t>(L::headerSize, file.size()));
    for (const L::ImageSection& s : L::sections)
    {
        const x86::reg32 n = std::min(s.rawSize, s.virtualSize);
        if (s.address + n > L::imageBase + L::sizeOfImage || s.fileOffset + n > file.size())
        {
            *error = BadExeFormat;
            return false;
        }
        memcpy(native::host(s.address), file.data() + s.fileOffset, n);
    }
    const x86::reg32 header = L::imageBase + rc::ld32(L::imageBase + 0x3c);
    const x86::reg32 relocs = L::imageBase + rc::ld32(header + 24 + 96 + 5 * 8);
    const x86::reg32 relocSize = rc::ld32(header + 24 + 96 + 5 * 8 + 4);
    const x86::reg32 delta = L::imageBase - L::preferredBase;
    unsigned fixups = 0;
    for (x86::reg32 off = 0; off + 8 <= relocSize;)
    {
        const x86::reg32 page = rc::ld32(relocs + off), size = rc::ld32(relocs + off + 4);
        if (size < 8)
            break;
        for (x86::reg32 k = 8; k + 2 <= size; k += 2)
        {
            const x86::reg32 entry = rc::ld16(relocs + off + k), type = entry >> 12;
            const x86::reg32 at = L::imageBase + page + (entry & 0xfff);
            if (type == 0)
                continue;
            if (type != 3 || at + 4 > L::imageBase + L::sizeOfImage)
            {
                pf::logError("module: %s: relocation type %u at 0x%08x", Name, type, at);
                *error = BadExeFormat;
                return false;
            }
            rc::st32(at, rc::ld32(at) + delta);
            ++fixups;
        }
        off += size;
    }
    rc::st32(header + 24 + 28, L::imageBase);
    for (const L::ImportSlot& i : L::imports)
        rc::st32(i.slot, i.shim);
    pf::logInfo("module: %s mapped at 0x%08x-0x%08x from %s (SHA-256 checked, %u fixups, %u imports bound)", Name,
                L::imageBase, L::imageBase + L::sizeOfImage, path.c_str(), fixups,
                unsigned(sizeof(L::imports) / sizeof(L::imports[0])));
    return true;
}

HMODULE load(win32::WinApplication* app, x86::CPU& cpu, const char*, DWORD* error)
{
    *error = ModNotFound;
    if (!isTranslated())
    {
        pf::logInfo("module: %s was not translated into this build (none in the game folder when it was built): LAN "
                    "hosting is not available", Name);
        return 0;
    }
    if (s_mapped)
    {
        ++s_refs;
        *error = 0;
        return L::imageBase;
    }
    x86::reg32 why = ModNotFound;
    if (!map(&why))
    {
        *error = why;
        return 0;
    }
    s_mapped = true;
    s_refs = 1;
    ++s_loads;
    const x86::reg32 ok = callEntry(app, cpu, DllProcessAttach);
    pf::logInfo("module: %s DllMain(PROCESS_ATTACH) -> %u (load %d)", Name, ok, s_loads);
    if (!ok)
    {
        callEntry(app, cpu, DllProcessDetach);
        s_mapped = false;
        s_refs = 0;
        *error = DllInitFailed;
        return 0;
    }
    *error = 0;
    return L::imageBase;
}

bool release(win32::WinApplication* app, x86::CPU& cpu, HMODULE module)
{
    if (!isTranslated() || module != L::imageBase)
        return false;
    if (!s_mapped || --s_refs > 0)
        return true;
    const x86::reg32 r = callEntry(app, cpu, DllProcessDetach);
    s_mapped = false;
    pf::logInfo("module: %s DllMain(PROCESS_DETACH) -> %u, unloaded (pages kept)", Name, r);
    return true;
}

HMODULE handle(const char*)
{
    return s_mapped ? L::imageBase : 0;
}

x86::reg32 proc(HMODULE module, const char* name, x86::reg32 ordinal, DWORD* error)
{
    *error = module == L::imageBase && s_mapped ? ProcNotFound : ModNotFound;
    if (*error == ModNotFound)
        return 0;
    for (const L::Export& e : L::exports)
        if ((name && !strcmp(name, e.name)) || (!name && ordinal == e.ordinal))
        {
            *error = 0;
            return e.address;
        }
    return 0;
}

const char* path(HMODULE module)
{
    return isTranslated() && module == L::imageBase && s_mapped ? GuestPath : nullptr;
}

const win32::kernel32::GuestModules s_modules = { &known, &load, &release, &handle, &proc, &path };

}

void install(win32::WinApplication* app, const std::string& gameFolder)
{
    s_folder = gameFolder;
    ug2srv::registerMethods(app);
    win32::kernel32::setGuestModules(&s_modules);
    if (isTranslated())
        pf::logInfo("module: %s translated into this build, at 0x%08x when the game loads it", Name, L::imageBase);
}

bool translated()
{
    return isTranslated();
}

bool available()
{
    static int s_checked;
    if (!s_checked)
    {
        std::vector<uint8_t> file;
        std::string path;
        s_checked = isTranslated() && readFile(&file, &path) && file.size() == L::exeSize
                    && pf::sha256Hex(file.data(), file.size()) == L::exeSha256 ? 1 : -1;
        pf::logInfo("module: %s %s", Name, s_checked > 0 ? "is in the game folder: this game can host LAN races"
                    : isTranslated() ? "is not in the game folder, or another file: no LAN hosting"
                    : "was not translated into this build: no LAN hosting");
    }
    return s_checked > 0;
}

bool mapped()
{
    return s_mapped;
}

int loads()
{
    return s_loads;
}

}}

#else

namespace ug2 { namespace guestmodule
{

void install(win32::WinApplication*, const std::string&) {}
bool translated() { return false; }
bool available() { return false; }
bool mapped() { return false; }
int loads() { return 0; }

}}

#endif
