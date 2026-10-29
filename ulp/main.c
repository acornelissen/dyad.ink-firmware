// Diptynch cover display clock (FW-07), on the ESP32-S3's RISC-V ULP. Woken by
// the RV-3032's minute pulse on RTC_INT (GPIO8, low for 15.6 ms).
//
// Spike: counts ticks so the main core can read them back. The band redraw
// comes next.
#include <stdint.h>

#include "ulp_riscv_utils.h"

// Read by the main core (cover_clock::ticks()).
volatile uint32_t tick_count = 0;

int main(void) {
  ++tick_count;
  // The wake is level-triggered: outlast the 15.6 ms pulse so one minute is one
  // tick, as Espressif's GPIO example does, then re-arm.
  ulp_riscv_delay_us(20000);
  ulp_riscv_gpio_wakeup_clear();
  return 0;  // ulp_riscv_halt() follows main
}
