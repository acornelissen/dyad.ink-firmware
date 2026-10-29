// Diptynch cover display clock (FW-07), on the ESP32-S3's RISC-V ULP. Woken by
// the RV-3032's minute pulse on RTC_INT (GPIO8, low for 15.6 ms), it advances
// the time and, while the main core sleeps, redraws the clock band by bit-banging
// the Sharp LS032B7DD02 on its SPI pins (all RTC GPIOs).
#include <stdint.h>

#include "clock_band.h"
#include "ulp_riscv_gpio.h"
#include "ulp_riscv_utils.h"

#define LCD_SCLK GPIO_NUM_9
#define LCD_MOSI GPIO_NUM_10
#define LCD_SCS GPIO_NUM_11

// Shared with the main core (diptynch/CoverClock.cpp), which reads these as
// ulp_<name>.
volatile uint32_t tick_count = 0;
volatile uint32_t minute_of_day = 0;  // local time; the main core sets it before sleeping
volatile uint32_t twelve_hour = 0;
volatile uint32_t band_enabled = 0;   // the cover display layout shows the clock band
volatile uint32_t main_owns_bus = 1;  // the main core is awake and owns the SPI pins
volatile uint32_t drawing = 0;        // this program is driving the display
// FW-05: the band's side items as the main core last composed them.
// Words, so the main core fills them with 32-bit writes; read here as bytes.
#define SIDE_WORDS ((CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES + 3) / 4)
volatile uint32_t side_left[SIDE_WORDS];
volatile uint32_t side_right[SIDE_WORDS];

static void take_pin(gpio_num_t pin) {
  ulp_riscv_gpio_init(pin);
  ulp_riscv_gpio_output_enable(pin);
  ulp_riscv_gpio_output_level(pin, 0);
}

// MSB first, SPI mode 0: data set while SCLK is low, sampled on its rising edge.
// Each GPIO write takes several ULP cycles, well over the 200 ns minimum.
static void send_byte(uint8_t byte) {
  for (int bit = 7; bit >= 0; --bit) {
    ulp_riscv_gpio_output_level(LCD_MOSI, (byte >> bit) & 1);
    ulp_riscv_gpio_output_level(LCD_SCLK, 1);
    ulp_riscv_gpio_output_level(LCD_SCLK, 0);
  }
}

// One multi-line update burst over the band (LD-29205C figure 6-7).
static void draw_band(void) {
  int8_t glyphs[5];
  uint8_t header[2];
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  clock_band_glyphs((uint16_t)minute_of_day, (int)twelve_hour, glyphs);
  take_pin(LCD_SCLK);
  take_pin(LCD_MOSI);
  take_pin(LCD_SCS);
  ulp_riscv_gpio_output_level(LCD_SCS, 1);
  ulp_riscv_delay_us(3);  // tsSCS
  for (int row = 0; row < CLOCK_BAND_ROWS; ++row) {
    clock_band_header(CLOCK_BAND_FIRST_ROW + row, row == 0, header);
    send_byte(header[0]);
    send_byte(header[1]);
    clock_band_line(glyphs, (const uint8_t*)side_left, (const uint8_t*)side_right, row, line);
    for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) send_byte(line[b]);
  }
  send_byte(0x00);  // 16 dummy clocks after the last line
  send_byte(0x00);
  ulp_riscv_delay_us(1);  // thSCS
  ulp_riscv_gpio_output_level(LCD_SCS, 0);
  ulp_riscv_gpio_output_level(LCD_MOSI, 0);  // idle low, as the panel asks
}

int main(void) {
  ++tick_count;
  minute_of_day = (minute_of_day + 1) % 1440;
  // Flag first, then check: the main core sets main_owns_bus and then waits for
  // drawing to clear, so the two never drive the pins together.
  drawing = 1;
  if (!main_owns_bus && band_enabled) draw_band();
  drawing = 0;
  // The wake is level-triggered: outlast the 15.6 ms pulse so one minute is one
  // tick, as Espressif's GPIO example does, then re-arm.
  ulp_riscv_delay_us(20000);
  ulp_riscv_gpio_wakeup_clear();
  return 0;  // ulp_riscv_halt() follows main
}
