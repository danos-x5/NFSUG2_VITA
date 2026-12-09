// Online menu: the game's own event icons, read from the textures it has loaded. No game access; host tested.
#ifndef UG2_ONLINEMENU_ICONS_H_
#define UG2_ONLINEMENU_ICONS_H_

#ifdef DEV_SETTINGS

#include "onlinemenu_draw.h"

namespace ug2 { namespace onlinemenu {

const int EventIcons = 6;
// By RaceKind; texture pack GLOBAL of GlobalB, as the race card and the world's event markers (GLOBALB, XEE_EVENT_*) show.
extern const char* const EventTextures[EventIcons];
uint32_t textureHash(const char* name);
// By RaceKind: the world map's <TYPE>EVENTINDICATOR colours, the dark ones lighter in the same hue.
extern const uint32_t EventColors[EventIcons];

struct GameTexture
{
    const uint8_t* pixels;      // the first level
    uint32_t       bytes;
    int            width, height;
    uint8_t        format;      // TextureInfo +0x4A
};
const uint8_t FormatArgb = 0x20, FormatDxt3 = 0x24, FormatDxt5 = 0x26;

// A white mask's alpha: cropped, halved, its strongest part opaque. False: another format, or empty.
bool iconFromTexture(const GameTexture& texture, IconBitmap* out);

// Puts the game's icons in the atlas as they are found; the drawn ones stay for the rest.
class EventIconLoader
{
public:
    typedef bool (*Find)(uint32_t hash, GameTexture* out);
    static const int Tries = 20;
    static const int64_t EveryUs = 500000;
    // True when icons changed. missing: the types given up on, as bits, once.
    bool step(int64_t nowUs, Find find, Glyphs& glyphs, uint32_t* missing);
    uint32_t found() const { return m_found; }

private:
    uint32_t m_found = 0;
    int      m_tries = 0;
    int64_t  m_next = 0;
};

}}

#endif

#endif
