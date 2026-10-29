#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

#include <cstdint>

// FW-07: the cover display's clock, kept by the RISC-V ULP (ulp/main.c) through
// deep sleep. It is woken by the RV-3032's minute pulse on RTC_INT (GPIO8).
namespace cover_clock {

// Loads and starts the ULP on a cold start; it keeps running across deep sleep
// and soft resets, so later boots leave it alone.
bool begin();
// Minute ticks the ULP has counted since it was started.
uint32_t ticks();

}  // namespace cover_clock

#endif
