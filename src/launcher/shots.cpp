// Start-up screen shots on request, for driving the launcher remotely: one stat a second, the game's BMP writer
// (src/dev/screenshot.cpp) only when asked. Compiled into DEV_TOOLS builds only.

#include "shots.h"
#include "../dev/screenshot.h"
#include <platform/log.h>
#include <cstdio>
#include <sys/stat.h>

namespace ug2 { namespace launcher { namespace shots {

bool Requests::frame(const cfgui::Canvas& canvas, uint64_t nowUs)
{
    if (m_checked && nowUs - m_checkedUs < 1000000)
        return false;
    m_checked = true;
    m_checkedUs = nowUs;
    const std::string request = m_folder + "/shot_c.req", shot = m_folder + "/shot_c.bmp";
    struct stat info;
    if (stat(request.c_str(), &info) != 0)
        return false;
    bool written = false;
    screenshot::write(shot.c_str(), canvas.pixels, uint32_t(canvas.width), uint32_t(canvas.height),
                      uint32_t(canvas.stride), &written);
    if (!written)
    {
        pf::logError("launcher: writing %s failed", shot.c_str());
        return false;
    }
    remove(request.c_str());
    pf::logInfo("launcher: shot of the start-up screen written to %s", shot.c_str());
    return true;
}

}}}
