// Online menu: the Vita's system fonts, drawn on a thread of their own; the bundled font elsewhere.
#ifndef UG2_ONLINEMENU_FONT_H_
#define UG2_ONLINEMENU_FONT_H_

#ifdef DEV_SETTINGS

#include "onlinemenu_draw.h"

namespace ug2 { namespace onlinemenu {

GlyphSource& systemFont();
// Begins opening the fonts, once; ready() tells when.
void openSystemFont();

}}

#endif

#endif
