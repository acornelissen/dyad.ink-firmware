#include "CoverDeckPlace.h"

#if FREEINK_DEVICE_DYADINK

#include <Logging.h>
#include <esp_attr.h>
#include <esp_system.h>

#include "CoverDeck.h"
#include "CoverInfo.h"
#include "CrossPointSettings.h"

static_assert(cover_deck::layout::COVER_CLOCK == CrossPointSettings::COVER_LAYOUT_COVER_CLOCK &&
                  cover_deck::layout::COVER_ONLY == CrossPointSettings::COVER_LAYOUT_COVER_ONLY &&
                  cover_deck::layout::CUSTOM == CrossPointSettings::COVER_LAYOUT_CUSTOM &&
                  cover_deck::layout::CLOCK_LARGE == CrossPointSettings::COVER_LAYOUT_CLOCK_LARGE &&
                  cover_deck::layout::BOOK_INFO == CrossPointSettings::COVER_LAYOUT_BOOK_INFO &&
                  cover_deck::layout::HIGHLIGHT == CrossPointSettings::COVER_LAYOUT_HIGHLIGHT &&
                  cover_deck::layout::IF_FOUND == CrossPointSettings::COVER_LAYOUT_IF_FOUND &&
                  cover_deck::layout::LAST_LINE == CrossPointSettings::COVER_LAYOUT_LAST_LINE &&
                  cover_deck::layout::LITERARY_CLOCK == CrossPointSettings::COVER_LAYOUT_LITERARY_CLOCK &&
                  cover_deck::layout::WORD == CrossPointSettings::COVER_LAYOUT_WORD &&
                  CrossPointSettings::COVER_LAYOUT_COUNT == 10,
              "the deck's layouts are the setting's");

namespace cover_deck {
namespace {
// Survives deep sleep and soft resets; noise after a power-on.
RTC_NOINIT_ATTR Place keptPlace;

// After a power-on the deck starts at the chosen layout. Checked once, so a
// close later in the same boot keeps the place it moves to.
Place& place() {
  static bool checked = false;
  if (!checked && esp_reset_reason() == ESP_RST_POWERON) keptPlace.magic = 0;
  checked = true;
  return keptPlace;
}

bool deckOn() { return SETTINGS.coverDeck != 0; }

// The same tests the layouts fall back on Book info by.
bool hasSomething(const uint8_t which) {
  if (which == layout::HIGHLIGHT) return cover_info::hasHighlight();
  if (which == layout::LAST_LINE) return cover_info::hasLastLine();
  return true;
}
}  // namespace

uint8_t shownLayout() { return shown(deckOn(), SETTINGS.coverLayout, place()); }

bool layoutInUse(const uint8_t which) { return inUse(deckOn(), SETTINGS.coverLayout, which); }

bool deckTurns() { return turns(deckOn(), SETTINGS.coverLayout); }

void noteSettings() {
  static int applied = -1;
  const int settings = SETTINGS.coverLayout | (deckOn() ? 0x100 : 0);
  if (applied >= 0 && applied != settings) place() = start(SETTINGS.coverLayout);
  applied = settings;
}

bool advance() {
  if (!deckTurns()) return false;
  const uint8_t before = shownLayout();
  place() = next(deckOn(), SETTINGS.coverLayout, place(), hasSomething);
  const uint8_t after = shownLayout();
  LOG_INF("LCD", "Cover deck: layout %u, was %u", after, before);
  return after != before;
}

void chooseLayout(const uint8_t which) { SETTINGS.coverLayout = which; }

}  // namespace cover_deck

#endif
