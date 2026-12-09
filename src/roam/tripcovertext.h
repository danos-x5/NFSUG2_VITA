#ifndef ROAM_TRIPCOVERTEXT_H
#define ROAM_TRIPCOVERTEXT_H

// The cover's lines in the Revived fork's mp_cover format, in the online menu's fourteen languages.

#include "tripcover.h"

#include <string>

namespace roam { namespace tripcover {

// The table row of a language_name(); 0 is English.
int languageOf(const char* name);
// UTF-8 lines, each led by its look (tripcoverpicture.h).
std::string lines(const TripCoverState& s, int language);

}}

#endif
