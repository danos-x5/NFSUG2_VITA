#ifndef LAUNCHER_SHOTS_H_
#define LAUNCHER_SHOTS_H_

// Start-up screen shots on request, DEV_TOOLS only: shot_c.req in the game folder asks for the shown frame as
// shot_c.bmp; the request is deleted once the shot is written.

#include "cfgui.h"
#include <cstdint>
#include <string>

namespace ug2 { namespace launcher { namespace shots {

class Requests
{
public:
    explicit Requests(const std::string& folder) : m_folder(folder) {}
    // After each drawn frame; looks for a request once a second.
    bool frame(const cfgui::Canvas& canvas, uint64_t nowUs);

private:
    std::string m_folder;
    uint64_t m_checkedUs = 0;
    bool m_checked = false;
};

}}}

#endif
