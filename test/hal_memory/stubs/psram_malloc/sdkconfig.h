#pragma once
// An S3 build that routes large malloc requests to PSRAM at boot. The limit is
// not IDF's usual 4096, so the tests show the macro is what sets it.
#define CONFIG_SPIRAM 1
#define CONFIG_SPIRAM_BOOT_INIT 1
#define CONFIG_SPIRAM_USE_MALLOC 1
#define CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL 16384
