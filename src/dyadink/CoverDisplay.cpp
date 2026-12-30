#include "CoverDisplay.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalClock.h>
#include <HalLid.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_rtc_time.h>
#include <esp_system.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

#include "ChargeEstimate.h"
#include "ChargingPage.h"
#include "CoverArt.h"
#include "CoverClock.h"
#include "CoverDeckPlace.h"
#include "CoverFlourish.h"
#include "CoverFrame.h"
#include "CoverInfo.h"
#include "CoverNoBook.h"
#include "CoverPet.h"
#include "CoverRefresh.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "FrameOverlays.h"
#include "LabelSheet.h"
#include "LiteraryClock.h"
#include "PaceStore.h"
#include "PetFloor.h"
#include "RecentBooksStore.h"
#include "SharpLcd.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "pet.h"
#include "util/Timezones.h"

HalCoverDisplay coverDisplay;

namespace {
// fSCLK at most 2 MHz (LD-29205C table 6-3-2); 1 MHz is the typical rate.
const SPISettings LCD_SPI(1000000, MSBFIRST, SPI_MODE0);
constexpr int LINES_PER_BURST = 8;
constexpr uint32_t INIT_MAGIC = 0x4C434431;  // 'LCD1'
// Survives deep sleep and soft resets; garbage after power-on.
RTC_NOINIT_ATTR uint32_t lcdInitMagic;

const auto SCS = static_cast<gpio_num_t>(BoardConfig::DYADINK_LCD_SCS);
const auto DISP = static_cast<gpio_num_t>(BoardConfig::DYADINK_LCD_DISP);

// The frame on the display, kept for the hourly rewrite (FW-19).
constexpr uint32_t FRAME_MAGIC = 0x4652414D;  // 'FRAM'
RTC_NOINIT_ATTR uint32_t lastFrameMagic;
RTC_NOINIT_ATTR char lastFramePath[128];
RTC_NOINIT_ATTR uint32_t lastFrameOffset;  // where in that file the frame starts
RTC_NOINIT_ATTR uint32_t bookFrameMagic;
RTC_NOINIT_ATTR char bookFramePath[128];   // the open book's own cover, kept across layout changes
RTC_NOINIT_ATTR uint32_t lastRewriteTick;  // cover_clock::ticks() at the last write
RTC_DATA_ATTR cover_refresh::Schedule refresh{};

void noteWrite() {
  lastRewriteTick = cover_clock::ticks();
  refresh.written(esp_rtc_get_time_us());
}

// dip-q1f.39: when the frame on the display stops being right (the literary
// clock's next slot), on esp_rtc_get_time_us(), which runs through deep sleep.
// The wake armed for it may find the clock's calibration moved a little.
constexpr uint32_t STALE_MAGIC = 0x534C4F54;  // 'SLOT'
RTC_NOINIT_ATTR uint32_t staleMagic;
RTC_NOINIT_ATTR uint64_t staleAtUs;
constexpr uint64_t STALE_SLACK_US = 60ULL * 1000 * 1000;

static_assert(cover_frame::FRAME_BYTES == static_cast<uint32_t>(sharp_lcd::ROW_BYTES) * sharp_lcd::HEIGHT,
              "a cover frame is the display's rows");

using cover_display::Frame;

// A frame the layout asks for, and how many seconds it shows the right thing
// (the literary clock's slot); 0 for ever.
struct Choice {
  Frame frame;
  uint32_t staleIn = 0;
  bool empty() const { return frame.empty(); }
};

// dip-q1f.15: the charging screen in place of the layout, and its estimate.
constexpr uint32_t CHARGING_MAGIC = 0x43484752;  // 'CHGR'
RTC_NOINIT_ATTR uint32_t chargingShownMagic;     // the screen is on the display
RTC_NOINIT_ATTR uint32_t chargingArmedMagic;     // asleep with the setting on
RTC_NOINIT_ATTR uint32_t estimateMagic;
// dip-7cg.75.12: what the label sheet on the card was last built for.
constexpr uint32_t LABELS_MAGIC = 0x4C424C53;  // 'LBLS'
RTC_NOINIT_ATTR uint32_t labelsMagic;
RTC_NOINIT_ATTR uint32_t labelsBuiltFor;
RTC_NOINIT_ATTR charge_estimate::State estimate;
constexpr unsigned long POWER_CHECK_MS = 10000;  // awake, for an unplugging

bool chargingShown() { return chargingShownMagic == CHARGING_MAGIC; }

bool drawAfterPowerOn = false;  // restoreLastBook() ran before the fonts loaded

// What frame_overlays drew over the frame on the display (frame_overlays::key);
// noise after a power-on, which at worst draws the frame once more.
RTC_NOINIT_ATTR uint32_t overlaysShown;

// dip-q1f.29: the progress the cover reveals, noted as the reader sleeps for
// the cover of the book it was read from (cover_reveal::seedFor its frame
// path), so every rewrite until the next sleep draws the same grain.
constexpr uint32_t REVEAL_MAGIC = 0x5245564C;  // 'REVL'
RTC_NOINIT_ATTR uint32_t revealMagic;
RTC_NOINIT_ATTR uint32_t revealCover;
RTC_NOINIT_ATTR int32_t revealPercent;
bool revealNotedThisBoot = false;  // RTC memory is noise after a power-on until then
static_assert(cover_dust::NO_DAY == reading_log::NO_DAY, "one day unknown");
static_assert(cover_dust::WIDTH == sharp_lcd::WIDTH && cover_dust::HEIGHT == sharp_lcd::HEIGHT,
              "the dust is the display's size");
static_assert(cover_scenery::PET_STRIP == PET_HEIGHT, "the scenery's band holds the pet's strip");

// The estimate, from RTC memory. The RTC counter runs through deep sleep; a
// power-on restarts it and loses RTC memory, so the estimate starts again.
charge_estimate::State& chargeEstimate() {
  static bool checked = false;
  if (!checked && (estimateMagic != CHARGING_MAGIC || esp_reset_reason() == ESP_RST_POWERON)) {
    estimate = charge_estimate::State{};
    estimateMagic = CHARGING_MAGIC;
  }
  checked = true;
  return estimate;
}

// Off USB power, the estimate starts again: a rate must not span an unplugging.
bool onUsbPower(const BatteryMonitor::Status& status) {
  if (status.externalPowerKnown && !status.externalPower) charge_estimate::forget(chargeEstimate());
  return status.externalPowerKnown && status.externalPower;
}

// dip-7cg.44: the paths live in RTC memory, which a reset keeps mid-copy and
// a power-on leaves as noise. The last byte is always a terminator, and the
// paths are read no further than their buffers.
bool store(char* dst, const size_t size, const std::string& path) {
  dst[size - 1] = '\0';
  if (path.size() >= size) return false;
  memcpy(dst, path.c_str(), path.size() + 1);
  return true;
}

std::string storedPath(const char* src, const size_t size) { return std::string(src, strnlen(src, size)); }

// A frame stays right until showFrame() says otherwise: one remembered under
// the charging screen wakes nothing.
void rememberFrame(const Frame& frame) {
  lastFrameMagic = 0;  // until the new path is whole
  staleMagic = 0;
  if (!store(lastFramePath, sizeof(lastFramePath), frame.path)) return;
  lastFrameOffset = frame.offset;
  lastFrameMagic = FRAME_MAGIC;
}

// The frame on the display, from RTC memory (noise after a power-on or an
// update): empty when none is kept. Only the literary clock's pack has an
// offset, and only a frame's start in one.
Frame lastFrame() {
  if (lastFrameMagic != FRAME_MAGIC) return Frame{};
  Frame frame{storedPath(lastFramePath, sizeof(lastFramePath))};
  if (frame.path != literary_clock::PATH) return frame;
  if (!literary_clock::frameStart(lastFrameOffset, cover_frame::FRAME_BYTES)) return Frame{};
  frame.offset = lastFrameOffset;
  return frame;
}

void markStale(const uint32_t seconds) {
  if (seconds == 0) return;
  staleAtUs = esp_rtc_get_time_us() + static_cast<uint64_t>(seconds) * 1000000ULL;
  staleMagic = STALE_MAGIC;
}

bool staleValid() { return staleMagic == STALE_MAGIC && esp_reset_reason() != ESP_RST_POWERON; }

// The frame's time is up, as on the wake armed for it. Taken: a wake that
// cannot write the next one uses the retry schedule instead of the expired slot.
bool takeStale() {
  if (!staleValid() || !literary_clock::due(esp_rtc_get_time_us(), staleAtUs, STALE_SLACK_US)) return false;
  staleMagic = 0;
  return true;
}

bool literaryPage() { return cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_LITERARY_CLOCK; }

// dip-q1f.39: the literary clock's frame for the local time: its slot in the
// pack (literary_clock::PATH, untrusted, checked whole first) and when the
// next slot starts. False with no valid pack, or no time (the clock never
// set): no passage may claim a time that is not known.
bool literaryFrame(Choice& out) {
  HalFile file;
  if (!Storage.openFileForRead("LCD", literary_clock::PATH, file)) return false;
  uint8_t bytes[literary_clock::HEADER_BYTES];
  literary_clock::Header header;
  if (file.read(bytes, sizeof(bytes)) != static_cast<int>(sizeof(bytes)) ||
      !literary_clock::read(bytes, sizeof(bytes), file.fileSize64(), cover_frame::FRAME_BYTES, header)) {
    LOG_ERR("LCD", "Literary clock: %s is not a valid pack", literary_clock::PATH);
    return false;
  }
  struct tm now{};
  if (halClock.localTime(now)) {
    const auto second = static_cast<uint32_t>(now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec);
    out = Choice{
        Frame{literary_clock::PATH, literary_clock::frameOffset(header, literary_clock::slotAt(second, header.step))},
        literary_clock::secondsToNext(second, header.step)};
    return true;
  }
  LOG_INF("LCD", "Literary clock: no time to show");
  return false;
}

// The frame the layout shown (dip-q1f.36) asks for: the book info page, the
// literary clock's slot (its how-to page without one), /cover.bmp for the
// custom layout and a looked-up word for Word (each falling back to the
// book), the book's cover otherwise. Empty when there is none.
Choice shownFrame() {
  const uint8_t layout = cover_deck::shownLayout();
  std::string frame;
  if (literaryPage()) {
    Choice literary;
    if (literaryFrame(literary)) return literary;
    return Choice{Frame{cover_info::buildLiteraryClockHowTo(frame) ? frame : std::string()}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_BOOK_INFO) {
    return Choice{Frame{cover_info::buildFrame(frame) ? frame : std::string()}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_HIGHLIGHT) {
    return Choice{Frame{cover_info::buildHighlightFrame(frame) ? frame : std::string()}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_IF_FOUND) {
    return Choice{Frame{cover_info::buildIfFoundFrame(frame) ? frame : std::string()}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_LAST_LINE) {
    return Choice{Frame{cover_info::buildLastLineFrame(frame) ? frame : std::string()}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_CUSTOM && cover_art::ensureCustomFrame(frame)) {
    return Choice{Frame{frame}};
  }
  if (layout == CrossPointSettings::COVER_LAYOUT_WORD && cover_info::buildWordFrame(frame)) {
    return Choice{Frame{frame}};
  }
  return Choice{
      Frame{bookFrameMagic == FRAME_MAGIC ? storedPath(bookFramePath, sizeof(bookFramePath)) : std::string()}};
}

bool clockPage() { return cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_CLOCK_LARGE; }

// dip-q1f.33: the open book's colophon, kept when the reader closed on its end,
// in place of any layout but Clock (large), whose page the ULP redraws, and
// If found, whose contact details must stay on show.
bool colophonFrame(std::string& frame) {
  return SETTINGS.coverColophon && !clockPage() &&
         cover_deck::shownLayout() != CrossPointSettings::COVER_LAYOUT_IF_FOUND &&
         cover_info::buildColophonFrame(frame);
}

// Whether the colophon is the frame on the display, or under the charging screen.
bool colophonShown() { return lastFrame().path == cover_info::COLOPHON_PATH; }

// The frame to show: the colophon when one is due, else the layout's.
Choice layoutFrame() {
  std::string frame;
  return colophonFrame(frame) ? Choice{Frame{frame}} : shownFrame();
}

// dip-q1f.23: what the cover pet stands on. The clock band is its floor and
// the page its background; with no band, the display's bottom edge.
cover_pet::Floor bandFloor() {
  return cover_pet::across(cover_clock::drawsBand() ? CLOCK_BAND_FIRST_ROW : sharp_lcd::HEIGHT);
}

// The floor (pet_floor::choose) of a frame, the colophon or not: Clock
// (large) has the pet on top of the hours, Book info on its progress bar, as
// far as the reader has got.
cover_pet::Floor petFloor(const bool colophon) {
  const bool bookInfo = cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_BOOK_INFO;
  cover_info::Bar bar{};
  const bool barKnown = bookInfo && cover_info::progressBar(bar);
  switch (pet_floor::choose(clockPage(), colophon, bookInfo, barKnown)) {
    case pet_floor::Floor::LARGE_CLOCK:
      return cover_pet::Floor{CLOCK_LARGE_HOURS_ROW, CLOCK_LARGE_LEFT * 8,
                              (CLOCK_LARGE_LEFT + 2 * CLOCK_LARGE_DIGIT_BYTES) * 8};
    case pet_floor::Floor::PROGRESS_BAR:
      return cover_pet::Floor{bar.top, bar.left, bar.reached};
    case pet_floor::Floor::BAND:
      break;
  }
  return bandFloor();
}

// The floor of the frame on show, which is remembered before the pet is given it.
cover_pet::Floor petFloor() { return petFloor(colophonShown()); }

uint8_t burstRows[LINES_PER_BURST * sharp_lcd::ROW_BYTES];
uint8_t burstOut[sharp_lcd::burstBytes(LINES_PER_BURST)];

static_assert(cover_flourish::BURST_ROWS == LINES_PER_BURST, "the flourish fills burstRows");

// dip-q1f.32: the closing flourish's rows, read from the frame a row at a
// time (the first read seeks to it: a pack's frame starts part way in), with
// the frame's overlays (dip-q1f.35), and sent to the display. Past the
// deadline reads fail, so the flourish stops and the frame is streamed plainly.
class FlourishIo final : public cover_flourish::Io {
 public:
  FlourishIo(HalFile& file, const Frame& frame, frame_overlays::Overlays& overlays, const unsigned long startMs)
      : file(file), offset(frame.offset), overlays(overlays), startMs(startMs) {}

  bool frameRow(const int row, uint8_t* out) override {
    const bool ok = !cover_flourish::pastDeadline(startMs, millis()) &&
                    (row == next || file.seek(offset + static_cast<size_t>(row) * sharp_lcd::ROW_BYTES)) &&
                    file.read(out, sharp_lcd::ROW_BYTES) == sharp_lcd::ROW_BYTES;
    next = ok ? row + 1 : -1;
    if (ok) frame_overlays::applyRow(overlays, row, out);
    return ok;
  }
  bool writeRows(const int first, const int count, const uint8_t* rows) override {
    return coverDisplay.writeRows(first, count, rows);
  }
  void wait(const int ms) override { delay(ms); }

 private:
  HalFile& file;
  size_t offset;
  frame_overlays::Overlays& overlays;
  unsigned long startMs;
  int next = -1;
};

// The frame's file, open, with the whole frame in it.
bool openFrame(const Frame& frame, HalFile& file) {
  return Storage.openFileForRead("LCD", frame.path, file) &&
         file.fileSize64() >= static_cast<uint64_t>(frame.offset) + cover_frame::FRAME_BYTES;
}

// The frame's rows above the band, which is drawn over the rest.
int flourishRows() { return cover_clock::drawsBand() ? CLOCK_BAND_FIRST_ROW : sharp_lcd::HEIGHT; }

// The flourish over `frame` with its overlays, the pet's page already kept,
// so the pet it keeps drawn (or Pet's hop ends on) is the one drawNow draws.
// False for OFF, or when it stops part way: the frame is then left to the
// plain stream.
bool playFlourish(const Frame& frame, const cover_flourish::Kind kind, frame_overlays::Overlays& overlays) {
  if (!cover_flourish::drawsFrame(kind)) return false;
  const unsigned long start = millis();
  cover_flourish::Pet pet{};
  cover_pet::Shown shown{};
  if (cover_pet::shownAt(cover_clock::minuteNow(), shown)) pet = {shown.frames, shown.pose, shown.floor};
  HalFile file;
  bool played = openFrame(frame, file);
  if (played) {
    FlourishIo io(file, frame, overlays, start);
    played = cover_flourish::play({kind, flourishRows(), cover_clock::progress(), pet}, io, burstRows) &&
             (kind != cover_flourish::PET || cover_flourish::hop(pet, io, burstRows));
  }
  LOG_INF("LCD", "Closing flourish %d: %lu ms (fell back: %s)", played ? static_cast<int>(kind) : 0, millis() - start,
          played ? "no" : "yes");
  return played;
}

// dip-q1f.35: the dust due over `frame` from the days since the last reading
// day, over a book's cover or a text layout's page. None over If found's
// contact details, a finished book's colophon, the lockup shown with no book,
// or a clock face (Clock (large), which the ULP redraws, and the literary
// clock); and none in the rows another owns: the band and the date under it,
// the pet's strip over `floor`, and the finish forecast that a rewrite may
// blank. Reads the reading log (and the pet's stats with a pet) from the SD card.
void dustFor(const Frame& frame, const cover_pet::Floor& floor, cover_dust::Overlay& dust) {
  const uint8_t layout = cover_deck::shownLayout();
  if (!SETTINGS.coverDust || clockPage() || literaryPage() || layout == CrossPointSettings::COVER_LAYOUT_IF_FOUND ||
      frame.path == literary_clock::PATH || frame.path == cover_info::COLOPHON_PATH ||
      frame.path == cover_info::LOGO_PATH) {
    return;
  }
  const int32_t lastRead = pace_store::lastReadDay(cover_pet::chosen());
  dust.level = cover_dust::level(cover_dust::daysUnread(lastRead, pace_store::today()));
  if (dust.level == 0) return;
  dust.seed = static_cast<uint32_t>(lastRead);  // new dust after each reading
  if (cover_clock::drawsBand()) {
    cover_dust::keepClear(dust, CLOCK_BAND_FIRST_ROW, sharp_lcd::HEIGHT - CLOCK_BAND_FIRST_ROW);
  }
  if (cover_pet::chosen()) cover_dust::keepClear(dust, floor.row - PET_HEIGHT, PET_HEIGHT);
  int forecastFirst = 0;
  int forecastRows = 0;
  if (cover_info::forecastRows(frame.path, forecastFirst, forecastRows)) {
    cover_dust::keepClear(dust, forecastFirst, forecastRows);
  }
}

// dip-q1f.40: cover_scenery::firstRow over `frame`'s rows on the card.
int sceneryFirstRow(const Frame& frame, const int floorRow) {
  HalFile file;
  const bool open = openFrame(frame, file);
  int next = -1;  // the row the file is at, or -1 to seek
  return cover_scenery::firstRow(floorRow, [&](const int y, uint8_t* row) {
    const bool ok = open && (y == next || file.seek(frame.offset + static_cast<size_t>(y) * sharp_lcd::ROW_BYTES)) &&
                    file.read(row, sharp_lcd::ROW_BYTES) == sharp_lcd::ROW_BYTES;
    next = ok ? y + 1 : -1;
    return ok;
  });
}

// dip-q1f.40: the season's scenery behind the pet on `floor`, by the date
// alone (none with the clock not set), on the frames cover_scenery::choose
// gives it: in the band of rows over the floor, which on a page set in type
// starts under the page's lowest ink, so no title or passage is drawn over.
void sceneryFor(const Frame& frame, const cover_pet::Floor& floor, cover_scenery::Overlay& scenery) {
  cover_scenery::Facts facts;
  facts.petChosen = cover_pet::chosen();
  facts.largeClock = clockPage();
  facts.literaryClock = literaryPage();
  facts.ifFound = cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_IF_FOUND;
  facts.colophon = frame.path == cover_info::COLOPHON_PATH;
  facts.literaryPack = frame.path == literary_clock::PATH;
  facts.logo = frame.path == cover_info::LOGO_PATH;
  facts.picture = cover_art::isPicture(frame.path);
  const cover_scenery::Backdrop backdrop = cover_scenery::choose(facts);
  if (backdrop == cover_scenery::Backdrop::NONE) return;
  const int32_t today = pace_store::today();
  scenery.season = pet_season::at(today);
  if (scenery.season == pet_season::NONE) return;
  scenery.day = today;
  scenery.floor = floor.row;
  scenery.left = floor.left;
  scenery.right = floor.right;
  scenery.onPicture = backdrop == cover_scenery::Backdrop::PICTURE;
  scenery.first = scenery.onPicture ? floor.row - cover_scenery::BAND_ROWS : sceneryFirstRow(frame, floor.row);
}

// dip-q1f.29: notes the open book's progress for its cover's reveal. An
// unknown progress, or a book that is not an EPUB (whose cover showBook never
// shows), keeps the last note. Reads the open book's progress from
// cover_clock::refreshProgress.
void noteReveal() {
  const int percent = cover_clock::progress();
  const std::string& book = APP_STATE.openEpubPath;
  if (!SETTINGS.coverReveal || percent < 0 || percent > 100 || !FsHelpers::hasEpubExtension(book)) return;
  // Constructing an Epub only derives its cache path; off the stack, freed here.
  const auto epub = makeUniqueNoThrow<Epub>(book, "/.crosspoint");
  if (!epub) return;
  revealMagic = 0;  // until the note is whole
  revealCover = cover_reveal::seedFor(cover_art::framePath(*epub, cover_frame::Fit::Fill).c_str());
  revealPercent = percent;
  revealMagic = REVEAL_MAGIC;
  revealNotedThisBoot = true;
}

// dip-q1f.29: the reveal over the book's own cover picture (not its jacket,
// set in type, nor the custom image), with the setting on and a progress
// noted for that cover. Otherwise none: the whole cover.
void revealFor(const Frame& frame, cover_reveal::Overlay& reveal) {
  if (!SETTINGS.coverReveal || bookFrameMagic != FRAME_MAGIC || !cover_art::isPicture(frame.path) ||
      frame.path != storedPath(bookFramePath, sizeof(bookFramePath)) || revealMagic != REVEAL_MAGIC ||
      (esp_reset_reason() == ESP_RST_POWERON && !revealNotedThisBoot)) {
    return;
  }
  const uint32_t seed = cover_reveal::seedFor(frame.path.c_str());
  if (seed != revealCover || revealPercent < 0 || revealPercent > 100) return;
  reveal.percent = revealPercent;
  reveal.seed = seed;
}

// What is drawn over `frame` as it streams (FrameOverlays.h), with the pet on
// `floor`: worked out afresh, nothing kept from the frame before.
void overlaysFor(const Frame& frame, const cover_pet::Floor& floor, frame_overlays::Overlays& out) {
  out = frame_overlays::Overlays{};
  revealFor(frame, out.reveal);
  dustFor(frame, floor, out.dust);
  sceneryFor(frame, floor, out.scenery);
}

// One frame's overlays and their work, off the stack (about 250 bytes).
frame_overlays::Overlays frameOverlays;

// The one way a frame file goes up with its overlays: works them out, plays
// `flourish` over the frame or streams it plainly (rows [whiteFrom, whiteFrom
// + whiteRows) white), records the overlays shown, and keeps the pet's page
// on `floor` with the same overlays, so the display and the pet's rows cannot
// drift apart. A flourish needs the pet's page first, so it is kept before
// and stays the new frame's even when the frame does not go up. A plain
// stream keeps it once written; with `pageNeeded` false (the hourly rewrite
// of a frame the pet's page already holds), only when an overlay draws or
// drew something. False when the frame did not go up.
bool streamFrame(const Frame& frame, const cover_pet::Floor& floor,
                 const cover_flourish::Kind flourish = cover_flourish::OFF, const int whiteFrom = 0,
                 const int whiteRows = 0, const bool pageNeeded = true) {
  const uint32_t before = overlaysShown;
  overlaysShown = 0;  // until the frame is up
  overlaysFor(frame, floor, frameOverlays);
  const bool flourishing = flourish != cover_flourish::OFF;
  if (flourishing) cover_pet::keepFrameFile(floor, frame, &frameOverlays);
  if (!playFlourish(frame, flourish, frameOverlays) &&
      !coverDisplay.writeFrameFile(frame, whiteFrom, whiteRows, &frameOverlays)) {
    // A flourish may have stopped midway. Retry on the next sleep.
    overlaysShown = frame_overlays::UNKNOWN_KEY;
    return false;
  }
  overlaysShown = frame_overlays::key(frameOverlays);
  if (!flourishing && (pageNeeded || overlaysShown != 0 || before != 0)) {
    cover_pet::keepFrameFile(floor, frame, &frameOverlays);
  }
  return true;
}

void showFrame(const Choice& choice, const cover_flourish::Kind flourish = cover_flourish::OFF) {
  if (choice.empty()) return;
  const bool flourishing = flourish != cover_flourish::OFF;
  if (flourishing) {
    // A frame gone from the card (its book deleted while awake) leaves the
    // display and the pet's page as they are, as with no flourish.
    {
      HalFile probe;  // closed before the stream opens the file
      if (!openFrame(choice.frame, probe)) return;
    }
  }
  // The new frame's floor: the frame is remembered only once it is up.
  if (!streamFrame(choice.frame, petFloor(choice.frame.path == cover_info::COLOPHON_PATH), flourish)) {
    if (flourishing) {
      // The pet's page already holds the new frame's rows: record that frame
      // too, so the hourly rewrite retries it rather than drawing the old one
      // under them. The pet's rows may be part drawn: the ULP draws it afresh
      // on its next minute.
      rememberFrame(choice.frame);
      markStale(choice.staleIn);
      cover_pet::redrawNextMinute();
    }
    return;
  }
  noteWrite();
  rememberFrame(choice.frame);
  markStale(choice.staleIn);
  cover_clock::drawNow();  // the band, in the layout that has one, sits over the frame's bottom rows
}

// The layouts drawn afresh as the reader closes rather than from a cached
// picture: from the book's text, the vocabulary history (a new word each
// close, dip-q1f.30), and the literary clock's time.
bool textPage() {
  const uint8_t layout = cover_deck::shownLayout();
  return layout == CrossPointSettings::COVER_LAYOUT_BOOK_INFO || layout == CrossPointSettings::COVER_LAYOUT_HIGHLIGHT ||
         layout == CrossPointSettings::COVER_LAYOUT_IF_FOUND || layout == CrossPointSettings::COVER_LAYOUT_LAST_LINE ||
         layout == CrossPointSettings::COVER_LAYOUT_WORD || literaryPage();
}

void showLayoutFrame(const Choice& choice, const cover_flourish::Kind flourish = cover_flourish::OFF) {
  if (choice.empty()) {
    // No frame yet (no book on the card): the dyad.ink lockup (dip-7cg.26),
    // or white if it cannot be drawn, never the last layout.
    std::string logo;
    if (cover_info::buildLogoFrame(logo)) {
      showFrame(Choice{Frame{logo}}, flourish);
      return;
    }
    lastFrameMagic = 0;  // white goes on show: no older frame for a rewrite to bring back
    coverDisplay.clear();
    noteWrite();
    overlaysShown = 0;
    staleMagic = 0;
    cover_pet::keepWhite(bandFloor());
    cover_clock::drawNow();
    return;
  }
  showFrame(choice, flourish);
}

// The layout's whole picture: Clock (large) is drawn by cover_clock alone.
void showLayout() {
  if (clockPage()) {
    staleMagic = 0;
    overlaysShown = 0;
    cover_pet::keepWhite(petFloor());
    cover_clock::drawNow();
    return;
  }
  showLayoutFrame(layoutFrame());
}

static_assert(charging_page::HEIGHT == sharp_lcd::HEIGHT && charging_page::ROW_BYTES == sharp_lcd::ROW_BYTES,
              "the charging page is the display's size");

// The charging screen, when the settings and the charger ask for it: USB power,
// a level the gauge vouches for, and a layout the ULP does not redraw whole.
bool showCharging() {
  const auto status = HalPowerManager::readBatteryStatus();
  if (!onUsbPower(status) || !SETTINGS.coverChargingScreen || clockPage() || !coverDisplay.ready() ||
      !status.percentageKnown || !status.chargingKnown) {
    return false;
  }
  const int percent = std::min<int>(status.percentage, 100);
  auto& estimate = chargeEstimate();
  charge_estimate::observe(estimate, esp_rtc_get_time_us(), percent, status.charging);
  const charging_page::View view{percent, charge_estimate::status(status.charging, percent),
                                 charge_estimate::minutesToFull(estimate, percent)};

  // The words, from the sheet drawn before sleep; without it, figures alone.
  std::unique_ptr<uint8_t[]> labels(new (std::nothrow) uint8_t[charging_page::LABEL_SHEET_BYTES]);
  if (labels) {
    HalFile file;
    if (!Storage.openFileForRead("LCD", cover_info::CHARGING_LABELS_PATH, file) ||
        file.read(labels.get(), charging_page::LABEL_SHEET_BYTES) != charging_page::LABEL_SHEET_BYTES) {
      labels.reset();
    }
  }
  uint8_t rows[LINES_PER_BURST * sharp_lcd::ROW_BYTES];
  // The band's rows are left to the band when it shows, so it does not blank
  // on each redraw.
  const int lastRow = cover_clock::drawsBand() ? CLOCK_BAND_FIRST_ROW : sharp_lcd::HEIGHT;
  for (int first = 0; first < lastRow; first += LINES_PER_BURST) {
    const int n = std::min(LINES_PER_BURST, lastRow - first);
    for (int i = 0; i < n; ++i) {
      charging_page::row(view, labels.get(), first + i, rows + i * sharp_lcd::ROW_BYTES);
    }
    if (!coverDisplay.writeRows(first, n, rows)) return false;
  }
  chargingShownMagic = CHARGING_MAGIC;
  overlaysShown = 0;  // pages other than frame files get no overlays
  staleMagic = 0;     // the layout under the screen is drawn again when it goes
  noteWrite();
  cover_pet::keepPage(bandFloor(), [&view, &labels](const int row, uint8_t* out) {
    charging_page::row(view, labels.get(), row, out);
    return true;
  });
  cover_clock::drawNow();  // the band over the page's bottom rows
  LOG_INF("LCD", "Charging screen: %d%%, %d min to full", percent, view.minutesToFull);
  return true;
}

// The book's own cover, or its jacket (dip-q1f.34) when it has no cover that
// decodes, both cached in its .crosspoint directory. A cover build that
// stopped has no jacket in its place: the cover may yet decode.
cover_art::Build bookFrame(const Epub& epub, std::string& path, bool (*shouldStop)()) {
  const cover_art::Build cover = cover_art::ensureFrame(epub, cover_frame::Fit::Fill, shouldStop);
  if (cover == cover_art::Build::Ready) path = cover_art::framePath(epub, cover_frame::Fit::Fill);
  if (cover != cover_art::Build::Failed) return cover;
  path = cover_art::jacketPath(epub);
  return cover_art::frameCached(path) ||
                 cover_info::buildJacketFrame(epub.getTitle(), epub.getAuthor(), epub.getPath(), path)
             ? cover_art::Build::Ready
             : cover_art::Build::Failed;
}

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
  if (!ready_) return;
  burst(sharp_lcd::ALL_CLEAR, sizeof(sharp_lcd::ALL_CLEAR));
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

bool HalCoverDisplay::writeFrameFile(const cover_display::Frame& frame, const int whiteFrom, const int whiteRows,
                                     frame_overlays::Overlays* overlays) {
  if (!ready_) return false;
  HalFile file;
  if (!openFrame(frame, file) || (frame.offset > 0 && !file.seek(frame.offset))) return false;
  // A short SD read must not replace half the displayed cover.
  std::unique_ptr<uint8_t, decltype(&heap_caps_free)> pixels(
      static_cast<uint8_t*>(heap_caps_malloc(cover_frame::FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
      heap_caps_free);
  if (!pixels || file.read(pixels.get(), cover_frame::FRAME_BYTES) != static_cast<int>(cover_frame::FRAME_BYTES))
    return false;
  for (int row = 0; row < sharp_lcd::HEIGHT; ++row) {
    auto* line = pixels.get() + row * sharp_lcd::ROW_BYTES;
    if (row >= whiteFrom && row < whiteFrom + whiteRows) memset(line, 0xFF, sharp_lcd::ROW_BYTES);
    if (overlays) frame_overlays::applyRow(*overlays, row, line);
  }
  return writeRows(0, sharp_lcd::HEIGHT, pixels.get());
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
namespace {
bool rewriteLast(bool pageNeeded = true);
void restoreAfterCharging();
}  // namespace

void clockPageWritten() { noteWrite(); }

bool showBook(const Epub& epub, bool (*shouldStop)()) {
  if (!coverDisplay.ready()) return true;
  const unsigned long start = millis();
  // The cover is kept for the cover layouts even while another is chosen.
  std::string frame;
  const cover_art::Build build = bookFrame(epub, frame, shouldStop);
  if (build == cover_art::Build::Stopped) {
    LOG_INF("LCD", "Cover gave way to a key after %lu ms", millis() - start);
    return false;
  }
  const bool haveCover = build == cover_art::Build::Ready && store(bookFramePath, sizeof(bookFramePath), frame);
  bookFrameMagic = haveCover ? FRAME_MAGIC : 0;
  // A book with neither cover nor jacket leaves the cover layouts as they
  // were, but for another book's colophon (dip-q1f.33).
  if (!haveCover && !textPage() && !clockPage() && !colophonShown()) return true;
  // The display write (a third of a second) does not stop part way: a key
  // down now has it wait for the next try.
  if (shouldStop && shouldStop()) {
    LOG_INF("LCD", "Cover write gave way to a key after %lu ms", millis() - start);
    return false;
  }
  // The same book reopened: its picture is on the display already. A picture
  // layout with the frame and overlays that are due is left alone (the cover
  // is not seen with the reader open, and the write held the main loop for
  // about 350 ms just as the first page showed). Text layouts are drawn
  // afresh on the way to sleep; a clock or the charging screen goes on as it did.
  if (!textPage() && !clockPage() && !chargingShown()) {
    const Choice due = layoutFrame();
    const Frame shown = lastFrame();
    if (!due.empty() && due.frame.path == shown.path && due.frame.offset == shown.offset) {
      overlaysFor(shown, petFloor(), frameOverlays);
      if (frame_overlays::key(frameOverlays) == overlaysShown) {
        LOG_INF("LCD", "Cover already shown (%lu ms)", millis() - start);
        return true;
      }
    }
    showLayoutFrame(due);
  } else {
    showLayout();
  }
  LOG_INF("LCD", "Cover shown in %lu ms", millis() - start);
  return true;
}

bool bookFrameBuilt(const Epub& epub) {
  return cover_art::frameCached(cover_art::framePath(epub, cover_frame::Fit::Fill));
}

void restoreLastBook() {
  // Deep sleep and soft resets keep the book's frame path in RTC memory; a
  // power-on loses it, though the frame file stays in the book's cache. This
  // runs before the fonts are loaded, so the layout is drawn on loop()'s
  // first pass: with no book too, as If found needs none (dip-q1f.14).
  if (!coverDisplay.ready() || esp_reset_reason() != ESP_RST_POWERON) return;
  bookFrameMagic = 0;
  drawAfterPowerOn = true;
  const auto& books = RECENT_BOOKS.getBooks();
  if (books.empty()) return;
  const std::string frame = cover_art::cachedFrame(books.front().path, cover_frame::Fit::Fill);
  if (frame.empty() || !store(bookFramePath, sizeof(bookFramePath), frame)) return;
  bookFrameMagic = FRAME_MAGIC;
  LOG_INF("LCD", "Last book's cover restored");
}

static bool redrawRequested = false;

void requestRedraw() { redrawRequested = true; }

void loop() {
  // After a power-on, the layout once the fonts are in (restoreLastBook()).
  if (drawAfterPowerOn && coverDisplay.ready()) {
    drawAfterPowerOn = false;
    if (!clockPage()) showLayout();
  }
  // The Recent list emptied, on the reader or by a card changed while asleep:
  // the logo takes the last book's place, as after a power-on. Once the
  // charging screen is down, as that brings back the frame under it.
  if (coverDisplay.ready() && Storage.ready() && !chargingShown() &&
      cover_no_book::forgetsBook(bookFrameMagic == FRAME_MAGIC, RECENT_BOOKS.getBooks().empty(),
                                 activityManager.isReaderActivity())) {
    bookFrameMagic = 0;
    if (!clockPage()) showLayout();
    LOG_INF("LCD", "No recent book: its cover is forgotten");
  }
  // The layout and the band's items: a change can start the ULP clock, or add
  // or remove the band (the clock, progress and reading-goal items are its
  // only content besides the battery). A change to the moon setting redraws
  // the date. dip-q1f.33: the colophon setting puts the card up or takes it
  // down; its bit is clear of the pet's room to grow. dip-q1f.36: the layout
  // is the one shown, which a change to the layout setting or the deck's
  // puts back to the chosen one; the deck's bit only while it can turn.
  // dip-q1f.35: the dust setting draws the frame again with or without it;
  // dip-q1f.29: the reveal setting likewise.
  cover_deck::noteSettings();
  static int applied = -1;
  const int wanted = (SETTINGS.coverReveal ? 1 << 19 : 0) | (SETTINGS.coverDust ? 1 << 18 : 0) |
                     (cover_deck::deckTurns() ? 1 << 17 : 0) | (SETTINGS.coverColophon ? 1 << 16 : 0) |
                     SETTINGS.coverPet << 10 | cover_deck::shownLayout() << 6 | (SETTINGS.coverShowMoon ? 32 : 0) |
                     (SETTINGS.coverBatteryDays ? 16 : 0) | (SETTINGS.coverShowGoal ? 8 : 0) |
                     (SETTINGS.coverShowClock ? 4 : 0) | (SETTINGS.coverShowProgress ? 2 : 0) |
                     (SETTINGS.coverShowBattery ? 1 : 0);
  // dip-q1f.15: an unplugging while awake, so no charge rate spans it.
  // A wake on USB power: the next rise only marks a step (the reader's own
  // load, and a sample inside a step at sleep). Off, nothing is kept, so
  // turning the screen on starts afresh.
  static bool wakeNoted = false;
  if (!wakeNoted) {
    wakeNoted = true;
    charge_estimate::restart(chargeEstimate());
  }
  if (!SETTINGS.coverChargingScreen) charge_estimate::forget(chargeEstimate());
  static unsigned long lastPowerCheck = 0;
  if (SETTINGS.coverChargingScreen && (lastPowerCheck == 0 || millis() - lastPowerCheck >= POWER_CHECK_MS)) {
    lastPowerCheck = millis() | 1;
    onUsbPower(HalPowerManager::readBatteryStatus());
  }
  // The charging screen is for the closed reader only; awake, the layout
  // comes back.
  const bool takeDown = chargingShown() && coverDisplay.ready();
  if (takeDown) {
    chargingShownMagic = 0;
    if (!clockPage() && (applied == wanted || applied < 0)) restoreAfterCharging();
  }
  if (applied == wanted && !redrawRequested) {
    if (!takeDown && coverDisplay.ready() && refresh.due(esp_rtc_get_time_us()) && Storage.ready()) {
      RenderLock lock(RenderLock::Mode::Try);
      if (!lock.ownsLock()) return;
      if (clockPage()) {
        cover_clock::drawNow();
      } else if (!rewriteLast()) {
        refresh.failed(esp_rtc_get_time_us());
      }
    }
    return;
  }
  redrawRequested = false;
  const bool first = applied < 0;
  applied = wanted;
  // dip-q1f.11: a highlight is kept on the card only while its layout can
  // show (chosen, or in a deck that turns, dip-q1f.36).
  if (!cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_HIGHLIGHT)) cover_info::saveHighlight("", "");
  // dip-q1f.9: the last line read, likewise.
  if (!cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_LAST_LINE)) cover_info::saveLastLine("", "");
  // dip-q1f.23: a pet with no page kept (its ULP loaded afresh by an update)
  // gets the layout drawn again, as the first boot after a change would.
  const bool petWaits = first && cover_pet::chosen() && !cover_pet::pageKept();
  if (!coverDisplay.ready() || (first && (!petWaits || takeDown))) return;
  if (!first) cover_clock::begin();
  showLayout();
}

void beforeSleep() {
  const unsigned long start = millis();
  // The progress only changes while awake; the band and Book info show it,
  // and the reader picks a new highlight as it closes, and keeps its place,
  // which Last line read shows.
  cover_clock::refreshProgress();
  if (!coverDisplay.ready()) return;
  noteReveal();  // dip-q1f.29: before any frame goes up, or its overlays are compared
  std::string colophonPath;
  const bool colophon = colophonFrame(colophonPath);
  // dip-q1f.36: closing the lid moves the deck on, but not under a colophon,
  // whose band would change under it; the deck goes on once the card goes.
  const bool moved = !colophon && halLid.isClosed() && cover_deck::advance();
  // A ULP not yet started (a deck from Cover only, no pet) starts for a band
  // with a clock before the frame is drawn. A running one gets the clock
  // mode and the band's items from releaseBus.
  if (moved && !cover_clock::ulpRunning()) cover_clock::begin();
  // dip-q1f.15: the charging screen's words, in case USB power comes while asleep.
  chargingArmedMagic = SETTINGS.coverChargingScreen && !clockPage() ? CHARGING_MAGIC : 0;
  if (chargingArmedMagic == CHARGING_MAGIC) {
    const uint32_t wanted = label_sheet::signature(SETTINGS.language, CROSSPOINT_VERSION);
    if (label_sheet::needsBuild(Storage.exists(cover_info::CHARGING_LABELS_PATH), labelsMagic == LABELS_MAGIC,
                                labelsBuiltFor, wanted) &&
        cover_info::buildChargingLabels()) {
      labelsBuiltFor = wanted;
      labelsMagic = LABELS_MAGIC;
    }
  }
  // A text layout's frame is drawn afresh, as is a finished book's colophon
  // (dip-q1f.33), the layout that takes its place once it goes, and the
  // layout the deck moved to: shown, or kept under the charging screen for
  // when the reader is unplugged.
  const bool redraw = moved || colophon || textPage() || (colophonShown() && !clockPage());
  Choice frame{Frame{colophonPath}};
  if (redraw && !colophon) frame = shownFrame();
  // dip-q1f.32: a lid close plays the flourish as the frame goes up; a
  // layout not drawn afresh has its frame, already up, played again.
  const auto flourish = cover_flourish::pick(SETTINGS.coverFlourish, halLid.isClosed(), cover_pet::onDisplay());
  if (showCharging()) {
    // Under the screen, the frame unplugging brings back: none for a layout
    // drawn afresh with no frame, so it comes back white, not an older picture.
    if (!frame.empty()) {
      rememberFrame(frame.frame);
    } else if (redraw) {
      lastFrameMagic = 0;
    }
  } else if (redraw) {
    showLayoutFrame(frame, flourish);
  } else if (!clockPage()) {
    // A layout not drawn afresh: its frame, already up, put up again to play
    // the flourish, or when its overlays are no longer what is due (dip-q1f.35:
    // the dust gone after reading, or the setting changed; dip-q1f.40: a new
    // day's scenery, or a season begun or over). Not the literary
    // pack: replayed through rememberFrame, its slot mark would be cleared.
    const Frame shown = lastFrame();
    if (!shown.empty() && shown.path != literary_clock::PATH) {
      bool replay = flourish != cover_flourish::OFF;
      if (!replay) {
        overlaysFor(shown, petFloor(), frameOverlays);
        replay = frame_overlays::key(frameOverlays) != overlaysShown;
      }
      if (replay) showFrame(Choice{shown}, flourish);
    }
  }
  LOG_INF("LCD", "Cover before sleep: %lu ms", millis() - start);
}

namespace {
// Brings up what a cover rewrite needs on an early wake, before setup() runs:
// the RTC, the SD card, the settings and app state it reads, and the display's
// bus. cover_clock::begin() draws the large clock's whole page, or the band.
bool bringUpForRewrite(bool clearObsolete) {
  halClock.begin();
  if (!Storage.begin()) {
    // Without settings we cannot redraw the band. Leave its rows in place.
    if (clearObsolete) {
      SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
      if (coverDisplay.begin(halClock.oneHzClockOut())) {
        memset(burstRows, 0xFF, sizeof(burstRows));
        for (int y = 0; y < CLOCK_BAND_FIRST_ROW; y += LINES_PER_BURST) {
          coverDisplay.writeRows(y, std::min<int>(LINES_PER_BURST, CLOCK_BAND_FIRST_ROW - y), burstRows);
        }
        cover_pet::forgetPage();
        overlaysShown = frame_overlays::UNKNOWN_KEY;
      }
    }
    return false;
  }
  // This runs before setup() loads them: the layout and band items come from
  // the settings, the book's progress from the app state.
  SETTINGS.loadFromFile();
  // The timezone is not kept through deep sleep: without it the band's clock
  // and the reading goal's day (dip-q1f.12) would follow UTC.
  timezones::applyToClock();
  APP_STATE.loadFromFile();
  SPI.begin(BoardConfig::ACTIVE.display.sclk, -1, BoardConfig::ACTIVE.display.mosi, -1);
  return coverDisplay.begin(halClock.oneHzClockOut()) && cover_clock::begin();
}

// The last frame written again, after the clock is up, into `written`: Book
// info's finish forecast left white once its words no longer hold
// (dip-q1f.37), as the page is not drawn again before the reader is opened.
// The forecast's rows reach the display only through writeFrameFile: the
// pet's kept page (cover_pet::keepFrameFile) holds rows above the bar, never
// the forecast under it. A pet floor below the bar would break that.
// dip-q1f.39: from the literary clock's pack, the slot for the time now.
// A pack that is gone or cut short, or no clock: white, with nothing kept to
// write again, rather than a passage claiming a time it is not. Any other
// frame goes up through streamFrame, which keeps the pet's page as
// `pageNeeded` asks.
bool writeStoredFrame(Frame& written, const bool pageNeeded) {
  written = lastFrame();
  if (written.empty()) return false;
  if (written.path == literary_clock::PATH) {
    Choice now;
    if (literaryFrame(now) && coverDisplay.writeFrameFile(now.frame)) {
      overlaysShown = 0;  // a clock face: no overlays
      written = now.frame;
      rememberFrame(written);
      markStale(now.staleIn);
      return true;
    }
    // Keep the pack for the retry, but never display a passage naming an obsolete time.
    LOG_ERR("LCD", "Literary clock: slot not written, cover left white");
    coverDisplay.clear();
    overlaysShown = 0;
    staleMagic = 0;
    cover_pet::keepWhite(bandFloor());
    cover_clock::drawNow();
    return false;
  }
  int firstRow = 0;
  int rows = 0;
  cover_info::staleForecastRows(written.path, pace_store::today(), firstRow, rows);
  return streamFrame(written, petFloor(), cover_flourish::OFF, firstRow, rows, pageNeeded);
}

// The last frame again (FW-19), or the large clock's page, which
// cover_clock::begin() drew. False when the frame needs another attempt.
bool rewriteLast(const bool pageNeeded) {
  Frame written;
  if (!clockPage() && lastFrameMagic != FRAME_MAGIC) {
    overlaysShown = 0;
    coverDisplay.clear();
    noteWrite();
    cover_pet::keepWhite(bandFloor());
    cover_clock::drawNow();
    return true;
  }
  if (!clockPage() && !writeStoredFrame(written, pageNeeded)) return false;
  if (clockPage()) {
    cover_pet::keepWhite(petFloor());
    cover_pet::draw(CLOCK_MINUTE_UNKNOWN, true);
  } else {
    noteWrite();
    // The charging screen may have been under it: streamFrame kept the pet's
    // page for any frame but the literary clock's slot, written directly.
    if (written.path == literary_clock::PATH) cover_pet::keepFrameFile(petFloor(), written);
    cover_clock::drawNow();
  }
  return true;
}

// Do not leave the unplugged charging page up if its replacement is unreadable.
void restoreAfterCharging() {
  refresh.failed(esp_rtc_get_time_us());
  if (rewriteLast() || lastFrame().path == literary_clock::PATH) return;
  coverDisplay.clear();
  overlaysShown = 0;
  cover_pet::keepWhite(bandFloor());
  cover_clock::drawNow();
}

// The hourly rewrite or the midnight one for the date under the clock.
bool rewriteDue() {
  const uint64_t now = esp_rtc_get_time_us();
  if (refresh.retrying) return refresh.due(now);
  return refresh.due(now + STALE_SLACK_US) || cover_clock::crossedMidnightSince(lastRewriteTick);
}
}  // namespace

void chargerWakeMaintenance(const bool timer) {
  // Only the charging screen, to show on USB power or to take down, needs more
  // than the hourly rewrite; with the setting off, the wake is as it was.
  const bool usb = onUsbPower(HalPowerManager::readBatteryStatus());
  if (!chargingShown() && !(usb && chargingArmedMagic == CHARGING_MAGIC)) {
    if (timer || refresh.due(esp_rtc_get_time_us())) timerWakeMaintenance();
    return;
  }
  const bool unplugged = chargingShown() && !usb;
  const bool slotExpired = timer && takeStale();
  const bool due = slotExpired || (timer && rewriteDue()) || refresh.due(esp_rtc_get_time_us());
  if (refresh.retrying && !due && !unplugged) return;
  if (due && !chargingShown()) refresh.failed(esp_rtc_get_time_us());
  if (bringUpForRewrite(unplugged || slotExpired)) {
    const bool wasShown = chargingShown();
    chargingShownMagic = 0;
    if (showCharging()) {
      // Shown; redrawn on each wake while on USB power.
    } else if (wasShown) {
      restoreAfterCharging();
      LOG_INF("LCD", "Charging screen taken down");
    } else if (due && rewriteLast()) {
      LOG_INF("LCD", "Hourly cover rewrite");
    }
  } else if (chargingShown()) {
    if (!usb && coverDisplay.ready()) chargingShownMagic = 0;
    refresh.failed(esp_rtc_get_time_us());
  }
  Storage.prepareForDeepSleep();
}

bool wordOnShow() {
  return cover_deck::shownLayout() == CrossPointSettings::COVER_LAYOUT_WORD && !chargingShown() &&
         lastFrame().path == cover_info::FRAME_PATH;
}

void timerWakeMaintenance() {
  const bool slotExpired = takeStale();
  if (!slotExpired && !rewriteDue()) return;
  const bool retry = refresh.retrying;
  refresh.failed(esp_rtc_get_time_us());  // includes SD mount and bus failures
  // dip-7cg.57: the hourly rewrite is SD and SPI bound; 80 MHz does it at a
  // fraction of 240's current. The wake ends in deep sleep, so no restore.
  setCpuFrequencyMhz(80);
  if (bringUpForRewrite(slotExpired) && (clockPage() || rewriteLast(retry))) {
    LOG_INF("LCD", "Hourly cover rewrite");
  }
  Storage.prepareForDeepSleep();
}

uint64_t refreshWakeUs() {
  const uint64_t now = esp_rtc_get_time_us();
  const uint64_t slot = literary_clock::waitUs(staleValid(), now, staleAtUs);
  const uint64_t hourly = refresh.wait(now);
  return slot ? std::min(slot, hourly) : hourly;
}

void forgetRefresh() {
  staleMagic = 0;
  refresh = {};
}

Frame lastFrame() { return ::lastFrame(); }

}  // namespace cover_display

#endif
