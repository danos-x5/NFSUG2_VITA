#ifndef DEV_HITCH_H_
#define DEV_HITCH_H_

// Hitch log (hitch_log=on): a line per slow present with its dominant cause, window totals, a summary per race.
// DEV_TOOLS only.

#include <lib/winapp.h>
#include <platform/perf.h>

namespace ug2 { namespace hitch {

// The hitch_log setting.
bool enabled();

// Runs body, counted as perf event Calls (and Calls + 1 for its time) while the hitch log is on.
template <pf::perf::Event Calls, typename Body>
inline void timed(Body body)
{
    if (!pf::perf::hitch())
    {
        body();
        return;
    }
    const uint32_t start = pf::perf::now();
    body();
    pf::perf::event(Calls, 1);
    pf::perf::event(pf::perf::Event(Calls + 1), pf::perf::now() - start);
}

// Before guest code runs, on the game thread: hooks the frame and the timed load calls.
void configure(win32::WinApplication& app);

}}

#endif /* !DEV_HITCH_H_ */
