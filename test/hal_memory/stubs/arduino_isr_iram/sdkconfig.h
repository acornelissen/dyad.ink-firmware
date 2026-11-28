#pragma once
// Arduino adds PSRAM to the heap late (no boot init) and, with ISR-in-IRAM,
// leaves malloc internal-only even though USE_MALLOC is set.
#define CONFIG_SPIRAM 1
#define CONFIG_SPIRAM_USE_MALLOC 1
#define CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL 16384
#define CONFIG_ARDUINO_ISR_IRAM 1
