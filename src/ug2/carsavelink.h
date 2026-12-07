#ifndef UG2_CARSAVELINK_H_
#define UG2_CARSAVELINK_H_

// carsave joined to the game: player 1's car records (0x83AD90), DefaultStockCars (0x516500) and the side file in
// the profile's save folder.

#include <lib/winapp.h>

namespace ug2 { namespace carsavelink {

// After the profile load (0x5344D0) filled player 1's profile.
void afterProfileLoad(win32::WinApplication* app, x86::CPU& cpu);

}}

#endif /* !UG2_CARSAVELINK_H_ */
