#pragma once

#include <HalGPIO.h>

// dip-7cg.76.17: a key contact is closed right now, read from the pins
// (HalGPIO::rawInputActive), before the debounced input sees a press. The
// stop check long work on the main loop or the render task asks, to give way.
namespace key_contact {
inline bool closed() { return gpio.rawInputActive(); }
}  // namespace key_contact
