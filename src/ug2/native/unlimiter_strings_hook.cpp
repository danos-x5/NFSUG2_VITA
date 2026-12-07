// NFSU2 Unlimiter's language strings: the hook on the language table load; see unlimiter_strings.h.

#include "unlimiter_strings.h"
#include "../mods_runtime.h"

#include <lib/memmap.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <recomp.h>

namespace ug2 { namespace unlimiter { namespace strings {

namespace
{

using x86::reg32;

const reg32 LoaderLanguage = 0x5125b0;      // bChunkLoader of chunk 0x39000, called through its table
const reg32 TableEntries = 0x8383d8, TableCount = 0x8383d0;
const reg32 LanguageTable = 0x7f7020, LanguageTableEnd = 0x7f70d0, CurrentLanguage = 0x7f70d0;     // {id, name, file, ...}

win32::MethodPtr s_loader = nullptr;
win32::MemMap* s_block = nullptr;

// The language table's index of the current language id, -1 if none.
int currentLanguage()
{
    const reg32 id = rc::ld32(CurrentLanguage);
    for (reg32 e = LanguageTable; e < LanguageTableEnd; e += 16)
    {
        if (rc::ld32(e) == id)
            return int((e - LanguageTable) / 16);
    }
    return -1;
}

void loaderHook(win32::WinApplication* app, x86::CPU& cpu)
{
    s_loader(app, cpu);
    if (cpu.eax == 1)
        languageLoaded();
}

}

int languageLoaded()
{
    // NFSU2 Unlimiter 3.1.1.1337 [Main] EnableExtraCustomization: the strings its Binary step adds on the PC
    if (!modrt::unlExtraCustomization || texts(currentLanguage()).empty() || !rc::ld32(TableEntries))
        return 0;
    const reg32 need = blockBytes(rc::ld32(TableCount));
    if (!s_block || s_block->getBlockSize() < need)
    {
        // A table that outgrows the block (another language) takes a new one; the game keeps no pointer into the old.
        s_block = win32::MemMap::tryCreate(need, win32::MemMap::Low, pf::perf::AllocOther);
        if (!s_block)
        {
            pf::logError("unlimiter: no guest room for the language strings");
            return 0;
        }
    }
    return mergeInto(s_block->getBlockStart(), s_block->getBlockSize(), currentLanguage());
}

void install(win32::WinApplication& app)
{
    s_loader = app.replaceMethod(LoaderLanguage, loaderHook);
}

}}}
