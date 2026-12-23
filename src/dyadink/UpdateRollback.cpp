#include "UpdateRollback.h"

#if FREEINK_DEVICE_DYADINK

#include <Logging.h>
#include <esp_ota_ops.h>

#include <cstdio>

#if DYADINK_BENCH
#include <esp_attr.h>
#include <esp_image_format.h>
#include <esp_system.h>

#include <algorithm>
#include <memory>
#endif

// The core's hook (esp32-hal-misc.c): true skips its confirmation at startup.
extern "C" bool verifyRollbackLater() { return true; }

namespace update_rollback {

void confirm() {
  static bool done = false;
  if (done) return;
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running == nullptr) return;
  esp_ota_img_states_t state;
  const esp_err_t query = esp_ota_get_state_partition(running, &state);
  if (query == ESP_ERR_NOT_FOUND || query == ESP_ERR_NOT_SUPPORTED) {
    done = true;  // A USB flash can have no OTA record.
    return;
  }
  if (query != ESP_OK) {
    LOG_ERR("OTA", "Cannot read update state (%s): %s", running->label, esp_err_to_name(query));
    return;
  }
  if (state == ESP_OTA_IMG_PENDING_VERIFY) {
    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
      LOG_ERR("OTA", "Cannot confirm update (%s): %s", running->label, esp_err_to_name(err));
      return;
    }
    LOG_INF("OTA", "Update confirmed after rendering (%s)", running->label);
  }
  done = true;
}

const char* describe() {
  static char text[40];
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running == nullptr) return "unknown";
  esp_ota_img_states_t state;
  const char* name = "no state";
  if (esp_ota_get_state_partition(running, &state) == ESP_OK) {
    switch (state) {
      case ESP_OTA_IMG_NEW:
        name = "new";
        break;
      case ESP_OTA_IMG_PENDING_VERIFY:
        name = "pending";
        break;
      case ESP_OTA_IMG_VALID:
        name = "valid";
        break;
      case ESP_OTA_IMG_INVALID:
        name = "invalid";
        break;
      case ESP_OTA_IMG_ABORTED:
        name = "aborted";
        break;
      default:
        name = "undefined";
        break;
    }
  }
  snprintf(text, sizeof(text), "%s %s", running->label, name);
  return text;
}

#if DYADINK_BENCH
namespace {
constexpr uint32_t CRASH_MAGIC = 0x43525348;  // "CRSH"
RTC_NOINIT_ATTR uint32_t crashOnNextBoot;
}  // namespace

void crashIfAsked() {
  if (crashOnNextBoot != CRASH_MAGIC) return;
  crashOnNextBoot = 0;  // once: the image rolled back to must boot
  LOG_ERR("OTA", "Bench: aborting before the first screen to test the rollback");
  abort();
}

bool installSelf(const bool crashOnce) {
  const esp_partition_t* running = esp_ota_get_running_partition();
  const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
  if (running == nullptr || next == nullptr) return false;
  const esp_partition_pos_t pos = {running->address, running->size};
  esp_image_metadata_t meta = {};
  if (esp_image_get_metadata(&pos, &meta) != ESP_OK) return false;
  esp_ota_handle_t ota = 0;
  if (esp_ota_begin(next, meta.image_len, &ota) != ESP_OK) return false;
  constexpr size_t CHUNK = 4096;
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[CHUNK]);
  if (!buf) {
    esp_ota_abort(ota);
    return false;
  }
  for (size_t at = 0; at < meta.image_len; at += CHUNK) {
    const size_t len = std::min(CHUNK, static_cast<size_t>(meta.image_len - at));
    if (esp_partition_read(running, at, buf.get(), len) != ESP_OK || esp_ota_write(ota, buf.get(), len) != ESP_OK) {
      esp_ota_abort(ota);
      return false;
    }
  }
  if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(next) != ESP_OK) return false;
  crashOnNextBoot = crashOnce ? CRASH_MAGIC : 0;
  LOG_INF("OTA", "Bench: installed %s into %s%s; restarting", running->label, next->label,
          crashOnce ? ", to crash once" : "");
  esp_restart();
  return true;
}
#endif

}  // namespace update_rollback

#endif
