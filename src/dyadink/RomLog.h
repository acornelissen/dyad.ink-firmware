#pragma once

// dip-7cg.75.15: the boot ROM's lines are left out on a wake from deep sleep.
// The flag the ROM reads (esp_deep_sleep_disable_rom_logging(): a bit in
// RTC_CNTL_STORE4, not an eFuse) survives every reset but a power-on, so a
// deep sleep hook sets it and boot clears it: after a restart, a crash or a
// watchdog reset the ROM still prints the reset reason. Only the ROM reads
// it; the firmware's log and a crash report print as before.
namespace rom_log {

#if FREEINK_DEVICE_DYADINK
// Once at boot, before the first deep sleep.
void begin();
#endif

}  // namespace rom_log
