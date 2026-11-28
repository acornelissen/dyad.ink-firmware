// dip-2hi.7: HomeActivity's dyad.ink-only members (the Open book home and the cover pet's row), kept out of upstream's
// file.
#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include "activities/home/HomeActivity.h"

#if FREEINK_DEVICE_DYADINK
#include <HalClock.h>
#include <esp_random.h>

#include <ctime>

#include "components/themes/dyadell/DyadellTheme.h"
#include "dyadink/Breadcrumbs.h"
#include "dyadink/DyadellFonts.h"
#include "dyadink/HomePet.h"
#include "dyadink/HomePlace.h"
#include "dyadink/PaceStore.h"
#include "dyadink/PanelARefresh.h"
#include "dyadink/PetPickerActivity.h"
#include "util/BookProgress.h"
#endif

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <ImageCache.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Memory.h>
#include <Utf8.h>
#include <Xtc.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "dyadink/DualPanel.h"
#include "fontIds.h"

namespace {

std::string spelled(const int n) {
  static constexpr StrId WORDS[] = {StrId::STR_NUMBER_ONE,   StrId::STR_NUMBER_TWO,   StrId::STR_NUMBER_THREE,
                                    StrId::STR_NUMBER_FOUR,  StrId::STR_NUMBER_FIVE,  StrId::STR_NUMBER_SIX,
                                    StrId::STR_NUMBER_SEVEN, StrId::STR_NUMBER_EIGHT, StrId::STR_NUMBER_NINE,
                                    StrId::STR_NUMBER_TEN};
  return n >= 1 && n <= 10 ? I18N.get(WORDS[n - 1]) : std::to_string(n);
}

std::string timeText(const int minutes) {
  char text[24];
  if (minutes >= 60) {
    snprintf(text, sizeof(text), tr(STR_TIME_LEFT_HOURS), minutes / 60, minutes % 60);
  } else {
    snprintf(text, sizeof(text), tr(STR_TIME_LEFT_MINUTES), std::max(1, minutes));
  }
  return text;
}

// "Thursday 5 November." from the clock, or nothing without one.
std::string dateSentence() {
  struct tm local{};
  if (!halClock.isAvailable() || !halClock.localTime(local)) return {};
  char day[16], month[16];
  strftime(day, sizeof(day), "%A", &local);
  strftime(month, sizeof(month), "%B", &local);
  return std::string(day) + " " + std::to_string(local.tm_mday) + " " + month + ".";
}

// Today's reading against the goal, as one or two sentences.
std::string readingSentence() {
  const auto log = pace_store::loadLog();
  const int32_t today = pace_store::today();
  const uint32_t ms = log.day == today ? log.msToday : 0;
  const int minutes = static_cast<int>(ms / 60000);
  char text[96];
  if (minutes <= 0) {
    snprintf(text, sizeof(text), "%s", tr(STR_HOME_READ_NONE));
  } else if (minutes == 1) {
    snprintf(text, sizeof(text), "%s", tr(STR_HOME_READ_ONE));
  } else {
    snprintf(text, sizeof(text), tr(STR_HOME_READ_MINUTES), minutes);
  }
  std::string out = text;
  const int goal = SETTINGS.readingGoalMinutes;
  if (goal > 0 && minutes > 0) {
    out += ' ';
    if (minutes >= goal) {
      out += tr(STR_HOME_GOAL_MET);
    } else {
      snprintf(text, sizeof(text), tr(STR_HOME_GOAL_MORE), spelled(goal - minutes).c_str());
      out += text;
    }
  }
  return out;
}
}  // namespace

int HomeActivity::bookProgress(const std::string& path) {
  if (path != progressPath) {
    progressPath = path;
    progressValue = loadBookProgress(path);
  }
  return progressValue;
}

// dip-q1f.23: where the pet stands and what it is doing, once a visit.
void HomeActivity::choosePetSpot() {
  petCharacter = pet_stats::isPet(SETTINGS.coverPet) ? SETTINGS.coverPet : 0;
  if (petCharacter) {
    petFrame = home_pet::frameNow(petCharacter);
    petSeed = esp_random();
  }
  openBookRow = std::min(openBookRow, openBookRowCount() - 1);
}

open_book_rows::Rows HomeActivity::openBookRows() const {
  return open_book_rows::forHome(hasPlugins, hasOpdsServers, petCharacter != 0);
}

int HomeActivity::openBookRowCount() const { return openBookRows().count; }

void HomeActivity::openBookRowChosen(int row) {
  using open_book_rows::Row;
  const auto rows = openBookRows();
  if (row < 0 || row >= rows.count) return;
  switch (rows.items[row]) {
    case Row::Library:
      onLibraryOpen();
      break;
    case Row::BrowseFiles:
      onFileBrowserOpen();
      break;
    case Row::Plugins:
      onPluginsOpen();
      break;
    case Row::Opds:
      onOpdsBrowserOpen();
      break;
    case Row::FileTransfer:
      onFileTransferOpen();
      break;
    case Row::Pet:
      if (auto activity = makeUniqueNoThrow<PetPickerActivity>(renderer, mappedInput)) {
        // Back home, a pet changed or put away there shows (or goes).
        startActivityForResult(std::move(activity), [this](const ActivityResult&) {
          choosePetSpot();
          requestUpdate();
        });
      }
      break;
    case Row::Settings:
      onSettingsOpen();
      break;
  }
}

bool HomeActivity::openBookHome() const {
  return SETTINGS.uiTheme == CrossPointSettings::DYADELL && dual_panel::present() && !coverGridUi;
}

void HomeActivity::loopOpenBook() {
  using Button = MappedInputManager::Button;
  const int books = static_cast<int>(recentBooks.size());
  ButtonNavigator::onPress({Button::Up}, [this] {  // the left keys: newer
    if (openBook > 0) {
      --openBook;
      requestUpdate();
    }
  });
  ButtonNavigator::onPress({Button::Down}, [this, books] {  // older
    if (openBook + 1 < books) {
      ++openBook;
      requestUpdate();
    }
  });
  const int rows = openBookRowCount();
  ButtonNavigator::onPress({Button::Left}, [this, rows] {  // the right keys: B's rows
    openBookRow = (openBookRow + rows - 1) % rows;
    requestUpdate();
  });
  ButtonNavigator::onPress({Button::Right}, [this, rows] {
    openBookRow = (openBookRow + 1) % rows;
    requestUpdate();
  });
  if (mappedInput.wasReleased(Button::Back) && openBook < books) {
    onRecentBookSelected(recentBooks[openBook].path);
    return;
  }
  if (mappedInput.takePress(Button::Confirm)) openBookRowChosen(openBookRow);
}

namespace {
// The labels for the home's rows, in `rows` order.
void openBookRowLabels(const open_book_rows::Rows& list, const int pet, const char** rows) {
  using open_book_rows::Row;
  for (int i = 0; i < list.count; ++i) {
    switch (list.items[i]) {
      case Row::Library:
        rows[i] = tr(STR_LIBRARY);
        break;
      case Row::BrowseFiles:
        rows[i] = tr(STR_BROWSE_FILES);
        break;
      case Row::Plugins:
        rows[i] = tr(STR_PLUGINS);
        break;
      case Row::Opds:
        rows[i] = tr(STR_OPDS_BROWSER);
        break;
      case Row::FileTransfer:
        rows[i] = tr(STR_FILE_TRANSFER);
        break;
      case Row::Pet:
        rows[i] = home_pet::name(pet);
        break;
      case Row::Settings:
        rows[i] = tr(STR_SETTINGS_TITLE);
        break;
    }
  }
}

// dip-7cg.76.13: what panel A last showed from this screen. Kept here, not in
// HomeActivity, so the upstream header stays as it is; `owner` tells a new
// screen instance, whose first render always refreshes.
struct ShownOnA {
  const void* owner = nullptr;
  uint32_t hash = 0;
  uint32_t count = 0;
};
ShownOnA shownOnA;

}  // namespace

void HomeActivity::renderOpenBook() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  const int left = DyadellTheme::OUTER;
  const int textW = width - DyadellTheme::OUTER - DyadellTheme::INNER;
  renderer.clearScreen();

  // Header: the time on the breadcrumb line, the date as its title.
  std::string date = dateSentence();
  if (date.empty()) date = std::string(tr(STR_HOME_SHORTCUT)) + ".";
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, date.c_str());
  breadcrumbs::noteTitle(tr(STR_HOME_SHORTCUT));  // children's breadcrumb says Home, not the date
  char clock[10];
  if (halClock.isAvailable() && halClock.formatTime(clock, sizeof(clock), SETTINGS.clockFormat == 1)) {
    renderer.drawText(DYADELL_LABEL_FONT_ID, left, metrics.topPadding + 2, clock, true, EpdFontFamily::REGULAR,
                      BidiUtils::BidiBaseDir::AUTO, 2);
  }

  // dip-q1f.23: the ledges the pet may stand on this time.
  home_pet::Ledge ledges[2];
  int ledgeCount = 0;

  int y = metrics.topPadding + metrics.headerHeight + 18;
  for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, readingSentence().c_str(), textW, 3)) {
    renderer.drawText(UI_10_FONT_ID, left, y, line.c_str());
    y += 30;
  }

  const auto list = openBookRows();
  static const char* rows[open_book_rows::MAX_ROWS] = {};
  openBookRowLabels(list, petCharacter, rows);

  const int books = static_cast<int>(recentBooks.size());
  if (openBook >= books) openBook = std::max(0, books - 1);
  if (books == 0) {
    const std::string homeTitle = std::string(tr(STR_HOME_SHORTCUT)) + ".";
    dual_panel::showHomeRows(homeTitle.c_str(), rows, list.count, openBookRow);
    y += 40;
    for (const auto& line : renderer.wrappedText(UI_12_FONT_ID, tr(STR_HOME_NO_BOOKS), textW, 4)) {
      renderer.drawText(UI_12_FONT_ID, left, y, line.c_str());
      y += 34;
    }
  } else {
    const RecentBook& book = recentBooks[openBook];
    home_place::Place place;
    const bool hasPlace = home_place::load(book.path, place);

    // Where you stopped: the last sentence before the place, set large.
    y += 30;
    const std::string label = dyadellCaps(tr(STR_HOME_WHERE_STOPPED));
    renderer.drawText(DYADELL_LABEL_FONT_ID, left, y, label.c_str(), true, EpdFontFamily::REGULAR,
                      BidiUtils::BidiBaseDir::AUTO, 2);
    y += 24;
    renderer.fillRectDither(left, y, textW, 1, Color::LightGray);
    // The rule, beside the label: the reading sentence ends higher up than the
    // pet is tall, so it has the space above the rule to itself.
    const int labelEnd = left + renderer.getTextWidth(DYADELL_LABEL_FONT_ID, label.c_str()) + 24;
    ledges[ledgeCount++] = home_pet::Ledge{y, labelEnd, left + textW};
    y += 16;
    const std::string big = hasPlace && !place.line.empty() ? place.line : book.title;
    for (const auto& line : renderer.wrappedText(DYADELL_TITLE_FONT_ID, big.c_str(), textW, 8)) {
      renderer.drawText(DYADELL_TITLE_FONT_ID, left, y, line.c_str());
      y += 42;
    }

    // Where that is, as panel B does not say: the page in the chapter and the
    // time left in it. Panel B already names the book, chapter and progress.
    y = std::max(y + 20, 620);
    if (hasPlace && place.pages > 0) {
      char text[96];
      if (place.minutesLeft >= 0) {
        snprintf(text, sizeof(text), tr(STR_HOME_PAGE_LEFT), place.page, place.pages,
                 timeText(place.minutesLeft).c_str());
      } else {
        snprintf(text, sizeof(text), tr(STR_HOME_PAGE_IN), place.page, place.pages);
      }
      for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, text, textW, 2)) {
        renderer.drawText(UI_10_FONT_ID, left, y, line.c_str());
        y += 28;
      }
    }

    dual_panel::showOpenBook(book, openBook, books, hasPlace ? place.chapter : std::string(), rows, list.count,
                             openBookRow, recentsLoaded, bookProgress(book.path));
  }

  // dip-q1f.23: and the space above the button hints, under whatever is last.
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, true);
  const int floor = safe.y + safe.height - 8;
  if (floor - home_pet::HEIGHT - 12 >= y) ledges[ledgeCount++] = home_pet::Ledge{floor, left, left + textW};
  if (petCharacter) home_pet::draw(renderer, home_pet::pick(ledges, ledgeCount, petSeed), petCharacter, petFrame);

  const auto labels =
      mappedInput.mapLabels(books > 0 ? tr(STR_RESUME) : "", tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  GUI.drawSideButtonHints(renderer, books > 1 ? tr(STR_NEWER) : "", books > 1 ? tr(STR_OLDER) : "");
  // dip-7cg.76.13: a focus move often changes only panel B, so panel A keeps
  // its picture rather than wait out a fast waveform. The polarity is part of
  // the hash: night mode changes the panel without changing the frame.
  const uint32_t hash = dual_panel::imageHash(dual_panel::PANEL_A) ^ (display.isInverted() ? 0x9e3779b9u : 0u);
  if (!panel_a_refresh::canSkip({shownOnA.owner != this, shownOnA.hash, hash, shownOnA.count,
                                 dual_panel::refreshCount(dual_panel::PANEL_A)})) {
    renderer.displayBuffer();
    shownOnA = {this, hash, dual_panel::refreshCount(dual_panel::PANEL_A)};
  }
  // Panel B's covers, generated once at its height (thumbs are cropped, not
  // rescaled, so each height is its own file).
  if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    loadRecentCovers(dual_panel::OPEN_BOOK_COVER_H);
  }
}

#endif  // FREEINK_DEVICE_DYADINK
