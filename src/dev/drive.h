#ifndef DEV_DRIVE_H_
#define DEV_DRIVE_H_

#include <cstddef>
#include <cstdint>

// Blind driver for the free-roam benchmark: seeded synthetic pad input, so runs repeat. DEV_TOOLS only.

namespace ug2 { namespace drive {

const bool available = true;

// Before guest code runs: installs the pad poll hook.
void configure(uint32_t seed);

// Game thread: player 0's car is ready to drive, or no longer is.
void start();
void stop();

// Any thread: player 0's position, speed and driving state as text.
void describe(char* text, size_t size);

}}

#endif /* !DEV_DRIVE_H_ */
