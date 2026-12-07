// NFSU2 Unlimiter's Body Shop icons: the pack loaded into the game; see unlimiter_icons.h.

#include "unlimiter_icons.h"
#include "unlimiter_guest.h"
#include "../mods_runtime.h"

#include <lib/memmap.h>
#include <platform/log.h>
#include <platform/perf.h>

namespace ug2 { namespace unlimiter { namespace icons {

namespace
{

const x86::reg32 LoadChunks = 0x577ab0;     // cdecl (data, bytes)
const char* const PackName = "UNLIMITER_ICONS";
bool s_tried = false;
int s_loaded = 0;

}

int load(win32::WinApplication* app, x86::CPU& cpu)
{
    if (s_tried || !modrt::unlExtraCustomization)
        return s_loaded;
    s_tried = true;
    std::vector<std::string> skipped;
    const std::vector<controlspack::Picture> pictures = find(gameFolder(), &skipped);
    for (const std::string& path : skipped)
        pf::logError("unlimiter: %s is not a DXT3 icon, skipped", path.c_str());
    if (pictures.empty())
    {
        pf::logInfo("unlimiter: no Body Shop icons in %s or %s%s: their categories show no picture", DataFolder,
                    HandPlacedFolder, IconFolder);
        return 0;
    }
    const std::vector<uint8_t> pack = controlspack::buildIconPack(PackName, pictures);
    win32::MemMap* block = win32::MemMap::tryCreate(x86::reg32(pack.size()), win32::MemMap::Low, pf::perf::AllocOther);
    if (!block)
    {
        pf::logError("unlimiter: no guest room for the Body Shop icons");
        return 0;
    }
    const x86::reg32 at = block->getBlockStart();
    for (size_t i = 0; i < pack.size(); ++i)
        rc::st8(at + x86::reg32(i), pack[i]);
    // NFSU2 Unlimiter 3.1.1.1337 Body Shop icons: FrontB's textures the Binary step adds, as a pack of their own
    if (!native::unl::callAt(app, cpu, LoadChunks, { at, x86::reg32(pack.size()) }, 0))
        return 0;
    s_loaded = int(pictures.size());
    pf::logInfo("unlimiter: %d Body Shop icons loaded (%u bytes)", s_loaded, unsigned(pack.size()));
    return s_loaded;
}

}}}
