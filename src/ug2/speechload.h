#ifndef UG2_SPEECHLOAD_H_
#define UG2_SPEECHLOAD_H_

#include <lib/winapp.h>

// Guard of the speech sets' load callbacks: a .csi that is not its file would overwrite the heap when registered.
namespace ug2 { namespace speechload
{

// Before guest code runs.
void configure(win32::WinApplication& app);

}}

#endif /* !UG2_SPEECHLOAD_H_ */
