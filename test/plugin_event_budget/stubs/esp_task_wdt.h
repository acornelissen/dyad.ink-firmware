#pragma once
#include "esp_err.h"

// No task watchdog on the host: never subscribed.
inline esp_err_t esp_task_wdt_status(void*) { return ESP_ERR_NOT_FOUND; }
inline esp_err_t esp_task_wdt_reset() { return ESP_OK; }
