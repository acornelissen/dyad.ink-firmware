#include "CoverDisplay.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <Arduino.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_system.h>

#include <algorithm>
#include <cstring>

#include "CoverArt.h"
#include "CoverClock.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "SharpLcd.h"

HalCoverDisplay coverDisplay;

namespace {
// fSCLK at most 2 MHz (LD-29205C table 6-3-2); 1 MHz is the typical rate.
const SPISettings LCD_SPI(1000000, MSBFIRST, SPI_MODE0);
constexpr int LINES_PER_BURST = 8;
constexpr uint32_t INIT_MAGIC = 0x4C434431;  // 'LCD1'
// Survives deep sleep and soft resets; garbage after power-on.
RTC_NOINIT_ATTR uint32_t lcdInitMagic;

const auto SCS = static_cast<gpio_num_t>(BoardConfig::DIPTYNCH_LCD_SCS);
const auto DISP = static_cast<gpio_num_t>(BoardConfig::DIPTYNCH_LCD_DISP);

// The frame on the display, kept for the hourly rewrite (FW-19).
constexpr uint32_t FRAME_MAGIC = 0x4652414D;  // 'FRAM'
RTC_NOINIT_ATTR uint32_t lastFrameMagic;
RTC_NOINIT_ATTR char lastFramePath[128];
RTC_NOINIT_ATTR char bookFramePath[128];   // the open book's own cover, kept across layout changes
RTC_NOINIT_ATTR uint32_t lastRewriteTick;  // cover_clock::ticks() at the last write
constexpr uint32_t REWRITE_MINUTES = 55;

bool store(char* dst, const size_t size, const std::string& path) {
  if (path.size() >= size) return false;
  memcpy(dst, path.c_str(), path.size() + 1);
  return true;
}

void rememberFrame(const std::string& path) {
  if (!store(lastFramePath, sizeof(lastFramePath), path)) return;
  lastFrameMagic = FRAME_MAGIC;
  lastRewriteTick = cover_clock::ticks();
}

// The frame the layout asks for: /cover.bmp for the custom layout (falling
// back to the book), the book's cover otherwise. Empty when there is neither.
std::string layoutFrame() {
  std::string custom;
  if (SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_CUSTOM && cover_art::ensureCustomFrame(custom)) {
    return custom;
  }
  return lastFrameMagic == FRAME_MAGIC ? std::string(bookFramePath) : std::string();
}

void showFrame(const std::string& path) {
  if (path.empty() || !coverDisplay.writeFrameFile(path)) return;
  rememberFrame(path);
  cover_clock::drawNow();  // the band, in the layout that has one, sits over the frame's bottom rows
}

uint8_t burstRows[LINES_PER_BURST * sharp_lcd::ROW_BYTES];
uint8_t burstOut[sharp_lcd::burstBytes(LINES_PER_BURST)];

void setDisp(const bool on) {
  // Level first, then release any deep-sleep hold, so DISP never glitches low.
  gpio_set_direction(DISP, GPIO_MODE_OUTPUT);
  gpio_set_level(DISP, on ? 1 : 0);
  gpio_hold_dis(DISP);
}
}  // namespace

void HalCoverDisplay::burst(const uint8_t* bytes, const size_t count) const {
  SPI.beginTransaction(LCD_SPI);
  const unsigned long start = micros();
  gpio_set_level(SCS, 1);
  delayMicroseconds(3);  // tsSCS
  SPI.writeBytes(bytes, count);
  delayMicroseconds(1);  // thSCS
  const unsigned long high = micros() - start;
  if (high < 188) delayMicroseconds(188 - high);  // twhSCS in update mode
  gpio_set_level(SCS, 0);
  SPI.endTransaction();
  delayMicroseconds(1);  // twlSCS
}

bool HalCoverDisplay::begin(const bool extcominAt1Hz) {
  gpio_set_direction(SCS, GPIO_MODE_OUTPUT);
  gpio_set_level(SCS, 0);
  if (!extcominAt1Hz) {
    LOG_ERR("LCD", "EXTCOMIN not at 1 Hz: cover display left off");
    setDisp(false);
    ready_ = false;
    return false;
  }
  const bool cold = esp_reset_reason() == ESP_RST_POWERON || lcdInitMagic != INIT_MAGIC;
  if (cold) {
    burst(sharp_lcd::ALL_CLEAR, sizeof(sharp_lcd::ALL_CLEAR));  // T2: clear pixel memory
    delayMicroseconds(30);                                      // T3 before DISP
    LOG_INF("LCD", "Cover display initialised");
  }
  setDisp(true);
  lcdInitMagic = INIT_MAGIC;
  ready_ = true;
  return true;
}

void HalCoverDisplay::clear() {
  if (ready_) burst(sharp_lcd::ALL_CLEAR, sizeof(sharp_lcd::ALL_CLEAR));
}

bool HalCoverDisplay::writeRows(const int firstRow, const int lines, const uint8_t* rows) {
  if (!ready_ || firstRow < 0 || lines < 1 || firstRow + lines > sharp_lcd::HEIGHT) return false;
  for (int done = 0; done < lines; done += LINES_PER_BURST) {
    const int n = std::min(LINES_PER_BURST, lines - done);
    sharp_lcd::encodeBurst(firstRow + done, n, rows + static_cast<size_t>(done) * sharp_lcd::ROW_BYTES, burstOut);
    burst(burstOut, sharp_lcd::burstBytes(n));
  }
  return true;
}

bool HalCoverDisplay::writeFrameFile(const std::string& path) {
  if (!ready_) return false;
  HalFile file;
  if (!Storage.openFileForRead("LCD", path, file)) return false;
  for (int row = 0; row < sharp_lcd::HEIGHT; row += LINES_PER_BURST) {
    const int n = std::min(LINES_PER_BURST, sharp_lcd::HEIGHT - row);
    const size_t bytes = static_cast<size_t>(n) * sharp_lcd::ROW_BYTES;
    if (file.read(burstRows, bytes) != static_cast<int>(bytes)) return false;
    sharp_lcd::encodeBurst(row, n, burstRows, burstOut);
    burst(burstOut, sharp_lcd::burstBytes(n));
  }
  return true;
}

void HalCoverDisplay::powerOff() {
  if (ready_) burst(sharp_lcd::ALL_CLEAR, sizeof(sharp_lcd::ALL_CLEAR));  // T5
  setDisp(false);
  gpio_set_level(SCS, 0);
  for (const int8_t pin : {BoardConfig::ACTIVE.display.sclk, BoardConfig::ACTIVE.display.mosi}) {
    const auto g = static_cast<gpio_num_t>(pin);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_level(g, 0);
  }
  ready_ = false;
}

void HalCoverDisplay::prepareForDeepSleep() const {
  if (!ready_) return;
  gpio_set_level(DISP, 1);
  gpio_hold_en(DISP);
}

namespace cover_display {

void showBook(const Epub& epub) {
  if (!coverDisplay.ready()) return;
  const unsigned long start = millis();
  if (!cover_art::ensureFrame(epub, cover_frame::Fit::Fill)) return;
  const std::string book = cover_art::framePath(epub, cover_frame::Fit::Fill);
  if (!store(bookFramePath, sizeof(bookFramePath), book)) return;
  lastFrameMagic = FRAME_MAGIC;
  showFrame(layoutFrame());
  LOG_INF("LCD", "Cover shown in %lu ms", millis() - start);
}

void loop() {
  static int applied = -1;
  if (applied == SETTINGS.coverLayout) return;
  const bool first = applied < 0;
  applied = SETTINGS.coverLayout;
  if (first || !coverDisplay.ready()) return;
  // The layout changed in settings: redraw now, and start the ULP clock if the
  // new layout has one.
  cover_clock::begin();
  showFrame(layoutFrame());
}

void timerWakeMaintenance() {
  if (lastFrameMagic != FRAME_MAGIC) return;
  // Count in the ULP's minute ticks; no RTC read needed to decide.
  if (cover_clock::ulpStarted() && cover_clock::ticks() - lastRewriteTick < REWRITE_MINUTES) return;
  halClock.begin();
  if (!Storage.begin()) return;
  // This runs before setup() loads them: the layout and band items come from
  // the settings, the book's progress from the app state.
  SETTINGS.loadFromFile();
  APP_STATE.loadFromFile();
  SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
  if (coverDisplay.begin(halClock.oneHzClockOut()) && cover_clock::begin() &&
      coverDisplay.writeFrameFile(lastFramePath)) {
    lastRewriteTick = cover_clock::ticks();
    cover_clock::drawNow();
    LOG_INF("LCD", "Hourly cover rewrite");
  }
  Storage.prepareForDeepSleep();
}

}  // namespace cover_display

#endif
