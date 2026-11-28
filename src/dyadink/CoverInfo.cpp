#include "CoverInfo.h"

#if FREEINK_DEVICE_DYADINK

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_attr.h>
#include <esp_random.h>
#include <esp_system.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <vector>

#include "ChargingPage.h"
#include "Colophon.h"
#include "CoverClock.h"
#include "CoverHighlight.h"
#include "CoverPage.h"
#include "CoverWord.h"
#include "CrossPointState.h"
#include "DyadLogo.h"
#include "FinishForecast.h"
#include "IfFound.h"
#include "JacketType.h"
#include "LastLine.h"
#include "PaceStore.h"
#include "ReadingLogKept.h"
#include "RecentBooksStore.h"
#include "activities/RenderLock.h"
#include "clock_band.h"
#include "fontIds.h"
#include "pet.h"
#include "util/BookProgress.h"
#include "vocabulary/VocabularyStore.h"

extern GfxRenderer renderer;

namespace cover_info {
namespace {
constexpr int MARGIN = 24;
constexpr int TEXT_WIDTH = cover_frame::WIDTH - 2 * MARGIN;
constexpr int TEXT_BOTTOM = CLOCK_BAND_FIRST_ROW;  // the band covers the rest
constexpr int BAR_HEIGHT = 14;

// Each line centred across the page, which is narrower than the renderer's screen.
int drawLines(const int fontId, const std::string& text, const int maxLines, const EpdFontFamily::Style style, int y) {
  const int lineHeight = renderer.getLineHeight(fontId);
  for (const auto& line : renderer.wrappedText(fontId, text.c_str(), TEXT_WIDTH, maxLines, style)) {
    const int width = renderer.getTextWidth(fontId, line.c_str(), style);
    renderer.drawText(fontId, (cover_frame::WIDTH - width) / 2, y, line.c_str(), true, style);
    y += lineHeight;
  }
  return y;
}

// dip-q1f.23: the bar for the cover pet to stand on: drawn (drawnBar), then
// kept through deep sleep once its frame is written (lastBar). RTC memory is
// noise after a power-on until this boot writes it.
constexpr uint32_t BAR_MAGIC = 0x42415231;  // "BAR1"
RTC_NOINIT_ATTR uint32_t barMagic;
RTC_NOINIT_ATTR Bar lastBar;
bool barWrittenThisBoot = false;
bool barDrawn = false;
Bar drawnBar{};

// dip-q1f.37: the finish forecast's rows on the last Book info page, and the
// days its words hold, kept through deep sleep as the bar is.
constexpr uint32_t FORECAST_MAGIC = 0x46435354;  // "FCST"
constexpr int FORECAST_GAP = 4;                  // between the percentage and the forecast
struct ForecastRows {
  int32_t drawnDay;
  int32_t holdsUntil;
  int16_t firstRow;
  int16_t rows;
};
RTC_NOINIT_ATTR uint32_t forecastMagic;
RTC_NOINIT_ATTR ForecastRows lastForecast;
bool forecastWrittenThisBoot = false;
bool forecastDrawn = false;
ForecastRows drawnForecast{};

// `forecast`, when not empty, goes under the percentage, with the bar and the
// percentage moved up a line for it: only when the title and author leave the
// room above the bar that the cover pet stands in.
void drawPage(const std::string& title, const std::string& author, const int percent, const char* forecast) {
  barDrawn = false;
  forecastDrawn = false;
  renderer.clearScreen();  // the strip only
  int y = drawLines(NOTOSANS_18_FONT_ID, title, 5, EpdFontFamily::BOLD, 48);
  if (!author.empty()) y = drawLines(NOTOSANS_14_FONT_ID, author, 2, EpdFontFamily::REGULAR, y + 16);
  if (percent < 0) return;
  const int percentHeight = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  // The smaller face: "Done by 30 September" is wider than the page in the percentage's.
  const int forecastLine = renderer.getLineHeight(NOTOSANS_12_FONT_ID);
  const int barWithForecast = TEXT_BOTTOM - 32 - percentHeight - 10 - BAR_HEIGHT - FORECAST_GAP - forecastLine;
  const bool forecastFits = forecast[0] != '\0' && y + PET_HEIGHT + FORECAST_GAP <= barWithForecast;
  const int forecastHeight = forecastFits ? FORECAST_GAP + forecastLine : 0;
  const int barY = TEXT_BOTTOM - 32 - percentHeight - 10 - BAR_HEIGHT - forecastHeight;
  renderer.drawRect(MARGIN, barY, TEXT_WIDTH, BAR_HEIGHT, 2, true);
  const int fill = (TEXT_WIDTH - 8) * std::min(percent, 100) / 100;
  if (fill > 0) renderer.fillRect(MARGIN + 4, barY + 4, fill, BAR_HEIGHT - 8, true);
  drawnBar = Bar{barY, MARGIN, MARGIN + 4 + fill};
  barDrawn = true;
  const std::string label = std::to_string(std::min(percent, 100)) + "%";
  const int width = renderer.getTextWidth(NOTOSANS_14_FONT_ID, label.c_str());
  const int labelY = barY + BAR_HEIGHT + 10;
  renderer.drawText(NOTOSANS_14_FONT_ID, (cover_frame::WIDTH - width) / 2, labelY, label.c_str());
  if (forecastHeight == 0) return;
  const int forecastY = labelY + percentHeight + FORECAST_GAP;
  drawLines(NOTOSANS_12_FONT_ID, forecast, 1, EpdFontFamily::REGULAR, forecastY);
  // Its rows and two either side, short of the percentage above and the band below.
  drawnForecast.firstRow = static_cast<int16_t>(forecastY - FORECAST_GAP / 2);
  drawnForecast.rows = static_cast<int16_t>(forecastLine + FORECAST_GAP);
  forecastDrawn = true;
}

// The words for `line`, into `out`; empty for none. Each a whole sentence, so
// a language can word and order it as it needs.
void forecastText(const finish_forecast::Line& line, char* out, const size_t size) {
  static constexpr StrId BY_WEEKDAY[7] = {StrId::STR_FORECAST_BY_SUNDAY,   StrId::STR_FORECAST_BY_MONDAY,
                                          StrId::STR_FORECAST_BY_TUESDAY,  StrId::STR_FORECAST_BY_WEDNESDAY,
                                          StrId::STR_FORECAST_BY_THURSDAY, StrId::STR_FORECAST_BY_FRIDAY,
                                          StrId::STR_FORECAST_BY_SATURDAY};
  static constexpr StrId BY_MONTH[12] = {
      StrId::STR_FORECAST_BY_JANUARY, StrId::STR_FORECAST_BY_FEBRUARY, StrId::STR_FORECAST_BY_MARCH,
      StrId::STR_FORECAST_BY_APRIL,   StrId::STR_FORECAST_BY_MAY,      StrId::STR_FORECAST_BY_JUNE,
      StrId::STR_FORECAST_BY_JULY,    StrId::STR_FORECAST_BY_AUGUST,   StrId::STR_FORECAST_BY_SEPTEMBER,
      StrId::STR_FORECAST_BY_OCTOBER, StrId::STR_FORECAST_BY_NOVEMBER, StrId::STR_FORECAST_BY_DECEMBER};
  out[0] = '\0';
  using finish_forecast::Wording;
  switch (line.wording) {
    case Wording::NONE:
      return;
    case Wording::TODAY:
      snprintf(out, size, "%s", tr(STR_FORECAST_TODAY));
      return;
    case Wording::TOMORROW:
      snprintf(out, size, "%s", tr(STR_FORECAST_TOMORROW));
      return;
    case Wording::WEEKDAY:
      if (line.weekday < 0 || line.weekday > 6) return;
      snprintf(out, size, "%s", I18N.get(BY_WEEKDAY[line.weekday]));
      return;
    case Wording::DATE:
      if (line.month < 1 || line.month > 12) return;
      snprintf(out, size, I18N.get(BY_MONTH[line.month - 1]), line.day);
      return;
  }
}

// The forecast for the open book, from its saved place, the saved pace and
// the reading week; none with no clock or no estimate of the pages left.
finish_forecast::Line forecastFor(const BookProgressPlace& place, const int32_t today) {
  if (today == reading_log::NO_DAY) return {};
  const int64_t pages =
      finish_forecast::pagesLeft(place.page, place.chapterPages, place.chapterBytes, place.bytesAfterChapter);
  if (pages < 0) return {};
  return finish_forecast::forecast(pages, pace_store::load(), pace_store::loadWeek(), today);
}
}  // namespace

namespace {
const RecentBook* openBook() {
  const std::string& bookPath = APP_STATE.openEpubPath;
  if (bookPath.empty()) return nullptr;
  for (const auto& entry : RECENT_BOOKS.getBooks()) {
    if (entry.path == bookPath) return entry.title.empty() ? nullptr : &entry;
  }
  return nullptr;
}

// Draws a page with `draw` into the frame file at `path`. `draw` runs once,
// before any row is taken. `ownRow(y, row)` fills the rows it returns true for
// itself, in place of the drawn page's.
struct NoOwnRows {
  bool operator()(int, uint8_t*) const { return false; }
};
template <typename Draw, typename OwnRow = NoOwnRows>
bool writeFrame(Draw draw, std::string& outPath, const char* path = FRAME_PATH, OwnRow ownRow = OwnRow{}) {
  // dip-q1f.37: any page in this file, not only Book info's: a highlight or
  // last line written here must never have the old forecast's rows hidden,
  // even with the settings changed off the device since (the card in a PC).
  if (strcmp(path, FRAME_PATH) == 0) {
    forecastMagic = 0;  // until a Book info page with a forecast is written
    forecastWrittenThisBoot = true;
  }
  const int rowBytes = renderer.getDisplayWidthBytes();
  if (renderer.getDisplayHeight() < cover_page::STRIP_ROWS || renderer.getDisplayWidth() < cover_frame::HEIGHT) {
    return false;
  }
  std::unique_ptr<uint8_t[]> strip(new (std::nothrow) uint8_t[static_cast<size_t>(cover_page::STRIP_ROWS) * rowBytes]);
  if (!strip) return false;
  {
    RenderLock lock;
    // Leaving a grey pass would cancel it (setRenderMode); there is none
    // between renders, so this only guards against drawing a grey plane.
    if (renderer.getRenderMode() != GfxRenderer::BW) return false;
    // Drawn into the strip alone: panel A's framebuffer, orientation and clip
    // are as they were afterwards.
    const auto orientation = renderer.getOrientation();
    const auto clip = renderer.getClipRect();
    renderer.setOrientation(GfxRenderer::Portrait);
    renderer.setClipRect(0, 0, cover_frame::WIDTH, cover_frame::HEIGHT);
    renderer.beginStripTarget(strip.get(), cover_page::stripFirstRow(renderer.getDisplayHeight()),
                              cover_page::STRIP_ROWS);
    draw();
    renderer.endStripTarget();
    renderer.setClipRect(clip[0], clip[1], clip[2], clip[3]);
    renderer.setOrientation(orientation);
  }

  // Written beside the frame and renamed over it, as cover_art does.
  const std::string partPath = std::string(path) + ".part";
  bool ok = false;
  {
    HalFile out;
    if (!Storage.openFileForWrite("COV", partPath, out)) return false;
    uint8_t row[cover_frame::ROW_BYTES];
    ok = true;
    for (int y = 0; y < cover_frame::HEIGHT && ok; ++y) {
      if (!ownRow(y, row)) cover_page::rowFromStrip(strip.get(), rowBytes, y, row);
      ok = out.write(row, sizeof(row)) == sizeof(row);
    }
    ok = out.close() && ok;  // dip-7cg.61: a failed close must not replace the frame
  }
  if (ok) {
    Storage.remove(path);
    ok = Storage.rename(partPath.c_str(), path);
  }
  if (!ok) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Cover text frame write failed");
    return false;
  }
  outPath = path;
  return true;
}

// The saved highlight: the book's path, a newline, then the text.
constexpr char HIGHLIGHT_PATH[] = "/.crosspoint/cover_highlight.txt";
constexpr size_t HIGHLIGHT_FILE_MAX = 512 + cover_highlight::MAX_BYTES + 8;

std::string loadHighlight(const std::string& bookPath) {
  HalFile in;
  if (!Storage.openFileForRead("COV", HIGHLIGHT_PATH, in)) return std::string();
  const size_t size = std::min<size_t>(in.size(), HIGHLIGHT_FILE_MAX);
  std::string data(size, '\0');
  // A short read is a file still being written or a card fault: none.
  const int got = in.read(reinterpret_cast<uint8_t*>(&data[0]), size);
  if (got <= 0 || static_cast<size_t>(got) != size) return std::string();
  const size_t nl = data.find('\n');
  if (nl == std::string::npos || data.compare(0, nl, bookPath) != 0) return std::string();
  // Saved tidied and capped; tidy again, as the file is on the card.
  return cover_highlight::tidy(data.substr(nl + 1), cover_highlight::MAX_BYTES);
}

// The quotation sits beside its rule, inside the page margins.
constexpr int QUOTE_INDENT = 14;
constexpr int QUOTE_WIDTH = TEXT_WIDTH - QUOTE_INDENT;

void drawHighlight(const std::string& title, const std::string& text) {
  renderer.clearScreen();  // the strip only
  const int top = drawLines(NOTOSANS_14_FONT_ID, title, 2, EpdFontFamily::BOLD, 40) + 28;
  const int bottom = TEXT_BOTTOM - 24;
  // The larger face when the whole highlight fits in it; otherwise the
  // smaller, and a highlight too long even for that keeps its start, its last
  // line ending in an ellipsis.
  constexpr int UNLIMITED = 64;
  int fontId = NOTOSANS_18_FONT_ID;
  int lineHeight = renderer.getLineHeight(fontId);
  if (static_cast<int>(renderer.wrappedText(fontId, text.c_str(), QUOTE_WIDTH, UNLIMITED).size()) * lineHeight >
      bottom - top) {
    fontId = NOTOSANS_14_FONT_ID;
    lineHeight = renderer.getLineHeight(fontId);
  }
  const int fits = std::max(1, (bottom - top) / lineHeight);
  const auto lines = renderer.wrappedText(fontId, text.c_str(), QUOTE_WIDTH, fits);
  // A rule down the left marks it as a quotation; centred in the space left.
  int y = top + std::max(0, (bottom - top - static_cast<int>(lines.size()) * lineHeight) / 2);
  renderer.fillRect(MARGIN, y + 6, 3, static_cast<int>(lines.size()) * lineHeight - 12, true);
  for (const auto& line : lines) {
    renderer.drawText(fontId, MARGIN + QUOTE_INDENT, y, line.c_str());
    y += lineHeight;
  }
}
}  // namespace

namespace {
std::vector<std::string> readIfFound() {
  HalFile in;
  if (!Storage.openFileForRead("COV", if_found::FILE, in)) return {};
  const size_t size = std::min<size_t>(in.size(), if_found::MAX_FILE_BYTES);
  if (size == 0) return {};
  std::string data(size, '\0');
  const int got = in.read(reinterpret_cast<uint8_t*>(&data[0]), size);
  if (got <= 0) return {};
  data.resize(static_cast<size_t>(got));
  return if_found::lines(data);
}

// Without a heading, the details start at the top: the setup hint is for the
// owner, so it is not drawn under "If found, please return to". The literary
// clock's how-to page is drawn the same way.
void drawIfFound(const char* heading, const std::vector<std::string>& details) {
  renderer.clearScreen();  // the strip only
  const int top = heading ? drawLines(NOTOSANS_14_FONT_ID, heading, 2, EpdFontFamily::BOLD, 40) + 24 : 40;
  const int bottom = TEXT_BOTTOM - 24;
  // Each line of the file wrapped as its own paragraph, in the larger face
  // when they all fit, else the smaller; a blank line is a half-line gap.
  constexpr int UNLIMITED = 16;
  const auto layout = [&](const int fontId) {
    std::vector<std::string> out;  // "" marks a gap
    for (const auto& line : details) {
      if (line.empty()) {
        out.emplace_back();
        continue;
      }
      for (auto& wrapped : renderer.wrappedText(fontId, line.c_str(), TEXT_WIDTH, UNLIMITED)) {
        out.push_back(std::move(wrapped));
      }
    }
    return out;
  };
  const auto height = [](const std::vector<std::string>& lines, const int lineHeight) {
    int h = 0;
    for (const auto& line : lines) h += line.empty() ? lineHeight / 2 : lineHeight;
    return h;
  };
  int fontId = NOTOSANS_18_FONT_ID;
  auto lines = layout(fontId);
  if (height(lines, renderer.getLineHeight(fontId)) > bottom - top) {
    fontId = NOTOSANS_14_FONT_ID;
    lines = layout(fontId);
  }
  const int lineHeight = renderer.getLineHeight(fontId);
  int y = top;
  for (const auto& line : lines) {
    if (y + lineHeight > bottom) break;  // what the cover holds
    if (!line.empty()) renderer.drawText(fontId, MARGIN, y, line.c_str());
    y += line.empty() ? lineHeight / 2 : lineHeight;
  }
}
}  // namespace

bool buildIfFoundFrame(std::string& outPath) {
  const auto details = readIfFound();
  if (details.empty()) {
    return writeFrame([&] { drawIfFound(nullptr, {tr(STR_IF_FOUND_MISSING)}); }, outPath);
  }
  return writeFrame([&] { drawIfFound(tr(STR_IF_FOUND_HEADING), details); }, outPath);
}

bool buildLiteraryClockHowTo(std::string& outPath) {
  return writeFrame([&] { drawIfFound(nullptr, {tr(STR_LITERARY_CLOCK_MISSING)}); }, outPath);
}

bool buildLogoFrame(std::string& outPath) {
  constexpr int MARK = 160;  // the chosen lockup's size on the cover mock-up
  const int area = cover_clock::drawsBand() ? CLOCK_BAND_FIRST_ROW : cover_frame::HEIGHT;
  return writeFrame(
      [&] {
        renderer.clearScreen();  // the strip only
        dyad_logo::drawLockup(renderer, cover_frame::WIDTH / 2, (area - dyad_logo::lockupHeight(MARK)) / 2, MARK);
      },
      outPath, LOGO_PATH);
}

namespace {
// dip-q1f.34: the jacket's faces, largest first. Their host copy, which the
// tests measure and the preview draws with, is test/dyadink_jacket/JacketFaces.h:
// change both together.
constexpr int JACKET_TITLE_FONTS[] = {NOTOSANS_18_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_14_FONT_ID};
constexpr int JACKET_AUTHOR_FONTS[] = {NOTOSANS_14_FONT_ID, NOTOSANS_12_FONT_ID};
constexpr auto JACKET_TITLE_STYLE = EpdFontFamily::BOLD;
constexpr auto JACKET_AUTHOR_STYLE = EpdFontFamily::REGULAR;
constexpr int JACKET_TITLE_SIZES = sizeof(JACKET_TITLE_FONTS) / sizeof(JACKET_TITLE_FONTS[0]);
constexpr int JACKET_AUTHOR_SIZES = sizeof(JACKET_AUTHOR_FONTS) / sizeof(JACKET_AUTHOR_FONTS[0]);

// The renderer's faces, as jacket::plan() asks for them.
struct JacketFaces {
  // Whether every face in `ids` draws `cp`: one that cannot would draw a box.
  static bool covers(const int* ids, const int count, const EpdFontFamily::Style style, const uint32_t cp) {
    const auto& fonts = renderer.getFontMap();
    for (int i = 0; i < count; ++i) {
      const auto it = fonts.find(ids[i]);
      if (it == fonts.end() || !it->second.hasCodepoint(cp, style)) return false;
    }
    return true;
  }
  int titleSizes() const { return JACKET_TITLE_SIZES; }
  int authorSizes() const { return JACKET_AUTHOR_SIZES; }
  bool canDrawTitle(const uint32_t cp) const {
    return covers(JACKET_TITLE_FONTS, JACKET_TITLE_SIZES, JACKET_TITLE_STYLE, cp);
  }
  bool canDrawAuthor(const uint32_t cp) const {
    return covers(JACKET_AUTHOR_FONTS, JACKET_AUTHOR_SIZES, JACKET_AUTHOR_STYLE, cp);
  }
  int titleWidth(const int size, const std::string& text) const {
    return renderer.getTextWidth(JACKET_TITLE_FONTS[size], text.c_str(), JACKET_TITLE_STYLE);
  }
  int authorWidth(const int size, const std::string& text) const {
    return renderer.getTextWidth(JACKET_AUTHOR_FONTS[size], text.c_str(), JACKET_AUTHOR_STYLE);
  }
  int titleLineHeight(const int size) const { return renderer.getLineHeight(JACKET_TITLE_FONTS[size]); }
  int authorLineHeight(const int size) const { return renderer.getLineHeight(JACKET_AUTHOR_FONTS[size]); }
};
}  // namespace

bool buildJacketFrame(const std::string& title, const std::string& author, const std::string& bookPath,
                      const std::string& outPath) {
  // The type is drawn into the strip; the pattern and the rule are made a row
  // at a time as the frame is written.
  jacket::Plan plan;
  std::string written;
  return writeFrame(
      [&] {
        plan = jacket::plan(title, author, bookPath, JacketFaces{});
        renderer.clearScreen();  // the strip only
        for (size_t i = 0; i < plan.titleLines.size(); ++i) {
          renderer.drawText(JACKET_TITLE_FONTS[plan.titleSize], jacket::MARGIN,
                            plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading, plan.titleLines[i].c_str(),
                            true, JACKET_TITLE_STYLE);
        }
        if (!plan.author.empty()) {
          renderer.drawText(JACKET_AUTHOR_FONTS[plan.authorSize], jacket::MARGIN, plan.layout.authorTop,
                            plan.author.c_str(), true, JACKET_AUTHOR_STYLE);
        }
      },
      written, outPath.c_str(),
      [&plan](const int y, uint8_t* row) { return jacket::artRow(plan.pattern, plan.layout.fieldRows, y, row); });
}

bool buildChargingLabels() {
  using charging_page::Label;
  const auto label = [](const Label which, const char* text, const int fontId, const EpdFontFamily::Style style) {
    const int band = static_cast<int>(which) * charging_page::LABEL_ROWS;
    drawLines(fontId, text, 1, style, band + (charging_page::LABEL_ROWS - renderer.getLineHeight(fontId)) / 2);
  };
  std::string path;
  return writeFrame(
      [&] {
        renderer.clearScreen();  // the strip only
        label(Label::CHARGING, tr(STR_CHARGING), NOTOSANS_18_FONT_ID, EpdFontFamily::BOLD);
        label(Label::CHARGED, tr(STR_CHARGED), NOTOSANS_18_FONT_ID, EpdFontFamily::BOLD);
        label(Label::NOT_CHARGING, tr(STR_NOT_CHARGING), NOTOSANS_18_FONT_ID, EpdFontFamily::BOLD);
        label(Label::TO_FULL, tr(STR_TO_FULL), NOTOSANS_14_FONT_ID, EpdFontFamily::REGULAR);
      },
      path, CHARGING_LABELS_PATH);
}

namespace {
// The saved line: the book's path, a newline, then the line.
constexpr char LAST_LINE_PATH[] = "/.crosspoint/last_line.txt";
constexpr size_t LAST_LINE_FILE_MAX = 512 + last_line::MAX_BYTES + 8;

std::string loadLastLine(const std::string& bookPath) {
  HalFile in;
  if (!Storage.openFileForRead("COV", LAST_LINE_PATH, in)) return std::string();
  const size_t size = std::min<size_t>(in.size(), LAST_LINE_FILE_MAX);
  std::string data(size, '\0');
  // A short read is a file still being written or a card fault: none.
  const int got = in.read(reinterpret_cast<uint8_t*>(&data[0]), size);
  if (got <= 0 || static_cast<size_t>(got) != size) return std::string();
  const size_t nl = data.find('\n');
  if (nl == std::string::npos || data.compare(0, nl, bookPath) != 0) return std::string();
  return last_line::tidy(data.substr(nl + 1));
}

void drawLastLine(const std::string& title, const std::string& line) {
  renderer.clearScreen();  // the strip only
  const int top = drawLines(NOTOSANS_14_FONT_ID, title, 2, EpdFontFamily::BOLD, 40) + 28;
  const int bottom = TEXT_BOTTOM - 24;
  // The larger face when the whole line fits in it; otherwise the smaller, and
  // a line too long even for that drops words from its front, behind one
  // ellipsis, so its end is kept, as the sentence itself does.
  constexpr int UNLIMITED = 64;
  const auto lineCount = [&](const int font) {
    return [font](const std::string& text) {
      return renderer.wrappedText(font, text.c_str(), TEXT_WIDTH, UNLIMITED).size();
    };
  };
  int fontId = NOTOSANS_18_FONT_ID;
  int lineHeight = renderer.getLineHeight(fontId);
  if (lineCount(fontId)(line) * lineHeight > static_cast<size_t>(bottom - top)) {
    fontId = NOTOSANS_14_FONT_ID;
    lineHeight = renderer.getLineHeight(fontId);
  }
  const size_t fits = static_cast<size_t>(std::max(1, (bottom - top) / lineHeight));
  const std::string shown = last_line::fitTail(line, fits, lineCount(fontId));
  const auto lines = renderer.wrappedText(fontId, shown.c_str(), TEXT_WIDTH, static_cast<int>(fits));
  // Centred in the space left, left-aligned like the page it came from.
  int y = top + std::max(0, (bottom - top - static_cast<int>(lines.size()) * lineHeight) / 2);
  for (const auto& text : lines) {
    renderer.drawText(fontId, MARGIN, y, text.c_str());
    y += lineHeight;
  }
}
}  // namespace

bool buildFrame(std::string& outPath) {
  barMagic = 0;  // until a page with a bar is written
  barWrittenThisBoot = true;
  const RecentBook* book = openBook();
  if (!book) return false;
  BookProgressPlace place;
  const int percent = loadBookProgress(book->path, &place);
  // dip-q1f.37: in the Book info layout itself, not where another falls back on it.
  const int32_t today = pace_store::today();
  const finish_forecast::Line forecast =
      home_place::finishForecastShown() ? forecastFor(place, today) : finish_forecast::Line{};
  char forecastWords[64];
  forecastText(forecast, forecastWords, sizeof(forecastWords));
  if (!writeFrame([&] { drawPage(book->title, book->author, percent, forecastWords); }, outPath)) return false;
  if (barDrawn) {
    lastBar = drawnBar;
    barMagic = BAR_MAGIC;
  }
  if (forecastDrawn) {
    lastForecast = drawnForecast;
    lastForecast.drawnDay = today;
    lastForecast.holdsUntil = forecast.holdsUntil;
    forecastMagic = FORECAST_MAGIC;
  }
  return true;
}

bool buildHighlightFrame(std::string& outPath) {
  const RecentBook* book = openBook();
  if (!book) return false;
  const std::string text = loadHighlight(book->path);
  if (text.empty()) return buildFrame(outPath);
  return writeFrame([&] { drawHighlight(book->title, text); }, outPath);
}

bool hasHighlight() {
  const RecentBook* book = openBook();
  return book && !loadHighlight(book->path).empty();
}

void saveHighlight(const std::string& bookPath, const std::string& text) {
  const std::string tidied = cover_highlight::tidy(text, cover_highlight::MAX_BYTES);
  if (tidied.empty() || bookPath.empty() || bookPath.find('\n') != std::string::npos) {
    Storage.remove(HIGHLIGHT_PATH);
    return;
  }
  // Written beside the file and renamed over it: a failed write leaves no
  // highlight rather than an older one.
  const std::string partPath = std::string(HIGHLIGHT_PATH) + ".part";
  const std::string data = bookPath + "\n" + tidied;
  bool ok = false;
  {
    HalFile out;
    if (Storage.openFileForWrite("COV", partPath, out)) {
      ok = out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
      out.close();
    }
  }
  Storage.remove(HIGHLIGHT_PATH);
  if (!ok || !Storage.rename(partPath.c_str(), HIGHLIGHT_PATH)) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Cover highlight write failed");
  }
}

bool buildLastLineFrame(std::string& outPath) {
  const RecentBook* book = openBook();
  if (!book) return false;
  const std::string line = loadLastLine(book->path);
  if (line.empty()) return buildFrame(outPath);
  return writeFrame([&] { drawLastLine(book->title, line); }, outPath);
}

bool hasLastLine() {
  const RecentBook* book = openBook();
  return book && !loadLastLine(book->path).empty();
}

void saveLastLine(const std::string& bookPath, const std::string& line) {
  if (line.empty() || bookPath.empty() || bookPath.find('\n') != std::string::npos) {
    Storage.remove(LAST_LINE_PATH);
    return;
  }
  // Written beside the file and renamed over it: a failed write leaves no
  // line rather than an older one.
  const std::string partPath = std::string(LAST_LINE_PATH) + ".part";
  const std::string data = bookPath + "\n" + line.substr(0, last_line::MAX_BYTES);
  bool ok = false;
  {
    HalFile out;
    if (Storage.openFileForWrite("COV", partPath, out)) {
      ok = out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
      out.close();
    }
  }
  Storage.remove(LAST_LINE_PATH);
  if (!ok || !Storage.rename(partPath.c_str(), LAST_LINE_PATH)) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Last line write failed");
  }
}

namespace {
// dip-q1f.30: the word the cover last showed (cover_word::wordKey), so the
// next close shows another. Noise after a power-on, which at worst keeps one
// word out of one choice.
constexpr uint32_t WORD_MAGIC = 0x574F5244;  // "WORD"
RTC_NOINIT_ATTR uint32_t wordMagic;
RTC_NOINIT_ATTR uint32_t wordShown;

// The words to choose from (cover_word::recent), from the end of the file.
std::vector<cover_word::Entry> recentWords() {
  HalFile file;
  if (!Storage.openFileForRead("COV", VocabularyStore::FILE_PATH, file)) return {};
  return cover_word::recent(file.fileSize64(), [&file](const uint64_t at, char* out, const size_t n) {
    return file.seek64(at) && file.read(out, n) == static_cast<int>(n);
  });
}

// The word in the largest face, then a short rule and the definition, or the
// book's title in italics, centred as a block above the pet's rows.
void drawWord(const std::string& word, const std::string& line, const bool definition) {
  renderer.clearScreen();  // the strip only
  constexpr int RULE_GAP = 14;
  constexpr int RULE_WIDTH = 48;
  constexpr int RULE_HEIGHT = 2;
  const int top = 40;
  const int bottom = TEXT_BOTTOM - 24;
  const auto lineStyle = definition ? EpdFontFamily::REGULAR : EpdFontFamily::ITALIC;
  const int wordHeight = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int lineHeight = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const auto wordLines = renderer.wrappedText(NOTOSANS_18_FONT_ID, word.c_str(), TEXT_WIDTH, 3, EpdFontFamily::BOLD);
  const int wordBlock = static_cast<int>(wordLines.size()) * wordHeight;
  const int room = bottom - top - wordBlock - 2 * RULE_GAP - RULE_HEIGHT;
  const int fits = std::max(1, room / lineHeight);
  const auto lines =
      line.empty() ? std::vector<std::string>{}
                   : renderer.wrappedText(NOTOSANS_14_FONT_ID, line.c_str(), TEXT_WIDTH, std::min(fits, 5), lineStyle);
  const int under = lines.empty() ? 0 : 2 * RULE_GAP + RULE_HEIGHT + static_cast<int>(lines.size()) * lineHeight;
  int y = top + std::max(0, (bottom - top - wordBlock - under) / 2);
  for (const auto& text : wordLines) {
    const int width = renderer.getTextWidth(NOTOSANS_18_FONT_ID, text.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(NOTOSANS_18_FONT_ID, (cover_frame::WIDTH - width) / 2, y, text.c_str(), true,
                      EpdFontFamily::BOLD);
    y += wordHeight;
  }
  if (lines.empty()) return;
  y += RULE_GAP;
  renderer.fillRect((cover_frame::WIDTH - RULE_WIDTH) / 2, y, RULE_WIDTH, RULE_HEIGHT, true);
  y += RULE_HEIGHT + RULE_GAP;
  for (const auto& text : lines) {
    const int width = renderer.getTextWidth(NOTOSANS_14_FONT_ID, text.c_str(), lineStyle);
    renderer.drawText(NOTOSANS_14_FONT_ID, (cover_frame::WIDTH - width) / 2, y, text.c_str(), true, lineStyle);
    y += lineHeight;
  }
}
}  // namespace

bool buildWordFrame(std::string& outPath) {
  const std::vector<cover_word::Entry> words = recentWords();
  if (words.empty()) return false;
  int last = -1;
  for (size_t i = 0; wordMagic == WORD_MAGIC && i < words.size(); ++i) {
    if (cover_word::wordKey(words[i].word) == wordShown) last = static_cast<int>(i);
  }
  const cover_word::Entry& entry = words[cover_word::pick(words.size(), last, esp_random())];
  const bool definition = !entry.definition.empty();
  const std::string& line = definition ? entry.definition : entry.title;
  if (!writeFrame([&] { drawWord(entry.word, line, definition); }, outPath)) return false;
  wordShown = cover_word::wordKey(entry.word);
  wordMagic = WORD_MAGIC;
  return true;
}

bool shownWord(cover_word::Entry& out) {
  if (wordMagic != WORD_MAGIC) return false;
  HalFile file;
  if (!Storage.openFileForRead("COV", VocabularyStore::FILE_PATH, file)) return false;
  return cover_word::find(
      file.fileSize64(),
      [&file](const uint64_t at, char* to, const size_t n) {
        return file.seek64(at) && file.read(to, n) == static_cast<int>(n);
      },
      wordShown, out);
}

namespace {
static_assert(colophon::PET_STRIP == PET_HEIGHT, "the card leaves the pet's rows free");

// The card's faces, as colophon::fit measures them.
int colophonFont(const colophon::Face face) {
  switch (face) {
    case colophon::Face::TITLE:
      return NOTOSANS_18_FONT_ID;
    case colophon::Face::TITLE_SMALL:
    case colophon::Face::TEXT:
      return NOTOSANS_14_FONT_ID;
    case colophon::Face::TEXT_SMALL:
      break;
  }
  return NOTOSANS_12_FONT_ID;
}

EpdFontFamily::Style colophonStyle(const colophon::Face face) {
  return face == colophon::Face::TITLE || face == colophon::Face::TITLE_SMALL ? EpdFontFamily::BOLD
                                                                              : EpdFontFamily::REGULAR;
}

struct ColophonMeasure {
  int lineHeight(const colophon::Face face) const { return renderer.getLineHeight(colophonFont(face)); }
  int width(const colophon::Face face, const std::string& text) const {
    return renderer.getTextWidth(colophonFont(face), text.c_str(), colophonStyle(face));
  }
  int lines(const colophon::Face face, const std::string& text, const int maxLines) const {
    return static_cast<int>(
        renderer.wrappedText(colophonFont(face), text.c_str(), TEXT_WIDTH, maxLines, colophonStyle(face)).size());
  }
};

// The title, the author, a short rule, then the label, the date and what the
// reading came to, centred in the room above the pet's rows (colophon::fit).
void drawColophon(const colophon::Card& card) {
  renderer.clearScreen();  // the strip only
  const int floor = cover_clock::drawsBand() ? CLOCK_BAND_FIRST_ROW : cover_frame::HEIGHT;
  const int room = colophon::room(floor);
  const colophon::Layout layout = colophon::fit(card, room, TEXT_WIDTH, ColophonMeasure{});
  if (!layout.fits) LOG_ERR("COV", "Colophon is %d rows, room for %d", layout.height, room);
  const auto line = [](const colophon::Face face, const std::string& text, const int maxLines, const int y) {
    return text.empty() ? y : drawLines(colophonFont(face), text, maxLines, colophonStyle(face), y);
  };
  int y = colophon::TOP + std::max(0, (room - layout.height) / 2);
  y = line(layout.title, card.title, layout.titleLines, y);
  if (layout.authorLines > 0) y = line(colophon::Face::TEXT, card.author, layout.authorLines, y + colophon::AUTHOR_GAP);
  y += colophon::RULE_GAP;
  constexpr int RULE_WIDTH = 64;
  renderer.fillRect((cover_frame::WIDTH - RULE_WIDTH) / 2, y, RULE_WIDTH, colophon::RULE_HEIGHT, true);
  y += colophon::RULE_HEIGHT + colophon::RULE_GAP;
  y = line(colophon::Face::TEXT_SMALL, card.label, 1, y);
  y = line(layout.date, card.date, 1, y);
  line(layout.figures, layout.timeOnly ? card.time : card.figures, 1, y);
}
}  // namespace

bool buildColophonFrame(std::string& outPath) {
  // The book left open, and its record in the cache directory, which follows
  // the book to the Read folder. Read only: recovering a write is the reader's.
  const std::string& bookPath = APP_STATE.openEpubPath;
  if (bookPath.empty() || !FsHelpers::hasReflowableBookExtension(bookPath)) return false;
  // Off the stack, as loadBookProgress loads one; nothing is read until the
  // card is due. Freed when this returns.
  auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
  if (!epub) {
    LOG_ERR("COV", "OOM: colophon book (%u bytes)", static_cast<unsigned>(sizeof(Epub)));
    return false;
  }
  colophon::Record record;
  if (pace_store::loadColophon(epub->getCachePath(), record, false) != colophon::Stored::FOUND ||
      !colophon::valid(record) || !colophon::cardDue(record)) {
    return false;
  }
  // The title and author as Book info has them; for a finished book the
  // recent books no longer list (Remove read books from recents), the book's
  // own, from its cached metadata. No title: no card.
  std::string title;
  std::string author;
  if (const RecentBook* book = openBook()) {
    title = book->title;
    author = book->author;
  } else if (!epub->loadMetadata(title, author)) {
    return false;
  }
  const colophon::Words words{tr(STR_COLOPHON_FINISHED), tr(STR_COLOPHON_HOURS), tr(STR_COLOPHON_MINUTES),
                              tr(STR_COLOPHON_ONE_DAY), tr(STR_COLOPHON_DAYS)};
  const colophon::Card card = colophon::card(record, title, author, words);
  if (card.title.empty()) return false;
  if (!writeFrame([&] { drawColophon(card); }, outPath, COLOPHON_PATH)) return false;
  barMagic = 0;  // no progress bar: in Book info too, the pet stands on the band
  return true;
}

void bookMoved(const std::string& from, const std::string& to) {
  // dip-q1f.11, .9: a finished book moved to the Read folder keeps its saved
  // highlight and last line, which are kept against its path.
  const std::string highlight = loadHighlight(from);
  if (!highlight.empty()) saveHighlight(to, highlight);
  const std::string line = loadLastLine(from);
  if (!line.empty()) saveLastLine(to, line);
}

bool progressBar(Bar& out) {
  if (barMagic != BAR_MAGIC || (esp_reset_reason() == ESP_RST_POWERON && !barWrittenThisBoot)) return false;
  out = lastBar;
  return true;
}

bool forecastRows(const std::string& framePath, int& firstRow, int& rows) {
  if (framePath != FRAME_PATH || !home_place::finishForecastShown() || forecastMagic != FORECAST_MAGIC ||
      (esp_reset_reason() == ESP_RST_POWERON && !forecastWrittenThisBoot)) {
    return false;
  }
  // RTC memory: only rows under the bar the forecast was drawn with, which
  // is always kept with it.
  Bar bar{};
  if (!progressBar(bar) ||
      !finish_forecast::rowsHidable(lastForecast.firstRow, lastForecast.rows, bar.top + BAR_HEIGHT, TEXT_BOTTOM)) {
    return false;
  }
  firstRow = lastForecast.firstRow;
  rows = lastForecast.rows;
  return true;
}

bool staleForecastRows(const std::string& framePath, const int32_t today, int& firstRow, int& rows) {
  int first = 0;
  int count = 0;
  if (!forecastRows(framePath, first, count)) return false;
  // The hold rule. Without a midnight wake (no clock in the band), the next
  // hourly rewrite hides the line: up to an hour of "Done tomorrow" after
  // midnight.
  if (finish_forecast::holds(lastForecast.drawnDay, lastForecast.holdsUntil, today)) return false;
  firstRow = first;
  rows = count;
  return true;
}

}  // namespace cover_info

#endif
