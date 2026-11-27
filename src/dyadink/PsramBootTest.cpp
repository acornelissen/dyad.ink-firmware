#if FREEINK_DEVICE_DYADINK

#include <esp_rom_sys.h>
#include <soc/reset_reasons.h>

extern "C" bool esp_psram_extram_test(void);

// dip-7cg.75.5: the core's psramInit() runs this 8 MB test on every boot, which
// costs time and current on each wake. A deep-sleep wake follows our own
// sleep, so the PSRAM was tested at the last cold boot; skip it there. The ROM
// reason is valid this early, before the IDF's own reset-reason state is.
extern "C" bool testSPIRAM(void) {
  if (esp_rom_get_reset_reason(0) == RESET_REASON_CORE_DEEP_SLEEP) return true;
  return esp_psram_extram_test();
}

#endif
