#pragma once
// A build where malloc never uses PSRAM: a C3, or PSRAM reached only through
// heap_caps_malloc (CONFIG_SPIRAM_USE_CAPS_ALLOC).
#define CONFIG_SPIRAM 1
#define CONFIG_SPIRAM_BOOT_INIT 1
#define CONFIG_SPIRAM_USE_CAPS_ALLOC 1
