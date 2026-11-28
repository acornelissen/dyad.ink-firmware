#pragma once
#include "esp_err.h"

// The task watchdog, as util/TaskWatchdog.h uses it: subscribed or not, and the feeds counted.
namespace fake {
inline bool watchdogSubscribed = false;
inline int watchdogFeeds = 0;
}  // namespace fake
inline esp_err_t esp_task_wdt_status(void*) { return fake::watchdogSubscribed ? ESP_OK : ESP_ERR_NOT_FOUND; }
inline esp_err_t esp_task_wdt_reset() {
  ++fake::watchdogFeeds;
  return ESP_OK;
}
