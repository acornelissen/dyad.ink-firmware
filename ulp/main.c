// dyad.ink cover display clock (FW-07), on the ESP32-S3's RISC-V ULP. Woken by
// the RV-3032's minute pulse on RTC_INT (GPIO8, low for 15.6 ms), it advances
// the time and, while the main core sleeps, redraws the clock band by bit-banging
// the Sharp LS032B7DD02 on its SPI pins (all RTC GPIOs).
#include <stdint.h>

#include "clock_band.h"
#include "pet.h"
#include "ulp_riscv_gpio.h"
#include "ulp_riscv_utils.h"

#define LCD_SCLK GPIO_NUM_9
#define LCD_MOSI GPIO_NUM_10
#define LCD_SCS GPIO_NUM_11

// Shared with the main core (dyadink/CoverClock.cpp), which reads these as
// ulp_<name>.
volatile uint32_t tick_count = 0;
volatile uint32_t minute_of_day = 0;  // local time; the main core sets it before sleeping
volatile uint32_t twelve_hour = 0;
// The main core read a valid time and set minute_of_day from it; until then
// the minute counts from 0 and the clock shows dashes, not a made-up time.
volatile uint32_t time_known = 0;
volatile uint32_t clock_mode = CLOCK_MODE_OFF;  // what the cover display layout has the ULP redraw
volatile uint32_t main_owns_bus = 1;            // the main core is awake and owns the SPI pins
volatile uint32_t drawing = 0;                  // this program is driving the display
// FW-05: the band's side items as the main core last composed them.
// Words, so the main core fills them with 32-bit writes; read here as bytes.
#define SIDE_WORDS ((CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES + 3) / 4)
volatile uint32_t side_left[SIDE_WORDS];
volatile uint32_t side_right[SIDE_WORDS];
// dip-q1f.23: the cover pet, as the main core last placed it. Words
// filled by the main core, read here as bytes: the page's rows above the
// floor, and the chosen character's poses.
volatile uint32_t pet_character = PET_NONE;
volatile uint32_t pet_day = 0;        // days since 1970, local; counted on here at midnight
volatile uint32_t pet_last_read = 0;  // int32 days: the last day read, and the goal met
volatile uint32_t pet_last_goal = 0;
volatile uint32_t pet_floor = 0;  // display row under its feet
volatile uint32_t pet_left = 0;   // the range of its centre
volatile uint32_t pet_right = 0;
volatile uint32_t pet_shown = 0;  // pet_pose_key of what is on the display
#define PET_PAGE_WORDS (PET_HEIGHT * CLOCK_LCD_ROW_BYTES / 4)
#define PET_FRAME_WORDS (PET_FRAMES * PET_FRAME_BYTES / 4)
volatile uint32_t pet_page[PET_PAGE_WORDS];
volatile uint32_t pet_frames[PET_FRAME_WORDS];
volatile uint32_t pet_traits_row[PET_TRAITS_WORDS];  // the chosen pet's pet_traits, written before pet_character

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

static void begin_burst(void) {
  take_pin(LCD_SCLK);
  take_pin(LCD_MOSI);
  take_pin(LCD_SCS);
  ulp_riscv_gpio_output_level(LCD_SCS, 1);
  ulp_riscv_delay_us(3);  // tsSCS
}

static void send_line(int row, int first, const uint8_t line[CLOCK_LCD_ROW_BYTES]) {
  uint8_t header[2];
  clock_band_header(row, first, header);
  send_byte(header[0]);
  send_byte(header[1]);
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) send_byte(line[b]);
}

static void end_burst(void) {
  send_byte(0x00);  // 16 dummy clocks after the last line
  send_byte(0x00);
  ulp_riscv_delay_us(1);  // thSCS
  ulp_riscv_gpio_output_level(LCD_SCS, 0);
  ulp_riscv_gpio_output_level(LCD_MOSI, 0);  // idle low, as the panel asks
}

// One multi-line update burst over the band (LD-29205C figure 6-7).
static void draw_band(const int8_t glyphs[5]) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  begin_burst();
  for (int row = 0; row < CLOCK_BAND_ROWS; ++row) {
    clock_band_line(glyphs, (const uint8_t*)side_left, (const uint8_t*)side_right, row, line);
    send_line(CLOCK_BAND_FIRST_ROW + row, row == 0, line);
  }
  end_burst();
}

// Clock (large): the minutes every minute, the hours only when they change.
static void draw_large(const int8_t glyphs[5]) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  begin_burst();
  int first = 1;
  if (minute_of_day % 60 == 0) {
    for (int row = 0; row < CLOCK_LARGE_DIGIT_ROWS; ++row) {
      clock_large_line(glyphs[0], glyphs[1], row, line);
      send_line(CLOCK_LARGE_HOURS_ROW + row, first, line);
      first = 0;
    }
  }
  for (int row = 0; row < CLOCK_LARGE_DIGIT_ROWS; ++row) {
    clock_large_line(glyphs[3], glyphs[4], row, line);
    send_line(CLOCK_LARGE_MINUTES_ROW + row, first, line);
    first = 0;
  }
  end_burst();
}

// dip-q1f.23: the pet's strip, over the page the main core left.
static void draw_pet(const pet_pose* pose) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  const int top = (int)pet_floor - PET_HEIGHT;
  begin_burst();
  for (int row = 0; row < PET_HEIGHT; ++row) {
    pet_strip_line((const uint8_t*)pet_frames, pose, row, (const uint8_t*)pet_page + row * CLOCK_LCD_ROW_BYTES, line);
    send_line(top + row, row == 0, line);
  }
  end_burst();
}

static void update_pet(void) {
  if (pet_character == PET_NONE || pet_floor < PET_HEIGHT || pet_floor > CLOCK_LCD_HEIGHT) return;
  const int32_t day = (int32_t)pet_day;
  pet_pose pose;
  pet_pose_with((const pet_traits*)pet_traits_row, (int)pet_character, (int)minute_of_day, day,
                pet_mood(day, (int32_t)pet_last_read, (int32_t)pet_last_goal), (int)pet_left, (int)pet_right, &pose);
  const uint32_t key = pet_pose_key(&pose);
  if (key == pet_shown) return;
  draw_pet(&pose);
  pet_shown = key;
}

int main(void) {
  ++tick_count;
  minute_of_day = (minute_of_day + 1) % 1440;
  if (minute_of_day == 0) ++pet_day;
  // Flag first, then check: the main core sets main_owns_bus and then waits for
  // drawing to clear, so the two never drive the pins together.
  drawing = 1;
  // DSP-09: the display's inputs never float. The main core hands the pins over
  // undriven; held low here each minute, not only when something is drawn
  // (the pet can sleep in one pose all night).
  if (!main_owns_bus) {
    take_pin(LCD_SCLK);
    take_pin(LCD_MOSI);
    take_pin(LCD_SCS);
  }
  if (!main_owns_bus && clock_mode != CLOCK_MODE_OFF) {
    int8_t glyphs[5];
    clock_band_glyphs(time_known ? (uint16_t)minute_of_day : CLOCK_MINUTE_UNKNOWN, (int)twelve_hour, glyphs);
    if (clock_mode == CLOCK_MODE_LARGE) {
      draw_large(glyphs);
    } else {
      draw_band(glyphs);
    }
  }
  if (!main_owns_bus) update_pet();
  drawing = 0;
  // The wake is level-triggered: outlast the 15.6 ms pulse so one minute is one
  // tick, as Espressif's GPIO example does, then re-arm.
  ulp_riscv_delay_us(20000);
  ulp_riscv_gpio_wakeup_clear();
  return 0;  // ulp_riscv_halt() follows main
}
