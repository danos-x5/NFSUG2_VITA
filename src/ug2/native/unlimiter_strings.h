#ifndef UG2_UNLIMITER_STRINGS_H_
#define UG2_UNLIMITER_STRINGS_H_

// NFSU2 Unlimiter's strings, which its Binary step adds to the language files on the PC, merged into the loaded
// language table instead.

#include <lib/winapp.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace unlimiter { namespace strings {

const int Count = 20;
extern const char* const Keys[Count];

struct Entry
{
    uint32_t hash, text;    // text: guest address
};

// The language index's texts (language.h's order); Korean, Chinese, Japanese get English.
std::vector<std::string> texts(int languageIndex);
// add_or_update_string for each (hash, text): sorted by hash as the game searches, an existing hash takes the text.
std::vector<Entry> merge(const std::vector<Entry>& table, const std::vector<Entry>& added);
// Guest bytes a table of entries needs with the texts added (the longest language's).
x86::reg32 blockBytes(x86::reg32 entries);
// The merge into a guest block of capacity bytes, for a language index; the number of texts merged.
int mergeInto(x86::reg32 block, x86::reg32 capacity, int languageIndex);
// After a language table load: the texts merged into the game's table (0x8383D8, 0x8383D0) when Extra Customization
// is on; returns the number of texts merged.
int languageLoaded();
// Wraps LoaderLanguage 0x5125B0.
void install(win32::WinApplication& app);

}}}

#endif /* !UG2_UNLIMITER_STRINGS_H_ */
