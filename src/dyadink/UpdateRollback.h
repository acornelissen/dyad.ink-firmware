#pragma once

// dip-7cg.69: a firmware update that cannot draw its first screen is undone.
// With app rollback in the bootloader (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE),
// an image installed from the SD card or over Wi-Fi boots "pending verify";
// any reset before it is confirmed makes the bootloader go back to the image
// it replaced. The Arduino core would confirm it at once in initArduino();
// dyad.ink takes that over and confirms on the first screen drawn instead.
// An image flashed over USB is not pending and is unaffected.
namespace update_rollback {

#if FREEINK_DEVICE_DYADINK
// Confirms the running image if it is pending. Cheap and idempotent.
void confirm();
// The running slot and its state, e.g. "app1 valid", for the bench.
const char* describe();
#if DYADINK_BENCH
// Bench: installs the running image into the other slot as an update does
// and restarts into it. With `crashOnce`, the new boot aborts before its
// first screen, once, to prove the rollback. Returns only on failure.
bool installSelf(bool crashOnce);
// Called early in setup(): aborts this boot if installSelf(true) asked.
void crashIfAsked();
#endif
#else
inline void confirm() {}
#endif

}  // namespace update_rollback
