#ifndef UG2_NATIVE_UNLIMITER_ICONS_H_
#define UG2_NATIVE_UNLIMITER_ICONS_H_

// NFSU2 Unlimiter's Body Shop icons, which its Binary step adds to FrontB on the PC: read from its release zip's
// files (downloaded data) or a hand-placed copy and loaded as one texture pack.

#include "../controlspack.h"
#include <lib/winapp.h>
#include <string>
#include <vector>

namespace ug2 { namespace unlimiter { namespace icons {

// A .dds file's first level when it is DXT3 with power-of-two sides from 4 to 512; false for anything else.
bool readDds(const std::vector<uint8_t>& file, const std::string& name, controlspack::Picture* out);
// Each icon from the hand-placed folder, else the downloaded data; files that do not read as icons are skipped
// (named in *skipped).
std::vector<controlspack::Picture> find(const std::string& gameFolder, std::vector<std::string>* skipped = nullptr);
// Once, with Extra Customization on: the icons found as one pack through LoadChunks 0x577AB0; how many loaded.
int load(win32::WinApplication* app, x86::CPU& cpu);

}}}

#endif /* !UG2_NATIVE_UNLIMITER_ICONS_H_ */
