#ifndef PLATFORM_IMETEXT_H_
#define PLATFORM_IMETEXT_H_

// Text of the on-screen keyboard: UTF-16 to clean UTF-8 within limits. Host tested.

#include <cstddef>
#include <cstdint>

namespace pf { namespace ime {

// Characters and bytes a text keeps.
struct TextLimits
{
    uint32_t characters;
    uint32_t bytes;         // without the final 0
};

// False for controls, bidirectional overrides and noncharacters.
bool textCharacter(uint32_t code);
// UTF-8 of text, whole characters only; bytes written.
size_t utf8FromUtf16(const char16_t* text, size_t length, const TextLimits& limits, char* out, size_t size);
// Next character of UTF-8 text; 0xFFFD for bad bytes.
uint32_t nextUtf8(const char** text);

}}

#endif
