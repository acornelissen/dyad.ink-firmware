#include "CoverDisplay.h"

#if FREEINK_DEVICE_DYADIX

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
#include "CoverInfo.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "SharpLcd.h"
#include "util/Timezones.h"

HalCoverDisplay coverDisplay;

namespace {
// fSCLK at most 2 MHz (LD-29205C table 6-3-2); 1 MHz is the typical rate.
const SPISettings LCD_SPI(1000000, MSBFIRST, SPI_MODE0);
constexpr int LINES_PER_BURST = 8;
constexpr uint32_t INIT_MAGIC = 0x4C434431;  // 'LCD1'
// Survives deep sleep and soft resets; garbage after power-on.
RTC_NOINIT_ATTR uint32_t lcdInitMagic;

const auto SCS = static_cast<gpio_num_t>(BoardConfig::DYADIX_LCD_SCS);
const auto DISP = static_cast<gpio_num_t>(BoardConfig::DYADIX_LCD_DISP);

// The frame on the display, kept for the hourly rewrite (FW-19).
constexpr uint32_t FRAME_MAGIC = 0x4652414D;  // 'FRAM'
RTC_NOINIT_ATTR uint32_t lastFrameMagic;
RTC_NOINIT_ATTR char lastFramePath[128];
RTC_NOINIT_ATTR uint32_t bookFrameMagic;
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

// The frame the layout asks for: the book info page, /cover.bmp for the
// custom layout (falling back to the book), the book's cover otherwise. Empty
// when there is none.
std::string layoutFrame() {
  std::string frame;
  if (SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_BOOK_INFO) {
    return cover_info::buildFrame(frame) ? frame : std::string();
  }
  if (SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_HIGHLIGHT) {
    return cover_info::buildHighlightFrame(frame) ? frame : std::string();
  }
  if (SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_IF_FOUND) {
    return cover_info::buildIfFoundFrame(frame) ? frame : std::string();
  }
  if (SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_CUSTOM && cover_art::ensureCustomFrame(frame)) {
    return frame;
  }
  return bookFrameMagic == FRAME_MAGIC ? std::string(bookFramePath) : std::string();
}

void showFrame(const std::string& path) {
  if (path.empty() || !coverDisplay.writeFrameFile(path)) return;
  rememberFrame(path);
  cover_clock::drawNow();  // the band, in the layout that has one, sits over the frame's bottom rows
}

bool clockPage() { return SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_CLOCK_LARGE; }

// The layouts drawn from the book's text rather than its cover picture.
bool textPage() {
  return SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_BOOK_INFO ||
         SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_HIGHLIGHT ||
         SETTINGS.coverLayout == CrossPointSettings::COVER_LAYOUT_IF_FOUND;
}

// The layout's whole picture: Clock (large) is drawn by cover_clock alone.
void showLayout() {
  if (clockPage()) {
    cover_clock::drawNow();
    lastRewriteTick = cover_clock::ticks();
    return;
  }
  const std::string path = layoutFrame();
  if (path.empty()) {
    // No frame yet (no book opened since power-on): white, not the last layout.
    coverDisplay.clear();
    cover_clock::drawNow();
    return;
  }
  showFrame(path);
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
  // The cover is kept for the cover layouts even while another is chosen.
  const bool haveCover =
      cover_art::ensureFrame(epub, cover_frame::Fit::Fill) &&
      store(bookFramePath, sizeof(bookFramePath), cover_art::framePath(epub, cover_frame::Fit::Fill));
  bookFrameMagic = haveCover ? FRAME_MAGIC : 0;
  // A book without a cover leaves the cover layouts as they were.
  if (!haveCover && !textPage() && !clockPage()) return;
  showLayout();
  LOG_INF("LCD", "Cover shown in %lu ms", millis() - start);
}

void restoreLastBook() {
  // Deep sleep and soft resets keep the book's frame path in RTC memory; a
  // power-on loses it, though the frame file stays in the book's cache.
  if (!coverDisplay.ready() || esp_reset_reason() != ESP_RST_POWERON) return;
  bookFrameMagic = 0;
  const auto& books = RECENT_BOOKS.getBooks();
  if (books.empty()) return;
  const std::string frame = cover_art::cachedFrame(books.front().path, cover_frame::Fit::Fill);
  if (frame.empty() || !store(bookFramePath, sizeof(bookFramePath), frame)) return;
  bookFrameMagic = FRAME_MAGIC;
  if (!clockPage()) showLayout();
  LOG_INF("LCD", "Last book's cover restored");
}

void loop() {
  // The layout and the band's items: a change can start the ULP clock, or add
  // or remove the band (the clock, progress and reading-goal items are its
  // only content besides the battery).
  static int applied = -1;
  const int wanted = SETTINGS.coverLayout << 5 | (SETTINGS.coverBatteryDays ? 16 : 0) |
                     (SETTINGS.coverShowGoal ? 8 : 0) | (SETTINGS.coverShowClock ? 4 : 0) |
                     (SETTINGS.coverShowProgress ? 2 : 0) | (SETTINGS.coverShowBattery ? 1 : 0);
  if (applied == wanted) return;
  const bool first = applied < 0;
  applied = wanted;
  // cover_clock::begin() drew the large clock's page at boot.
  if (first && clockPage()) lastRewriteTick = cover_clock::ticks();
  // dip-q1f.11: a highlight is kept on the card only while its layout shows.
  if (SETTINGS.coverLayout != CrossPointSettings::COVER_LAYOUT_HIGHLIGHT) cover_info::saveHighlight("", "");
  if (first || !coverDisplay.ready()) return;
  cover_clock::begin();
  showLayout();
}

void beforeSleep() {
  // The progress only changes while awake; the band and Book info show it,
  // and the reader picks a new highlight as it closes.
  cover_clock::refreshProgress();
  if (coverDisplay.ready() && textPage()) showLayout();
}

void timerWakeMaintenance() {
  // Count in the ULP's minute ticks; no RTC read needed to decide.
  if (cover_clock::ulpStarted() && cover_clock::ticks() - lastRewriteTick < REWRITE_MINUTES) return;
  halClock.begin();
  if (!Storage.begin()) return;
  // This runs before setup() loads them: the layout and band items come from
  // the settings, the book's progress from the app state.
  SETTINGS.loadFromFile();
  // The timezone is not kept through deep sleep: without it the band's clock
  // and the reading goal's day (dip-q1f.12) would follow UTC.
  timezones::applyToClock();
  APP_STATE.loadFromFile();
  if (clockPage() || lastFrameMagic == FRAME_MAGIC) {
    SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
    // begin() draws the large clock's whole page, or the band before the frame.
    if (coverDisplay.begin(halClock.oneHzClockOut()) && cover_clock::begin() &&
        (clockPage() || coverDisplay.writeFrameFile(lastFramePath))) {
      lastRewriteTick = cover_clock::ticks();
      if (!clockPage()) cover_clock::drawNow();
      LOG_INF("LCD", "Hourly cover rewrite");
    }
  }
  Storage.prepareForDeepSleep();
}

}  // namespace cover_display

#endif
