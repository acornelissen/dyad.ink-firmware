#include "RomLog.h"

#if FREEINK_DEVICE_DYADINK

#include <Logging.h>
#include <esp32s3/rom/rtc.h>
#include <esp_sleep.h>
#include <soc/rtc_cntl_reg.h>

namespace rom_log {

void begin() {
  // The register also holds the crystal frequency, in both halves; the flag is
  // bit 0 of each, which an even MHz value never uses (rom/rtc.h).
  REG_CLR_BIT(RTC_CNTL_STORE4_REG, RTC_DISABLE_ROM_LOG);
  const esp_err_t err = esp_deep_sleep_register_hook(esp_deep_sleep_disable_rom_logging);
  if (err != ESP_OK) LOG_ERR("SLP", "ROM log hook not registered (%d)", static_cast<int>(err));
}

}  // namespace rom_log

#endif
