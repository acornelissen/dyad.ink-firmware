#include "DualPanel.h"

#if FREEINK_DEVICE_DYADINK

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <ImageCache.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ButtonHints.h"
#include "Credits.h"
#include "CrossPointSettings.h"
#include "DyadLogo.h"
#include "DyadellFonts.h"
#include "HighlightPreview.h"
#include "KeyContact.h"
#include "PanelBReset.h"
#include "PanelBVisit.h"
#include "PetSprites.h"
#include "PreviewDelay.h"
#include "ProgressCache.h"
#include "SpreadStatusBar.h"
#include "components/UITheme.h"
#include "components/themes/BaseTheme.h"
#include "fontIds.h"
#include "pet.h"
#include "util/BookProgress.h"

extern GfxRenderer renderer;

// Rev A's panels share GPIO16; on Rev B panel B has GPIO48, Rev A's card detect
// line. Each revision has its own update tag (FirmwareBoardTag.cpp).
constexpr bool PANEL_B_OWN_RESET = FREEINK_DYADINK_REV_B;
static_assert(BoardConfig::DYADINK.display.rst == 16 &&
                  BoardConfig::DYADINK.displayB.rst == (PANEL_B_OWN_RESET ? 48 : 16),
              "The panel resets do not match the board revision this image is tagged for");

HalDisplay displayB;
GfxRenderer rendererB(displayB);

namespace dual_panel {

namespace {
bool panelBPresent = false;

// A background refresh of panel B from showBookContext(). Every path that next
// draws on panel B settles it first: that waits for the waveform and reseeds
// the differential baseline the async path skips.
bool refreshPending = false;
// dip-7cg.76.14: the splash's refresh of panel A is still running (panel B's is
// refreshPending). Panel A's framebuffer is read until it is settled.
bool splashPending = false;
// dip-7cg.55.5: panel B's text column, flush left on its margins (28 px at the
// hinge, 48 px at the outer edge), starting level with panel A's list.
namespace panel_b_layout {
constexpr int LEFT = 28;
constexpr int RIGHT_MARGIN = 48;
constexpr int TOP = 141;
constexpr int HEADING_STEP = 34;  // a heading or value line
constexpr int LINE_STEP = 30;     // a line of help text
constexpr int HELP_GAP = 18;      // before the help text
}  // namespace panel_b_layout
// What showBookContext() last put on panel B; reset when anything else draws there.
std::string shownKey = "\x01";
// dip-7cg.52: whether anything drew on panel B since the last render, so a
// screen that draws nothing there does not leave the last screen's behind.
panel_b_visit::State visitState;
uint32_t renderVisit = 0;
const char* const BLANK = "\x03";
// dip-7cg.77: night mode changed on this render, and panel B's refresh count then.
bool polarityChanged = false;
uint32_t polarityChangedAt = 0;
// The book cards' progress, kept for one screen visit (beginRender()).
progress_cache::Cache progressCache;
// dip-gya: showDrawnHoldingHints() drew on panel B in this visit.
panel_b_visit::HintsHold hintsHold;
// dip-gya: presentOnPanelB() showed this visit's frame there, and
// showDrawnOnPanelA() drew Look up's entry in panel A's buffer.
panel_b_visit::FrameOnPanelB frameOnB;
panel_b_visit::PanelAEntry entryOnA;

void settle() {
  // Every draw on panel B starts here: a frame presentOnPanelB() put there is gone.
  panel_b_visit::panelBDrawn(frameOnB);
  if (!refreshPending) return;
  rendererB.cleanupGrayscaleWithFrameBuffer();
  refreshPending = false;
}

// Panel B's button hints: wanted, set while panel A renders, and shown, what
// panel B's framebuffer holds, both as hintsKey().
std::string hintSelect, hintPrev, hintNext;
bool hintsDeferred = false;
const std::string NO_HINTS = "\x1f\x1f";
std::string shownHints = NO_HINTS;

// The Button hints setting is part of the key, so turning it redraws panel B.
// No hints is always NO_HINTS, whatever the setting: a screen with none (the
// reader) must never look changed, or syncHints() clears the hint areas over
// its page.
std::string hintsKey() {
  if (hintSelect.empty() && hintPrev.empty() && hintNext.empty()) return NO_HINTS;
  return std::string(SETTINGS.buttonHints ? "1" : "0") + hintSelect + '\x1f' + hintPrev + '\x1f' + hintNext;
}

void drawHints() {
  dyadink_hints::drawPanelB(rendererB, hintSelect, hintPrev, hintNext);
  shownHints = hintsKey();
}

struct PanelBPins {
  const int8_t rst = BoardConfig::ACTIVE.displayB.rst;
  const int8_t busy = BoardConfig::ACTIVE.displayB.busy;

  bool resetIsHigh() const {
    pinMode(rst, INPUT_PULLUP);
    delay(1);
    return digitalRead(rst) == HIGH;
  }
  void pulse() const {
    digitalWrite(rst, HIGH);
    pinMode(rst, OUTPUT);
    digitalWrite(rst, LOW);
    delay(10);
    digitalWrite(rst, HIGH);
  }
  bool busyIsHigh() const { return digitalRead(busy) == HIGH; }
  void waitMs(const int ms) const { delay(ms); }
};

bool findPanelB() {
  // With half B unplugged its BUSY floats, and every wait on panel B would run
  // to its 30 s timeout. An idle SSD1677 drives BUSY low; pulled up, a missing
  // one reads high.
  PanelBPins pins;
  pinMode(pins.busy, INPUT_PULLUP);
  delay(1);
  if (!PANEL_B_OWN_RESET) return !pins.busyIsHigh();
  if (panelBPresent) displayB.waitRefreshComplete();  // begun before: the reset must not cut a waveform short
  const panel_b_reset::Result result = panel_b_reset::wake(pins);
  if (result == panel_b_reset::Result::HeldLow) {
    pinMode(pins.rst, INPUT);
    LOG_ERR("DUAL", "Panel B's reset is held low: is this a Rev A board?");
  }
  return result == panel_b_reset::Result::Ready;
}
}  // namespace

void begin(const bool seamless) {
  panelBPresent = findPanelB();
  if (!panelBPresent) {
    LOG_ERR("DUAL", "Panel B not found: is half B connected?");
    return;
  }
  displayB.setPanelB();
  displayB.begin(seamless);
  // dip-7cg.44: without its framebuffer (out of memory), panel B is left out
  // rather than drawn through a null pointer.
  if (displayB.getFrameBuffer() == nullptr) {
    panelBPresent = false;
    LOG_ERR("DUAL", "Panel B framebuffer not allocated: panel B left out");
    return;
  }
  rendererB.begin();
}

bool present() { return panelBPresent; }

void displayBoth(const HalDisplay::RefreshMode mode) { displayPanels(mode, BOTH); }

void displayPanels(const HalDisplay::RefreshMode mode, const uint8_t panels) { displayPanels(mode, mode, panels); }

void displayPanels(const HalDisplay::RefreshMode modeA, const HalDisplay::RefreshMode modeB, const uint8_t panels) {
  settle();
  if (!panelBPresent) {
    if (panels & PANEL_A) renderer.displayBuffer(modeA);
    return;
  }
  if (panels & PANEL_A) renderer.displayBufferAsync(modeA);
  if (panels & PANEL_B) rendererB.displayBufferAsync(modeB);
  if (panels & PANEL_A) renderer.cleanupGrayscaleWithFrameBuffer();  // waits for A, reseeds its baseline
  if (panels & PANEL_B) rendererB.cleanupGrayscaleWithFrameBuffer();
}

void startBoth(const HalDisplay::RefreshMode mode) { startPanels(mode, BOTH); }

void startPanels(const HalDisplay::RefreshMode mode, const uint8_t panels) { startPanels(mode, mode, panels); }

void startPanels(const HalDisplay::RefreshMode modeA, const HalDisplay::RefreshMode modeB, const uint8_t panels) {
  settle();
  if (panels & PANEL_A) renderer.displayBufferAsync(modeA);
  if (panelBPresent && (panels & PANEL_B)) rendererB.displayBufferAsync(modeB);
}

void cleanForSleep() {
  if (!panelBPresent) return;
  settle();
  rendererB.displayBufferAsync(HalDisplay::HALF_REFRESH);
  refreshPending = true;
}

uint32_t refreshCount(const uint8_t panel) {
  return panel == PANEL_B ? displayB.refreshCount() : display.refreshCount();
}

uint32_t imageHash(const uint8_t panel) {
  const GfxRenderer& r = panel == PANEL_B ? rendererB : renderer;
  const uint8_t* const frame = r.getFrameBuffer();
  return frame ? spread::frameHash(frame, r.getBufferSize()) : 0;
}

namespace {
// Waits out panel B's B/W base and sends its grey planes.
void sendGrayPlanes(const uint8_t* lsb, const uint8_t* msb) {
  rendererB.waitRefreshComplete();
  const int rows = rendererB.getDisplayHeight();
  rendererB.writeGrayscalePlaneStrip(true, lsb, 0, rows);
  rendererB.writeGrayscalePlaneStrip(false, msb, 0, rows);
}
}  // namespace

void showGrayPlanes(const uint8_t* lsb, const uint8_t* msb) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  sendGrayPlanes(lsb, msb);
  rendererB.displayGrayBuffer();
  rendererB.cleanupGrayscaleWithFrameBuffer();
}

bool greyOverlaps() {
  return OVERLAP_GREY && panelBPresent && renderer.grayscaleCapabilities().asyncGray &&
         rendererB.grayscaleCapabilities().asyncGray;
}

void startGrayPlanes(const uint8_t* lsb, const uint8_t* msb) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  sendGrayPlanes(lsb, msb);
  if (greyOverlaps()) {
    rendererB.displayGrayBufferAsync();
  } else {
    rendererB.displayGrayBuffer();
  }
}

void finishPanelB() {
  visitState.claimed = true;
  if (panelBPresent) rendererB.cleanupGrayscaleWithFrameBuffer();  // waits, reseeds its baseline
}

static_assert(static_cast<int>(spread::Orientation::Portrait) == GfxRenderer::Portrait &&
                  static_cast<int>(spread::Orientation::LandscapeClockwise) == GfxRenderer::LandscapeClockwise &&
                  static_cast<int>(spread::Orientation::PortraitInverted) == GfxRenderer::PortraitInverted &&
                  static_cast<int>(spread::Orientation::LandscapeCounterClockwise) ==
                      GfxRenderer::LandscapeCounterClockwise,
              "spread::Orientation follows GfxRenderer::Orientation");
static_assert(static_cast<int>(spread::Orientation::Portrait) == CrossPointSettings::PORTRAIT &&
                  static_cast<int>(spread::Orientation::LandscapeClockwise) == CrossPointSettings::LANDSCAPE_CW &&
                  static_cast<int>(spread::Orientation::PortraitInverted) == CrossPointSettings::INVERTED &&
                  static_cast<int>(spread::Orientation::LandscapeCounterClockwise) == CrossPointSettings::LANDSCAPE_CCW,
              "spread::Orientation follows the orientation setting");

spread::Orientation orientationOf(const GfxRenderer& r) { return static_cast<spread::Orientation>(r.getOrientation()); }

bool spreadActive(const GfxRenderer& r) {
  return spread::spreadsShown(panelBPresent, orientationOf(r), SETTINGS.tallMode != 0);
}

bool spreadMirrored(const GfxRenderer& r) { return spreadActive(r) && spread::mirrored(orientationOf(r)); }

void copyFromPanelA() {
  visitState.claimed = true;
  settle();
  shownKey = "\x01";
  shownHints = NO_HINTS;
  uint8_t* const to = rendererB.getFrameBuffer();
  const uint8_t* const from = renderer.getFrameBuffer();
  if (!to || !from) return;
  memcpy(to, from, std::min(rendererB.getBufferSize(), renderer.getBufferSize()));
}

void keepPanelB() { visitState.claimed = true; }

void deferRender() {
  keepPanelB();
  hintsDeferred = true;
}

void showFrame(const uint8_t* frame, const uint32_t key) {
  visitState.claimed = true;
  if (!panelBPresent || !frame) return;
  // Hints drawn over it since (syncHints) need the picture put back.
  const std::string frameKey = "\x08" + std::to_string(key);
  if (frameKey == shownKey && shownHints == NO_HINTS) return;
  uint8_t* const to = rendererB.getFrameBuffer();
  if (!to) return;
  settle();
  shownKey = frameKey;
  shownHints = NO_HINTS;
  memcpy(to, frame, std::min(rendererB.getBufferSize(), renderer.getBufferSize()));
  rendererB.displayBufferAsync(HalDisplay::HALF_REFRESH);
  refreshPending = true;
}

void deepSleep() {
  if (!panelBPresent) return;
  settle();
  displayB.deepSleep();
}

namespace {
bool drawCover(const std::string& coverBmpPath, const int height, const Rect slot) {
  if (coverBmpPath.empty() || height <= 0) return false;
  HalFile file;
  if (!Storage.openFileForRead("DUAL", UITheme::getCoverThumbPath(coverBmpPath, height), file)) return false;
  Bitmap bitmap(file);
  return bitmap.parseHeaders() == BmpReaderError::Ok && BaseTheme::drawCoverThumbFill(rendererB, bitmap, slot);
}
}  // namespace

// dip-7cg.56: panel B's previews (Library, Browse files, Home) draw a 400 px
// thumb, which nothing else makes. It is made the first time the focus rests on
// a book (PreviewDelay.h), from the book's cover alone (no spine or TOC), and
// kept. A key contact stops it (dip-7cg.76.17), so the key that moves the focus
// on is not held up; the book's next visit makes it again.
namespace {
constexpr int PREVIEW_THUMB_H = 400;
preview_delay::Delay previewDelay;
}  // namespace

static bool previewThumbMissing(const RecentBook& book) {
  if (book.coverBmpPath.empty() || !FsHelpers::hasEpubExtension(book.path)) return false;
  const std::string thumb = UITheme::getCoverThumbPath(book.coverBmpPath, PREVIEW_THUMB_H);
  return !image_cache::bmpReady(thumb) && !image_cache::unavailable(thumb);
}

static void makePreviewThumb(const RecentBook& book) {
  const unsigned long start = millis();
  if (const auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint")) {
    const bool made = epub->generateThumbBmpFromSource(PREVIEW_THUMB_H, key_contact::closed);
    LOG_DBG("DUAL", "Preview thumb %d px for %s: %s in %lu ms", PREVIEW_THUMB_H, book.title.c_str(),
            made ? "made" : "failed", millis() - start);
  }
}

bool previewDue() { return previewDelay.takeDue(millis()); }

void showBookContext(const RecentBook* book, const int thumbHeight, const bool coversReady) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  const bool missing = book && previewThumbMissing(*book);
  if (!missing) previewDelay.clear();
  const bool make = missing && previewDelay.shouldMake(book->path, millis());
  const std::string key = book ? book->path + (coversReady ? "|covers" : "") : std::string();
  if (key == shownKey && !make) return;
  const unsigned long settleStart = millis();
  settle();
  const unsigned long settleMs = millis() - settleStart;
  shownKey = key;
  if (make) makePreviewThumb(*book);  // logs its own time
  const unsigned long drawStart = millis();
  bool progressKept = false;
  rendererB.clearScreen();
  if (book) {
    const int width = rendererB.getScreenWidth();
    const Rect slot{40, 60, width - 80, 460};
    if (!drawCover(book->coverBmpPath, PREVIEW_THUMB_H, slot) && !drawCover(book->coverBmpPath, thumbHeight, slot)) {
      BaseTheme::drawCoverPlaceholder(rendererB, Rect{(width - 240) / 2, 90, 240, 400});
    }
    const int textWidth = width - 60;
    int y = 570;
    rendererB.drawCenteredText(
        UI_12_FONT_ID, y,
        rendererB.truncatedText(UI_12_FONT_ID, book->title.c_str(), textWidth, EpdFontFamily::BOLD).c_str(), true,
        EpdFontFamily::BOLD);
    y += 40;
    if (!book->author.empty()) {
      rendererB.drawCenteredText(UI_10_FONT_ID, y,
                                 rendererB.truncatedText(UI_10_FONT_ID, book->author.c_str(), textWidth).c_str());
    }
    y += 44;
    const int progress =
        progressCache.get(book->path, [](const std::string& path) { return loadBookProgress(path); }, &progressKept);
    if (progress >= 0) {
      char text[16];
      snprintf(text, sizeof(text), "%d%%", progress);
      rendererB.drawCenteredText(UI_10_FONT_ID, y, text);
    }
  }
  drawHints();
  const char* progressSource = progressKept ? "kept" : "read";
  if (!book) progressSource = "none";
  LOG_DBG("DUAL", "Book card drawn in %lu ms (progress %s), after %lu ms waiting for panel B", millis() - drawStart,
          progressSource, settleMs);
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

namespace {
void drawSettingContext(const char* name, const std::string& value, const char* help, const std::string& keyExtra,
                        void (*extra)());
}  // namespace

void showSettingContext(const char* name, const std::string& value, const char* help) {
  drawSettingContext(name, value, help, std::string(), nullptr);
}

void showStatusBarContext(const char* name, const std::string& value, const char* help, const std::string& signature) {
  drawSettingContext(name, value, help, signature, [] {
    const auto sb = SETTINGS.statusBarSpec();
    char timeLeft[24];
    snprintf(timeLeft, sizeof(timeLeft), tr(STR_TIME_LEFT_MINUTES), 12);
    spread_status::Bar bar{spread_status::Side::Right,
                           9,
                           32,
                           false,
                           75,
                           75,
                           sb.showsTitle() ? tr(STR_EXAMPLE_CHAPTER) : std::string(),
                           0,
                           false,
                           SETTINGS.statusBarTimeLeft ? std::string(timeLeft) : std::string(),
                           false,
                           true,
                           SETTINGS.screenMargin};
    spread_status::draw(rendererB, bar);
  });
}

namespace {
void drawSettingContext(const char* name, const std::string& value, const char* help, const std::string& keyExtra,
                        void (*extra)()) {
  visitState.claimed = true;
  if (!panelBPresent || !name) return;
  const std::string key = std::string("\x02") + name + '\x1f' + value + '\x1f' + (help ? help : "") + '\x1f' + keyExtra;
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  // dip-7cg.52: a row with no value and no help leaves panel B blank rather
  // than repeating its own name.
  if (value.empty() && !help) {
    drawHints();
    rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
    refreshPending = true;
    return;
  }
  // dip-7cg.55.5: flush left on panel B's margins (28 px at the hinge, 48 px
  // at the outer edge), starting level with panel A's list.
  constexpr int LEFT = panel_b_layout::LEFT;
  const int textWidth = rendererB.getScreenWidth() - LEFT - panel_b_layout::RIGHT_MARGIN;
  int y = panel_b_layout::TOP;
  for (const auto& line : rendererB.wrappedText(UI_12_FONT_ID, name, textWidth, 2, EpdFontFamily::BOLD)) {
    rendererB.drawText(UI_12_FONT_ID, LEFT, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += panel_b_layout::HEADING_STEP;
  }
  if (!value.empty()) {
    rendererB.drawText(UI_10_FONT_ID, LEFT, y + 2,
                       rendererB.truncatedText(UI_10_FONT_ID, value.c_str(), textWidth).c_str());
    y += panel_b_layout::HEADING_STEP;
  }
  if (help) {
    y += panel_b_layout::HELP_GAP;
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, help, textWidth, 14)) {
      rendererB.drawText(UI_10_FONT_ID, LEFT, y, line.c_str());
      y += panel_b_layout::LINE_STEP;
    }
  }
  if (extra) extra();
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}
}  // namespace

void drawHomeRows(const int left, const int right, const int top, const char* const* rows, const int rowCount,
                  const int focus) {
  // The home's rows, as a Dyadell list: the focus bar 8 px before the label.
  constexpr int ROW_H = 44;
  int rowY = top;
  for (int i = 0; i < rowCount; ++i, rowY += ROW_H) {
    const bool focused = i == focus;
    const auto style = focused ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int textY = rowY + (ROW_H - rendererB.getLineHeight(UI_12_FONT_ID)) / 2;
    if (focused) rendererB.fillRect(left + 8, rowY + 4, 4, ROW_H - 8, true);
    rendererB.drawText(UI_12_FONT_ID, left + 20, textY, rows[i], true, style);
    const char* arrow = "\u203A";  // as every list's rows that open a screen
    rendererB.drawText(UI_12_FONT_ID, right - rendererB.getTextWidth(UI_12_FONT_ID, arrow), textY, arrow);
  }
}

void showOpenBook(const RecentBook& book, const int index, const int count, const std::string& chapter,
                  const char* const* rows, const int rowCount, const int focus, const bool coversReady,
                  const int progress) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  std::string key = std::string("\x05") + book.path + '\x1f' + std::to_string(index) + '\x1f' + std::to_string(count) +
                    '\x1f' + std::to_string(focus) + '\x1f' + chapter + (coversReady ? "|covers" : "");
  for (int i = 0; i < rowCount; ++i) key += std::string("\x1e") + rows[i];  // dip-q1f.23: the pet's row comes and goes
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  // Panel B's outer edge is its right: the side tabs sit there.
  const int left = 28;
  const int right = rendererB.getScreenWidth() - 48;
  const int width = right - left;
  char crumb[40];
  snprintf(crumb, sizeof(crumb), tr(STR_HOME_READING_N_OF), index + 1, count);
  const std::string caps = dyadellCaps(crumb);
  rendererB.drawText(DYADELL_LABEL_FONT_ID, left, 44, caps.c_str(), true, EpdFontFamily::REGULAR,
                     BidiUtils::BidiBaseDir::AUTO, 2);
  rendererB.drawText(DYADELL_TITLE_FONT_ID, left, 70,
                     rendererB.truncatedText(DYADELL_TITLE_FONT_ID, book.title.c_str(), width).c_str());
  rendererB.fillRect(left, 124, width, 1, true);

  // The cover at the left, its details beside it.
  constexpr int COVER_W = 150;
  constexpr int COVER_H = OPEN_BOOK_COVER_H;
  const Rect slot{left, 145, COVER_W, COVER_H};
  if (!drawCover(book.coverBmpPath, COVER_H, slot)) BaseTheme::drawCoverPlaceholder(rendererB, slot);
  const int textX = left + COVER_W + 20;
  const int textW = right - textX;
  int y = 150;
  if (!book.author.empty()) {
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, book.author.c_str(), textW, 2)) {
      rendererB.drawText(UI_10_FONT_ID, textX, y, line.c_str());
      y += 28;
    }
    y += 12;
  }
  if (!chapter.empty()) {
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, chapter.c_str(), textW, 3)) {
      rendererB.drawText(UI_10_FONT_ID, textX, y, line.c_str());
      y += 28;
    }
    y += 12;
  }
  if (progress >= 0) {
    char text[8];
    snprintf(text, sizeof(text), "%d%%", progress);
    rendererB.drawText(UI_10_FONT_ID, textX, y, text);
    y += 32;
    rendererB.drawRect(textX, y, textW, 12, 1, true);
    const int fill = (textW - 4) * std::min(progress, 100) / 100;
    if (fill > 0) rendererB.fillRect(textX + 2, y + 2, fill, 8, true);
  }

  drawHomeRows(left, right, 420, rows, rowCount, focus);
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showHomeRows(const char* title, const char* const* rows, const int rowCount, const int focus) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  std::string key = std::string("home-rows\x1f") + title + '\x1f' + std::to_string(focus);
  for (int i = 0; i < rowCount; ++i) key += std::string("\x1e") + rows[i];
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  const int left = 28;
  const int right = rendererB.getScreenWidth() - 48;
  rendererB.drawText(DYADELL_TITLE_FONT_ID, left, 70, title);
  rendererB.fillRect(left, 124, right - left, 1, true);
  drawHomeRows(left, right, 140, rows, rowCount, focus);
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

namespace {
// dip-q1f.23: each pet's words for its card.
struct PetWords {
  StrId name, kind, hours, move1, move1Text, move2, move2Text, flavour;
};
constexpr PetWords PET_WORDS[PET_CHARACTERS] = {
    {StrId::STR_PET_HOWARD, StrId::STR_PET_HOWARD_KIND, StrId::STR_PET_HOWARD_HOURS, StrId::STR_PET_HOWARD_MOVE1,
     StrId::STR_PET_HOWARD_MOVE1_TEXT, StrId::STR_PET_HOWARD_MOVE2, StrId::STR_PET_HOWARD_MOVE2_TEXT,
     StrId::STR_PET_HOWARD_FLAVOUR},
    {StrId::STR_PET_BERNARD, StrId::STR_PET_BERNARD_KIND, StrId::STR_PET_BERNARD_HOURS, StrId::STR_PET_BERNARD_MOVE1,
     StrId::STR_PET_BERNARD_MOVE1_TEXT, StrId::STR_PET_BERNARD_MOVE2, StrId::STR_PET_BERNARD_MOVE2_TEXT,
     StrId::STR_PET_BERNARD_FLAVOUR},
    {StrId::STR_PET_BENNY, StrId::STR_PET_BENNY_KIND, StrId::STR_PET_BENNY_HOURS, StrId::STR_PET_BENNY_MOVE1,
     StrId::STR_PET_BENNY_MOVE1_TEXT, StrId::STR_PET_BENNY_MOVE2, StrId::STR_PET_BENNY_MOVE2_TEXT,
     StrId::STR_PET_BENNY_FLAVOUR},
};
constexpr StrId MOOD_WORDS[] = {StrId::STR_PET_MOOD_MOPEY, StrId::STR_PET_MOOD_PECKISH, StrId::STR_PET_MOOD_CONTENT,
                                StrId::STR_PET_MOOD_DELIGHTED};

std::string hoursMinutes(const uint32_t seconds) {
  char text[24];
  snprintf(text, sizeof(text), tr(STR_PET_HOURS_MINUTES), static_cast<int>(seconds / 3600),
           static_cast<int>(seconds / 60 % 60));
  return text;
}

// What each move counts, as the card shows it beside the move (each move's
// text says what it counts).
void moveFigures(const int character, const pet_stats::Stats& s, std::string& first, std::string& second) {
  switch (character) {
    case PET_HOWARD:
      first = std::to_string(s.bestStreak);
      second = std::to_string(s.daysRead);
      break;
    case PET_BERNARD: {
      first = std::to_string(s.pets[character - 1].pages);
      const int hour = pet_stats::favouriteHour(s);
      char text[8];
      snprintf(text, sizeof(text), "%02d:00", hour);
      second = hour >= 0 ? text : "-";
      break;
    }
    default:
      first = std::to_string(s.pets[character - 1].pages);
      second = std::to_string(s.pages);
      break;
  }
}

// A sprite, `cell` pixels a cell: its halo white, so it stands out from the
// grey behind it as it does from a cover.
void drawPet(const int character, const int frame, const int x, const int y, const int cell) {
  const uint8_t* shape = pet_sprites::SPRITES[character - 1][frame];
  const uint8_t* ink = shape + PET_PLANE_BYTES;
  for (int row = 0; row < PET_ROWS; ++row) {
    for (int col = 0; col < PET_COLS; ++col) {
      const int byte = row * PET_ROW_BYTES + col / 8;
      const uint8_t bit = static_cast<uint8_t>(0x80 >> (col % 8));
      if (!(shape[byte] & bit)) continue;
      rendererB.fillRect(x + col * cell, y + row * cell, cell, cell, (ink[byte] & bit) != 0);
    }
  }
}

// The pose that shows its mood on the card.
int cardFrame(const int mood) {
  switch (mood) {
    case PET_MOOD_DELIGHTED:
      return PET_FRAME_READ;
    case PET_MOOD_PECKISH:
      return PET_FRAME_LOOK;
    case PET_MOOD_MOPEY:
      return PET_FRAME_SULK;
    default:
      return PET_FRAME_STAND;
  }
}

// Text and a figure on one line, the figure flush right.
void figureLine(const int font, const int left, const int right, const int y, const char* text,
                const std::string& figure, const EpdFontFamily::Style style) {
  rendererB.drawText(font, left, y, text, true, style);
  if (figure.empty()) return;
  const int w = rendererB.getTextWidth(font, figure.c_str(), EpdFontFamily::BOLD);
  rendererB.drawText(font, right - w, y, figure.c_str(), true, EpdFontFamily::BOLD);
}
}  // namespace

void showPetCard(const int character, const pet_stats::Stats* stats, const int32_t today, const int mood) {
  visitState.claimed = true;
  if (!panelBPresent || !pet_stats::isPet(character)) return;
  const pet_stats::Pet* pet = stats ? &stats->pets[character - 1] : nullptr;
  std::string key = "\x07" + std::to_string(character) + '\x1f' + std::to_string(today) + '\x1f' + std::to_string(mood);
  if (stats) {
    key += '\x1f' + std::to_string(pet->seconds) + '\x1f' + std::to_string(stats->seconds) + '\x1f' +
           std::to_string(stats->daysRead) + '\x1f' + std::to_string(stats->bestStreak);
  }
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();

  const PetWords& words = PET_WORDS[character - 1];
  // Flush with panel B's margins (28 px at the hinge, 48 px at the outer edge),
  // below SELECT's tab.
  constexpr int X0 = 28;
  constexpr int Y0 = 48;
  const int x1 = rendererB.getScreenWidth() - 48;
  constexpr int Y1 = 760;
  constexpr int PAD = 18;
  const int left = X0 + PAD;
  const int right = x1 - PAD;
  const int width = right - left;
  rendererB.drawRect(X0, Y0, x1 - X0, Y1 - Y0, 3, true);
  rendererB.drawRect(X0 + 7, Y0 + 7, x1 - X0 - 14, Y1 - Y0 - 14, 1, true);

  // Name and level.
  int y = Y0 + 20;
  rendererB.drawText(UI_12_FONT_ID, left, y, I18N.get(words.name), true, EpdFontFamily::BOLD);
  char level[16];
  snprintf(level, sizeof(level), tr(STR_PET_LEVEL), pet ? pet_stats::level(*pet) : 1);
  const int levelW = rendererB.getTextWidth(UI_12_FONT_ID, level, EpdFontFamily::BOLD);
  rendererB.drawText(UI_12_FONT_ID, right - levelW, y, level, true, EpdFontFamily::BOLD);
  y += 36;
  rendererB.drawText(UI_10_FONT_ID, left, y,
                     rendererB.truncatedText(UI_10_FONT_ID, I18N.get(words.kind), width).c_str());
  y += 36;

  // The portrait: the pet on its floor, on grey as it stands on a cover.
  constexpr int CELL = 10;
  constexpr int PORTRAIT_H = PET_ROWS * CELL + 24;
  rendererB.fillRectDither(left, y, width, PORTRAIT_H, LightGray);
  rendererB.drawRect(left, y, width, PORTRAIT_H, 2, true);
  const int floorY = y + PORTRAIT_H - 12;
  rendererB.fillRect(left, floorY, width, PORTRAIT_H - (floorY - y), true);  // the clock band
  drawPet(character, mood >= 0 ? cardFrame(mood) : PET_FRAME_STAND, left + (width - PET_COLS * CELL) / 2,
          floorY - PET_ROWS * CELL, CELL);
  y += PORTRAIT_H + 10;
  rendererB.drawText(SMALL_FONT_ID, left, y, tr(STR_PET_SIZE));
  y += 26;
  for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, I18N.get(words.hours), width, 2)) {
    rendererB.drawText(UI_10_FONT_ID, left, y, line.c_str());
    y += 30;
  }
  y += 8;

  // The moves, with what each has counted once it has been chosen.
  std::string figures[2];
  if (stats) moveFigures(character, *stats, figures[0], figures[1]);
  const StrId moves[2][2] = {{words.move1, words.move1Text}, {words.move2, words.move2Text}};
  for (int m = 0; m < 2; ++m) {
    rendererB.drawLine(left, y, right, y, 1, true);
    y += 10;
    figureLine(UI_10_FONT_ID, left, right, y, I18N.get(moves[m][0]), figures[m], EpdFontFamily::BOLD);
    y += 32;
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, I18N.get(moves[m][1]), width, 2)) {
      rendererB.drawText(UI_10_FONT_ID, left, y, line.c_str());
      y += 30;
    }
    y += 6;
  }
  rendererB.drawLine(left, y, right, y, 2, true);
  y += 14;

  if (pet && pet->adoptedDay != pet_stats::NO_DAY) {
    // Together, and how it feels.
    const int days = pet_stats::daysTogether(*pet, today);
    char together[40];
    if (days == 1) {
      snprintf(together, sizeof(together), "%s", tr(STR_PET_TOGETHER_DAY));
    } else {
      snprintf(together, sizeof(together), tr(STR_PET_TOGETHER_DAYS), days);
    }
    figureLine(UI_10_FONT_ID, left, right, y, together,
               mood >= 0 ? std::string(I18N.get(MOOD_WORDS[std::clamp(mood, 0, 3)])) : std::string(),
               EpdFontFamily::REGULAR);
    y += 32;
    figureLine(UI_10_FONT_ID, left, right, y, tr(STR_PET_READ_TOGETHER), hoursMinutes(pet->seconds),
               EpdFontFamily::REGULAR);
  } else {
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, I18N.get(words.flavour), width, 2)) {
      rendererB.drawText(UI_10_FONT_ID, left, y, line.c_str());
      y += 30;
    }
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

namespace {
StrId transferLabel(const transfer_status::Status status) {
  if (status.reconnecting) return StrId::STR_TRANSFER_RECONNECTING;
  switch (status.result) {
    case TransferResult::Waiting:
      return StrId::STR_TRANSFER_WAITING;
    case TransferResult::ClientSeen:
      return StrId::STR_TRANSFER_READY;
    case TransferResult::Uploaded:
      return StrId::STR_TRANSFER_UPLOADED;
    case TransferResult::Downloaded:
      return StrId::STR_TRANSFER_DOWNLOADED;
    case TransferResult::Failed:
      return StrId::STR_TRANSFER_FAILED;
  }
  return StrId::STR_TRANSFER_WAITING;
}
}  // namespace

void showTransferAddress(const std::string& address, const std::string& network, const std::string& alternative,
                         const char* instruction, const transfer_status::Status status) {
  visitState.claimed = true;
  if (!panelBPresent || address.empty()) return;
  const char* label = I18N.get(transferLabel(status));
  char idle[96] = {};
  if (status.minutes) {
    snprintf(idle, sizeof(idle), I18N.get(status.minutes <= 5 ? StrId::STR_TRANSFER_SOON : StrId::STR_TRANSFER_IDLE),
             static_cast<unsigned>(status.minutes));
  }
  const std::string key = std::string("\x0b") + address + '\x1f' + network + '\x1f' + alternative + '\x1f' +
                          (instruction ? instruction : "") + '\x1f' + label + '\x1f' + idle;
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  // The panel's margins, as a setting's help: 28 px at the hinge, 48 outside.
  constexpr int LEFT = panel_b_layout::LEFT;
  const int textWidth = rendererB.getScreenWidth() - LEFT - panel_b_layout::RIGHT_MARGIN;
  int y = panel_b_layout::TOP;
  for (const auto& line : rendererB.wrappedText(DYADELL_TITLE_FONT_ID, address.c_str(), textWidth, 2)) {
    rendererB.drawText(DYADELL_TITLE_FONT_ID, LEFT, y, line.c_str());
    y += rendererB.getLineHeight(DYADELL_TITLE_FONT_ID) + 4;
  }
  y += 14;
  if (!network.empty()) {
    rendererB.drawText(UI_10_FONT_ID, LEFT, y,
                       rendererB.truncatedText(UI_10_FONT_ID, network.c_str(), textWidth, EpdFontFamily::BOLD).c_str(),
                       true, EpdFontFamily::BOLD);
    y += panel_b_layout::HEADING_STEP;
  }
  if (!alternative.empty()) {
    rendererB.drawText(UI_10_FONT_ID, LEFT, y,
                       rendererB.truncatedText(UI_10_FONT_ID, alternative.c_str(), textWidth).c_str());
    y += panel_b_layout::HEADING_STEP;
  }
  y += panel_b_layout::HELP_GAP;
  rendererB.fillRect(LEFT, y, textWidth, 1, true);
  y += panel_b_layout::HELP_GAP;
  rendererB.drawText(UI_10_FONT_ID, LEFT, y,
                     rendererB.truncatedText(UI_10_FONT_ID, label, textWidth, EpdFontFamily::BOLD).c_str(), true,
                     EpdFontFamily::BOLD);
  y += panel_b_layout::HEADING_STEP;
  if (idle[0]) {
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, idle, textWidth, 2)) {
      rendererB.drawText(UI_10_FONT_ID, LEFT, y, line.c_str());
      y += panel_b_layout::LINE_STEP;
    }
  }
  if (instruction) {
    y += panel_b_layout::HELP_GAP;
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, instruction, textWidth, 6)) {
      rendererB.drawText(UI_10_FONT_ID, LEFT, y, line.c_str());
      y += panel_b_layout::LINE_STEP;
    }
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showQuickLight(const StrId focus, const bool on, const uint8_t brightness, const uint8_t warmth) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  char key[48];
  snprintf(key, sizeof(key), "light/%u/%d/%u/%u", static_cast<unsigned>(focus), on, static_cast<unsigned>(brightness),
           static_cast<unsigned>(warmth));
  if (shownKey == key) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  constexpr int left = panel_b_layout::LEFT;
  const int width = rendererB.getScreenWidth() - left - panel_b_layout::RIGHT_MARGIN;
  int y = panel_b_layout::TOP;
  for (const auto label : {StrId::STR_FRONTLIGHT, StrId::STR_BRIGHTNESS, StrId::STR_WARMTH}) {
    const auto style = label == focus ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int percent = label == StrId::STR_BRIGHTNESS ? brightness : warmth;
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", percent);
    const char* value =
        label == StrId::STR_FRONTLIGHT ? I18N.get(on ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF) : pct;
    const int valueX = left + width - rendererB.getTextWidth(UI_12_FONT_ID, value, style);
    if (label == focus) rendererB.fillRect(left - 12, y, 4, 30, true);
    rendererB.drawText(UI_12_FONT_ID, left, y,
                       rendererB.truncatedText(UI_12_FONT_ID, I18N.get(label), valueX - left - 12, style).c_str(), true,
                       style);
    rendererB.drawText(UI_12_FONT_ID, valueX, y, value, true, style);
    y += 44;
    if (label != StrId::STR_FRONTLIGHT) {
      rendererB.drawRect(left, y, width, 12, 1, true);
      const int fill = (width - 6) * std::min(percent, 100) / 100;
      if (fill > 0) rendererB.fillRect(left + 3, y + 3, fill, 6, true);
      y += 24;
    }
    y += 24;
  }
  const auto help = focus == StrId::STR_FRONTLIGHT ? StrId::STR_HELP_FRONTLIGHT : StrId::STR_HELP_QUICK_LEVEL;
  for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, I18N.get(help), width, 6)) {
    rendererB.drawText(UI_10_FONT_ID, left, y, line.c_str());
    y += panel_b_layout::LINE_STEP;
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showLevelContext(const char* name, const uint8_t percent, const char* help) {
  visitState.claimed = true;
  if (!panelBPresent || !name) return;
  const std::string key = std::string("\x04") + name + '\x1f' + std::to_string(percent);
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  // dip-7cg.55.5: flush left on panel B's margins, like a setting's help.
  constexpr int LEFT = panel_b_layout::LEFT;
  const int textWidth = rendererB.getScreenWidth() - LEFT - panel_b_layout::RIGHT_MARGIN;
  rendererB.drawText(UI_12_FONT_ID, LEFT, panel_b_layout::TOP, name, true, EpdFontFamily::BOLD);
  char pct[8];
  snprintf(pct, sizeof(pct), "%u%%", static_cast<unsigned>(percent));
  rendererB.drawText(UI_10_FONT_ID, LEFT, 177, pct);
  constexpr int BAR_H = 12;  // the token table's progress bar
  const int barX = LEFT;
  const int barW = textWidth;
  rendererB.drawRect(barX, 220, barW, BAR_H, 1, true);
  const int fill = (barW - 6) * std::min<int>(percent, 100) / 100;
  if (fill > 0) rendererB.fillRect(barX + 3, 223, fill, BAR_H - 6, true);
  if (help) {
    int y = 220 + BAR_H + 36;
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, help, textWidth, 6)) {
      rendererB.drawText(UI_10_FONT_ID, LEFT, y, line.c_str());
      y += panel_b_layout::LINE_STEP;
    }
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

namespace {
// About's credits, laid out as pages of placed lines: the CrossPoint credit
// on the first, the fonts and their licence from the second on.
struct CreditLine {
  int font;
  EpdFontFamily::Style style;
  std::string text;
  int y;
};

class CreditPages {
 public:
  CreditPages(const int width, const int top, const int bottom) : width(width), top(top), bottom(bottom) { newPage(); }

  void newPage() {
    pages.emplace_back();
    y = top;
  }

  void gap(const int px) {
    if (!pages.back().empty()) y += px;
  }

  // A heading moves to the next page unless `lines` of its text fit under it.
  void keepWithNext(const int advance, const int lines) {
    if (y + advance * (1 + lines) > bottom && !pages.back().empty()) newPage();
  }

  void text(const int font, const char* s, const int advance,
            const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
    for (auto& line : rendererB.wrappedText(font, s, width, 40, style)) {
      if (y + advance > bottom && !pages.back().empty()) newPage();
      pages.back().push_back({font, style, std::move(line), y});
      y += advance;
    }
  }

  std::vector<std::vector<CreditLine>> pages;

 private:
  int width, top, bottom, y = 0;
};

constexpr int CREDITS_LEFT = panel_b_layout::LEFT;

CreditPages layOutCredits() {
  const int small = rendererB.getLineHeight(SMALL_FONT_ID);
  CreditPages c(rendererB.getScreenWidth() - CREDITS_LEFT - panel_b_layout::RIGHT_MARGIN, dyadink_hints::TAB_H + 24,
                rendererB.getScreenHeight() - 20);
  c.text(UI_12_FONT_ID, credits::HEADING, 34, EpdFontFamily::BOLD);
  c.gap(8);
  c.text(UI_10_FONT_ID, credits::THANKS, 30);
  // The address and the notices in the small face: the reading face cuts the
  // address, and the notices are long.
  c.text(SMALL_FONT_ID, credits::SOURCE, small);
  c.gap(small);
  for (const char* line : credits::COPYRIGHTS) c.text(SMALL_FONT_ID, line, small);
  c.text(SMALL_FONT_ID, credits::LICENCE_NAME, small);
  for (const char* paragraph : credits::MIT_NOTICE) {
    c.gap(small / 2);
    c.text(SMALL_FONT_ID, paragraph, small);
  }

  c.newPage();
  c.text(UI_12_FONT_ID, "Fonts", 34, EpdFontFamily::BOLD);
  for (const auto& font : credits::FONTS) {
    c.gap(8);
    c.text(UI_10_FONT_ID, font.name, 30, EpdFontFamily::BOLD);
    c.text(SMALL_FONT_ID, font.use, small);
    c.text(SMALL_FONT_ID, font.copyright, small);
  }
  for (const auto& block : credits::OFL) {
    // Tighter than page 1: the licence runs over several pages, and these gaps
    // decide how many (dip-7cg.73).
    c.gap(block.heading ? small * 2 / 3 : small / 3);
    if (block.heading) c.keepWithNext(small, 2);
    c.text(SMALL_FONT_ID, block.text, small, block.heading ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  }
  return c;
}
}  // namespace

int creditPages() {
  static int count = 0;  // the text and faces are fixed, so laid out once
  if (count == 0 && panelBPresent) count = static_cast<int>(layOutCredits().pages.size());
  return std::max(count, 1);
}

int showCredits(int page) {
  visitState.claimed = true;
  if (!panelBPresent) return 1;
  // Laid out on each call: the pages are text only, and this skips the redraw
  // whenever the page and its hints are what panel B shows.
  const auto c = layOutCredits();
  const int count = static_cast<int>(c.pages.size());
  page = std::max(0, std::min(page, count - 1));
  const std::string key = "\x04" + std::to_string(page) + '\x1f' + hintsKey();
  if (key == shownKey) return count;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  for (const auto& line : c.pages[page]) {
    rendererB.drawText(line.font, CREDITS_LEFT, line.y, line.text.c_str(), true, line.style);
  }
  // The page number in the top row, clear of SELECT's tab at the outer corner.
  char number[16];
  snprintf(number, sizeof(number), "%d / %d", page + 1, count);
  rendererB.drawText(SMALL_FONT_ID, CREDITS_LEFT, 8, number);
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
  return count;
}

namespace {
// Title (up to three lines), author, chapter and a progress bar, centred on
// panel B's framebuffer. `chapter` may be empty, `percent` negative for unknown.
void drawBookDetails(const std::string& title, const std::string& author, const std::string& chapter,
                     const int percent) {
  const int width = rendererB.getScreenWidth();
  const int textWidth = width - 80;
  int y = 260;
  for (const auto& line : rendererB.wrappedText(UI_12_FONT_ID, title.c_str(), textWidth, 3, EpdFontFamily::BOLD)) {
    rendererB.drawCenteredText(UI_12_FONT_ID, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += 40;
  }
  y += 8;
  if (!author.empty()) {
    rendererB.drawCenteredText(UI_10_FONT_ID, y,
                               rendererB.truncatedText(UI_10_FONT_ID, author.c_str(), textWidth).c_str());
  }
  y += 70;
  if (!chapter.empty()) {
    rendererB.drawCenteredText(UI_10_FONT_ID, y,
                               rendererB.truncatedText(UI_10_FONT_ID, chapter.c_str(), textWidth).c_str());
    y += 44;
  }
  if (percent >= 0) {
    BaseTheme::drawProgressBar(rendererB, Rect{80, y, width - 160, 12}, static_cast<size_t>(percent), 100);
    y += 28;
    char text[16];
    snprintf(text, sizeof(text), "%d%%", percent);
    rendererB.drawCenteredText(UI_10_FONT_ID, y, text);
  }
}
}  // namespace

void showReadingContext(const std::string& title, const std::string& author, const std::string& chapter,
                        const int percent) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  settle();
  shownKey = "\x01";
  rendererB.clearScreen();
  drawBookDetails(title, author, chapter, percent);
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showBookCard(const GfxRenderer::Orientation orientation, const std::string& coverBmpPath, const std::string& title,
                  const std::string& author, const std::string& chapter) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  constexpr int COVER_H = OPEN_BOOK_COVER_H;
  // Whether the cover's thumb is there yet: the card redraws once it is made.
  const bool hasThumb =
      !coverBmpPath.empty() && Storage.exists(UITheme::getCoverThumbPath(coverBmpPath, COVER_H).c_str());
  const std::string key =
      "\x02" + std::to_string(orientation) + (hasThumb ? "c\n" : "\n") + coverBmpPath + '\n' + title + '\n' + chapter;
  if (key == shownKey) return;
  settle();
  shownKey = key;
  shownHints = NO_HINTS;  // the reader's keys are on panel A's side
  const auto previous = rendererB.getOrientation();
  rendererB.setOrientation(orientation);
  rendererB.clearScreen();
  // The cover at the left, the words beside it, both centred top to bottom.
  constexpr int SIDE = 56;
  constexpr int GAP = 40;
  constexpr int COVER_W = 150;
  const int width = rendererB.getScreenWidth();
  const int height = rendererB.getScreenHeight();
  const Rect slot{SIDE, (height - COVER_H) / 2, COVER_W, COVER_H};
  if (!drawCover(coverBmpPath, COVER_H, slot)) BaseTheme::drawCoverPlaceholder(rendererB, slot);
  const int x = SIDE + COVER_W + GAP;
  const int textWidth = width - x - SIDE;
  const auto titleLines = rendererB.wrappedText(UI_12_FONT_ID, title.c_str(), textWidth, 3, EpdFontFamily::BOLD);
  constexpr int TITLE_STEP = 40;
  constexpr int AUTHOR_STEP = 36;
  constexpr int CHAPTER_GAP = 40;
  const int blockH = static_cast<int>(titleLines.size()) * TITLE_STEP + (author.empty() ? 0 : AUTHOR_STEP) +
                     (chapter.empty() ? 0 : CHAPTER_GAP + rendererB.getLineHeight(UI_10_FONT_ID));
  int y = std::max(SIDE, (height - blockH) / 2);
  for (const auto& line : titleLines) {
    rendererB.drawText(UI_12_FONT_ID, x, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += TITLE_STEP;
  }
  if (!author.empty()) {
    rendererB.drawText(UI_10_FONT_ID, x, y, rendererB.truncatedText(UI_10_FONT_ID, author.c_str(), textWidth).c_str());
    y += AUTHOR_STEP;
  }
  if (!chapter.empty()) {
    y += CHAPTER_GAP;
    rendererB.drawText(UI_10_FONT_ID, x, y, rendererB.truncatedText(UI_10_FONT_ID, chapter.c_str(), textWidth).c_str());
  }
  rendererB.setOrientation(previous);
  // A card shown seldom: a clean image over the page it replaces.
  rendererB.displayBufferAsync(HalDisplay::HALF_REFRESH);
  refreshPending = true;
}

void showNote(const std::string& heading, const std::string& position, const std::string& text) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  settle();
  shownKey = "\x01";
  rendererB.clearScreen();
  const int width = rendererB.getScreenWidth();
  const int height = rendererB.getScreenHeight();
  constexpr int SIDE = 44;  // clear of the side button hints
  const int textWidth = width - 2 * SIDE;
  int y = dyadink_hints::TAB_H + 40;
  // The position sits at the right of the heading's row; the heading gets the rest.
  int positionWidth = 0;
  if (!position.empty()) {
    positionWidth = rendererB.getTextWidth(UI_10_FONT_ID, position.c_str());
    rendererB.drawText(UI_10_FONT_ID, width - SIDE - positionWidth, y + 4, position.c_str());
  }
  const int headingWidth = textWidth - (positionWidth > 0 ? positionWidth + 16 : 0);
  rendererB.drawText(UI_12_FONT_ID, SIDE, y,
                     rendererB.truncatedText(UI_12_FONT_ID, heading.c_str(), headingWidth, EpdFontFamily::BOLD).c_str(),
                     true, EpdFontFamily::BOLD);
  y += 56;
  const int lineHeight = rendererB.getLineHeight(UI_10_FONT_ID);
  // MENU, on panel A, goes back; panel A keeps its page, so the way back is
  // said here, at the foot of the note.
  const int footY = height - 40 - lineHeight;
  rendererB.drawText(UI_10_FONT_ID, SIDE, footY,
                     rendererB.truncatedText(UI_10_FONT_ID, tr(STR_NOTE_CLOSE_HINT), textWidth).c_str());
  const int maxLines = (footY - 16 - y) / lineHeight;
  const std::string body = text.empty() ? std::string(tr(STR_NOTE_NOT_FOUND)) : text;
  // Lay the note out first ("" is a half-line gap between paragraphs), so a
  // note that runs past the panel ends in an ellipsis wherever it is cut.
  std::vector<std::string> lines;
  int used = 0;  // in half lines
  bool cut = false;
  for (size_t pos = 0; pos <= body.size() && !cut;) {
    size_t end = body.find('\n', pos);
    if (end == std::string::npos) end = body.size();
    const std::string paragraph = body.substr(pos, end - pos);
    pos = end + 1;
    if (paragraph.empty()) {
      if (!lines.empty() && !lines.back().empty()) {
        lines.emplace_back();
        used += 1;
      }
      continue;
    }
    const int room = (2 * maxLines - used) / 2;
    if (room <= 0) {
      cut = true;
      break;
    }
    // One extra line tells whether the paragraph runs past the panel.
    auto wrapped = rendererB.wrappedText(UI_10_FONT_ID, paragraph.c_str(), textWidth, room + 1);
    if (static_cast<int>(wrapped.size()) > room) {
      wrapped.resize(room);
      cut = true;
    }
    for (auto& line : wrapped) lines.push_back(std::move(line));
    used += 2 * static_cast<int>(wrapped.size());
  }
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  if (cut && !lines.empty()) {
    lines.back() = rendererB.truncatedText(UI_10_FONT_ID, (lines.back() + " \xE2\x80\xA6").c_str(), textWidth);
  }
  for (const auto& line : lines) {
    if (line.empty()) {
      y += lineHeight / 2;
      continue;
    }
    rendererB.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
    y += lineHeight;
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showPassage(const char* chapter, const char* position, const char* text, const size_t matchStart,
                 const size_t matchLength) {
  visitState.claimed = true;
  if (!panelBPresent || !chapter || !position || !text) return;
  const std::string body(text);
  const std::string key = std::string("\x07") + chapter + '\x1f' + position + '\x1f' + body + '\x1f' +
                          std::to_string(matchStart) + '\x1f' + std::to_string(matchLength);
  if (key == shownKey) return;
  settle();
  shownKey = key;
  rendererB.clearScreen();
  // As a setting's context: flush left, level with panel A's list.
  constexpr int LEFT = panel_b_layout::LEFT;
  const int right = rendererB.getScreenWidth() - panel_b_layout::RIGHT_MARGIN;
  int y = panel_b_layout::TOP;
  for (const auto& line : rendererB.wrappedText(UI_12_FONT_ID, chapter, right - LEFT, 2, EpdFontFamily::BOLD)) {
    rendererB.drawText(UI_12_FONT_ID, LEFT, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += panel_b_layout::HEADING_STEP;
  }
  rendererB.drawText(UI_10_FONT_ID, LEFT, y + 2, position);
  y += 52;
  // The passage, word by word, so the phrase's words can be bold.
  constexpr int LINE = 36;
  const int bottom = rendererB.getScreenHeight() - 70;
  const int space = rendererB.getSpaceWidth(UI_12_FONT_ID);
  const size_t matchEnd = matchStart + matchLength;
  int x = LEFT;
  for (size_t pos = 0; pos < body.size() && y + LINE <= bottom;) {
    size_t end = body.find(' ', pos);
    if (end == std::string::npos) end = body.size();
    // A word wider than the column (text with no spaces: Chinese, Japanese,
    // Thai) is cut to what fits, at a codepoint.
    while (pos < end && y + LINE <= bottom) {
      const auto style = pos < matchEnd && end > matchStart ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      size_t take = end;
      int width = rendererB.getTextWidth(UI_12_FONT_ID, body.substr(pos, take - pos).c_str(), style);
      if (x > LEFT && x + width > right) {
        x = LEFT;
        y += LINE;
        continue;
      }
      while (width > right - LEFT && take > pos + 1) {
        do {
          take--;
        } while (take > pos + 1 && (static_cast<unsigned char>(body[take]) & 0xC0) == 0x80);
        width = rendererB.getTextWidth(UI_12_FONT_ID, body.substr(pos, take - pos).c_str(), style);
      }
      rendererB.drawText(UI_12_FONT_ID, x, y, body.substr(pos, take - pos).c_str(), true, style);
      x += width + space;
      pos = take;
    }
    pos = end + 1;
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void showSelection(const std::string& text, const bool fits) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  settle();  // the last step's refresh, started a frame ago, is done by now
  shownKey = "\x01";
  rendererB.clearScreen();
  const int width = rendererB.getScreenWidth();
  const int height = rendererB.getScreenHeight();
  constexpr int SIDE = 44;  // clear of the side button hints
  const int textWidth = width - 2 * SIDE;
  const int lineHeight = rendererB.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = rendererB.getLineHeight(UI_10_FONT_ID);
  const auto help = rendererB.wrappedText(UI_10_FONT_ID, tr(STR_SELECTION_KEYS_HINT), textWidth, 3);
  const int footY = height - 40 - smallHeight * static_cast<int>(help.size());
  int y = dyadink_hints::TAB_H + 40;
  // The text, then a gap and the word count line, above the help.
  constexpr int COUNT_GAP = 12;
  const int room = std::max(0, (footY - 24 - COUNT_GAP - 2 * smallHeight - y) / lineHeight);
  const int space = rendererB.getSpaceWidth(UI_12_FONT_ID);
  const auto lines = highlight_preview::wrap(text, textWidth, space, [](const std::string_view run) {
    return rendererB.getTextWidth(UI_12_FONT_ID, std::string(run).c_str());
  });
  const auto window = highlight_preview::fitLines(lines.size(), static_cast<size_t>(room));
  const auto drawLine = [&y, lineHeight](const std::string_view line) {
    rendererB.drawText(UI_12_FONT_ID, SIDE, y, std::string(line).c_str());
    y += lineHeight;
  };
  for (size_t i = 0; i < window.head; ++i) drawLine(lines[i]);
  if (window.gap) drawLine("\xE2\x80\xA6");
  for (size_t i = lines.size() - window.tail; i < lines.size(); ++i) drawLine(lines[i]);
  y += COUNT_GAP;
  if (fits) {
    const int words = highlight_preview::countWords(text);
    char count[32];
    if (words == 1) {
      snprintf(count, sizeof(count), "%s", tr(STR_SELECTION_ONE_WORD));
    } else {
      snprintf(count, sizeof(count), tr(STR_SELECTION_WORDS), words);
    }
    rendererB.drawText(UI_10_FONT_ID, SIDE, y, count);
  } else {
    for (const auto& line : rendererB.wrappedText(UI_10_FONT_ID, tr(STR_CLIPPING_TOO_LONG), textWidth, 2)) {
      rendererB.drawText(UI_10_FONT_ID, SIDE, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += smallHeight;
    }
  }
  int helpY = footY;
  for (const auto& line : help) {
    rendererB.drawText(UI_10_FONT_ID, SIDE, helpY, line.c_str());
    helpY += smallHeight;
  }
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

namespace {
void drawAndRefresh(const GfxRenderer::Orientation orientation, void (*draw)(GfxRenderer& r, const void* context),
                    const void* context) {
  settle();
  shownKey = "\x01";
  shownHints = NO_HINTS;
  const auto previous = rendererB.getOrientation();
  rendererB.setOrientation(orientation);
  rendererB.clearScreen();
  draw(rendererB, context);
  rendererB.setOrientation(previous);
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}
}  // namespace

void showDrawn(const GfxRenderer::Orientation orientation, void (*draw)(GfxRenderer& r, const void* context),
               const void* context) {
  visitState.claimed = true;
  if (!panelBPresent || !draw) return;
  drawAndRefresh(orientation, draw, context);
}

void showDrawnHoldingHints(const GfxRenderer::Orientation orientation,
                           void (*draw)(GfxRenderer& r, const void* context), const void* context) {
  if (!panelBPresent || !draw) return;
  panel_b_visit::hold(hintsHold, renderVisit);
  drawAndRefresh(orientation, draw, context);
  // Drawn after the screen's last render, it still belongs to that screen:
  // the next one clears panel B unless it draws there itself.
  panel_b_visit::settled(visitState, displayB.refreshCount());
}

void holdPanelB() {
  visitState.claimed = true;
  panel_b_visit::hold(hintsHold, renderVisit);
}

bool presentOnPanelB() {
  visitState.claimed = true;
  uint8_t* const to = rendererB.getFrameBuffer();
  const uint8_t* const from = renderer.getFrameBuffer();
  if (!panelBPresent || !to || !from) return false;
  settle();
  shownKey = "\x01";
  memcpy(to, from, std::min(rendererB.getBufferSize(), renderer.getBufferSize()));
  // MENU's tab was drawn for panel A's key, at panel A's outer corner.
  if (SETTINGS.buttonHints) rendererB.fillRect(0, 0, dyadink_hints::TAB_W, dyadink_hints::TAB_H, false);
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
  panel_b_visit::frameShown(frameOnB, renderVisit);
  return true;
}

bool showDrawnOnPanelA(void (*draw)(GfxRenderer& r, const void* context), const void* context) {
  // The next render copies the frame back from panel B's buffer: only while
  // panel B holds this visit's frame.
  if (!panelBPresent || !draw || !panel_b_visit::holdsFrame(frameOnB, renderVisit)) return false;
  // A last entry still refreshing reads this buffer: wait it out first.
  if (entryOnA.inBuffer) renderer.cleanupGrayscaleWithFrameBuffer();
  renderer.clearScreen();
  draw(renderer, context);
  renderer.displayBufferAsync(HalDisplay::FAST_REFRESH);
  panel_b_visit::entryDrawn(entryOnA);
  return true;
}

bool refreshing(const uint8_t panel) {
  if (panel == PANEL_B) return panelBPresent && displayB.refreshBusy();
  return display.refreshBusy();
}

bool refreshBlocks(const uint8_t panel) { return (panel == PANEL_B ? displayB : display).isInverted(); }

void showSleepScreen(const std::string& bookPath) {
  visitState.claimed = true;
  if (!panelBPresent) return;
  settle();
  displayB.setInverted(false);  // sleep screens are in normal polarity, as panel A's (SleepActivity)
  shownKey = "\x01";
  shownHints = NO_HINTS;
  rendererB.clearScreen();
  const RecentBook* book = nullptr;
  for (const auto& entry : RECENT_BOOKS.getBooks()) {
    if (!bookPath.empty() && entry.path == bookPath) {
      book = &entry;
      break;
    }
  }
  if (book) {
    const int width = rendererB.getScreenWidth();
    drawBookDetails(book->title, book->author, std::string(), loadBookProgress(book->path));
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int batteryX = (width - metrics.batteryWidth) / 2 - 20;
    UITheme::getInstance().getTheme().drawBatteryLeft(
        rendererB, Rect{batteryX, rendererB.getScreenHeight() - 70, metrics.batteryWidth, metrics.batteryHeight});
  }
  rendererB.displayBufferAsync(HalDisplay::FULL_REFRESH);
  refreshPending = true;
}

void showSplash() {
  visitState.claimed = true;
  shownKey = "\x01";
  shownHints = NO_HINTS;
  renderer.clearScreen();
  dyad_logo::drawSplashMark(renderer);
  if (panelBPresent) {
    rendererB.clearScreen();
    dyad_logo::drawSplashWordmark(rendererB);
  }
  // dip-7cg.76.14: both waveforms run while setup goes on. Panel B settles on
  // its next draw; panel A's frame must not change before settleSplash().
  const unsigned long start = millis();
  startBoth(HalDisplay::FULL_REFRESH);
  refreshPending = panelBPresent;
  splashPending = true;
  LOG_INF("DUAL", "Both panels started in %lu ms", millis() - start);
}

void settleSplash() {
  if (!splashPending) return;
  splashPending = false;
  renderer.cleanupGrayscaleWithFrameBuffer();  // waits for A, reseeds its baseline
  settle();
}

void beginRender(const uint32_t visit) {
  renderVisit = visit;
  progressCache.startVisit(visit);
  panel_b_visit::startVisit(hintsHold, visit);
  // dip-gya: panel A shows the entry drawn in its buffer; the screen draws its
  // next frame in that buffer, so the frame comes back from panel B's.
  if (panel_b_visit::takeFrameBack(entryOnA)) {
    renderer.cleanupGrayscaleWithFrameBuffer();  // waits for A, reseeds its baseline
    uint8_t* const to = renderer.getFrameBuffer();
    const uint8_t* const from = rendererB.getFrameBuffer();
    if (to && from) memcpy(to, from, std::min(rendererB.getBufferSize(), renderer.getBufferSize()));
  }
  // dip-7cg.77: night mode is both panels'. ActivityManager has just set panel
  // A's polarity for this render; panel B follows, and redraws what it shows.
  if (panelBPresent && displayB.isInverted() != display.isInverted()) {
    settle();
    displayB.setInverted(display.isInverted());
    shownKey = "\x01";
    shownHints = NO_HINTS;
    polarityChangedAt = displayB.refreshCount();
    polarityChanged = true;
  }
}

// Counts what drew on panel B since the previous render ended, so a context
// drawn just before a screen opens (the reader's, for its menu) is kept.
void showBlank() {
  if (!panelBPresent || shownKey == BLANK) return;
  settle();
  shownKey = BLANK;
  rendererB.clearScreen();
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
}

void endRender() {
  if (panel_b_visit::endRender(visitState, renderVisit, displayB.refreshCount())) showBlank();
  // dip-7cg.77: a render that left panel B alone (a staggered turn, the
  // reader's toolbar) still has to show its page in the new polarity.
  if (polarityChanged && !hintsDeferred) {
    polarityChanged = false;
    if (displayB.refreshCount() == polarityChangedAt) {
      settle();
      rendererB.displayBuffer(HalDisplay::HALF_REFRESH);
    }
  }
  panel_b_visit::settled(visitState, displayB.refreshCount());
}

void beginHints() {
  hintsDeferred = false;
  hintSelect.clear();
  hintPrev.clear();
  hintNext.clear();
}

void setHints(const char* select, const char* prev, const char* next) {
  hintSelect = select ? select : "";
  hintPrev = prev ? prev : "";
  hintNext = next ? next : "";
}

void syncHints() {
  if (!panelBPresent || hintsDeferred || hintsHold.held || hintsKey() == shownHints) return;
  settle();
  drawHints();
  rendererB.displayBufferAsync(HalDisplay::FAST_REFRESH);
  refreshPending = true;
  panel_b_visit::settled(visitState, displayB.refreshCount());
}

}  // namespace dual_panel

#endif
