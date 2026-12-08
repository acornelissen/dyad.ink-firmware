#include "LookupPeekPanel.h"

#if FREEINK_DEVICE_DYADINK

#include <Arduino.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "KeyContact.h"
#include "LookupPeek.h"
#include "activities/reader/ClipSelectionActivity.h"
#include "fontIds.h"
#include "util/Dictionary.h"
#include "util/HtmlToPlainText.h"

namespace lookup_peek {

static_assert(HEADING_MARKER == DICTIONARY_PLAIN_HEADWORD_MARKER, "the layout bolds the dictionary's label lines");

namespace {

// What the entry's panel shows for the resting selection.
struct Entry {
  const char* heading;      // the headword, or the selection; may be empty
  bool headingIsWord;       // a headword, in bold
  const std::string* text;  // the definition as plain text, or null for `message`
  const char* message;
};

// Word notes' margins and line spacing, in whichever orientation the reader is held.
void drawEntry(GfxRenderer& r, const void* context) {
  const auto& entry = *static_cast<const Entry*>(context);
  constexpr int SIDE = 36;
  const int width = r.getScreenWidth();
  const int textWidth = width - 2 * SIDE;
  int y = 48;
  if (entry.heading && entry.heading[0] != '\0') {
    // One line: a long selection is cut before it is fitted, and its paragraph breaks become spaces.
    const std::string_view full(entry.heading);
    std::string heading(full.substr(0, utf8Prefix(full, MAX_TOKEN_BYTES)));
    std::replace(heading.begin(), heading.end(), '\n', ' ');
    const auto style = entry.headingIsWord ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    r.drawText(UI_12_FONT_ID, SIDE, y, r.truncatedText(UI_12_FONT_ID, heading.c_str(), textWidth, style).c_str(), true,
               style);
    y += 48;
  }
  const int lineHeight = r.getLineHeight(UI_10_FONT_ID);
  const int room = (r.getScreenHeight() - 40 - y) / lineHeight;
  if (!entry.text) {
    for (const auto& line : r.wrappedText(UI_10_FONT_ID, entry.message, textWidth, std::max(1, room))) {
      r.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
      y += lineHeight;
    }
    return;
  }
  const auto layout = layOut(
      *entry.text, textWidth, r.getSpaceWidth(UI_10_FONT_ID), room, [&r](const std::string_view run, const bool bold) {
        // Runs are at most MAX_TOKEN_BYTES: measured without a heap copy.
        char buffer[MAX_TOKEN_BYTES + 1];
        const size_t length = std::min(run.size(), MAX_TOKEN_BYTES);
        memcpy(buffer, run.data(), length);
        buffer[length] = '\0';
        return r.getTextWidth(UI_10_FONT_ID, buffer, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      });
  for (size_t i = 0; i < layout.lines.size(); ++i) {
    const Line& line = layout.lines[i];
    if (line.gapBefore) y += lineHeight / 2;
    const auto style = line.bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    std::string text(line.text);
    if (layout.cut && i + 1 == layout.lines.size()) {
      text = r.truncatedText(UI_10_FONT_ID, (text + " \xE2\x80\xA6").c_str(), textWidth, style);
    }
    r.drawText(UI_10_FONT_ID, SIDE, y, text.c_str(), true, style);
    y += lineHeight;
  }
}

const char* messageFor(const Dictionary::LookupResult result) {
  switch (result) {
    case Dictionary::LookupResult::LowMemory:
      return tr(STR_DICT_LOW_MEMORY);
    case Dictionary::LookupResult::ReadError:
      return tr(STR_DICT_READ_FAILED);
    case Dictionary::LookupResult::Decompress:
      return tr(STR_DICT_DECOMPRESS_ERROR);
    case Dictionary::LookupResult::Found:
    case Dictionary::LookupResult::NotFound:
      break;
  }
  return tr(STR_DICT_NOT_FOUND);
}

class Watcher final : public ClipSelectionActivity::SelectionWatcher {
 public:
  Watcher(const GfxRenderer::Orientation orientation, const int firstPage, const bool onSpread, const bool mirrored,
          const bool panelAShowsSpread)
      : orientation(orientation),
        firstPage(firstPage),
        onSpread(onSpread),
        mirrored(mirrored),
        panelAShowsSpread(panelAShowsSpread) {}

  void shown(const std::string&, const bool fits) override {
    plan.shown(millis(), fits);
    drop();
  }

  void resting(const std::string& text) override {
    const uint32_t now = millis();
    // Painted over since (the selection crossing onto its panel, a screen opened
    // above this one, night mode turned): show it again where it belongs now.
    if (entryOnPanel.paintedOver(dual_panel::refreshCount(dual_panel::PANEL_A),
                                 dual_panel::refreshCount(dual_panel::PANEL_B))) {
      plan.paintedOver(now);
    }
    // The rest counts once the highlight is on screen, not while its panel still refreshes.
    if (dual_panel::refreshing(panelId(selectionPanel))) plan.framePending(now);
    const Step step =
        plan.next(now, key_contact::closed(), source, dual_panel::refreshing(panelId(other(selectionPanel))));
    if (step == Step::None) return;
    // Lookups, inflating and drawing are CPU work: at full speed, not the idle clock.
    HalPowerManager::Lock powerLock;
    switch (step) {
      case Step::None:
        return;
      case Step::Open:
        open();
        return;
      case Step::LookUp:
        lookUp(text);
        return;
      case Step::Draw:
        draw(text, now);
        return;
      case Step::ShowTooLong:
        show(Entry{"", false, nullptr, tr(STR_CLIPPING_TOO_LONG)}, now);
        return;
      case Step::ShowNeedsIndex:
        show(Entry{"", false, nullptr, tr(STR_LOOKUP_PANEL_NEEDS_INDEX)}, now);
        return;
      case Step::ShowFailed:
        show(Entry{"", false, nullptr, tr(STR_DICT_ERROR)}, now);
        return;
    }
  }

  // On a spread the page goes to the panel that shows it. On panel A the screen
  // shows it as usual, and panel B keeps what it shows (the reader's page, the
  // companion, the last entry) with no hint tabs until the next entry is ready.
  bool presentFrame(const uint8_t pageOffset) override {
    const int page = firstPage + pageOffset;
    if (!routeChosen) {
      routeChosen = true;
      onSpread = onSpread && keepsSpread(mirrored, page, panelAShowsSpread);
    }
    selectionPanel = lookup_peek::selectionPanel(onSpread, mirrored, page);
    if (selectionPanel == Panel::B && dual_panel::presentOnPanelB()) return true;
    selectionPanel = Panel::A;
    dual_panel::holdPanelB();
    return false;
  }

  uint32_t msUntilTimedChange() const override {
    const bool busy = dual_panel::refreshing(dual_panel::PANEL_A) || dual_panel::refreshing(dual_panel::PANEL_B);
    const uint32_t due = plan.msUntilDue(millis(), busy);
    return due == NOTHING_DUE ? Activity::NOTHING_TIMED : due;
  }

 private:
  void open() {
    const unsigned long start = millis();
    if (!dict.open(SETTINGS.dictionaryName)) {
      source = Source::Failed;
    } else {
      // Without its index a lookup reads the whole .idx; Look up's SELECT builds it.
      source = dict.needsIndex() ? Source::NeedsIndex : Source::Ready;
    }
    LOG_DBG("LKUP", "Open: %lu ms at %u MHz (%s)", millis() - start, static_cast<unsigned>(getCpuFrequencyMhz()),
            source == Source::Ready        ? "ready"
            : source == Source::NeedsIndex ? "needs index"
                                           : "failed");
  }

  // Kept for the next pass's draw; a new selection drops it (shown()).
  void lookUp(const std::string& text) {
    const unsigned long start = millis();
    result = Dictionary::LookupResult::NotFound;
    found = dict.lookup(text.c_str(), definition, headword, &result);
    LOG_DBG("LKUP", "Lookup: %lu ms at %u MHz (result %d, %u bytes)", millis() - start,
            static_cast<unsigned>(getCpuFrequencyMhz()), static_cast<int>(result),
            static_cast<unsigned>(definition.size()));
  }

  void draw(const std::string& text, const uint32_t now) {
    const unsigned long start = millis();
    if (found && !isText) {
      // As the definition screen reads it: NULs split fields; HTML to text.
      // Once only: a draw a key put off comes back with the text.
      std::replace(definition.begin(), definition.end(), '\0', '\n');
      if (dict.definitionsAreHtml()) {
        definition = htmlToPlainText(std::move(definition), DICTIONARY_PLAIN_HEADWORD_MARKER);
      }
      isText = true;
    }
    const bool drawn = found ? show(Entry{headword.c_str(), true, &definition, nullptr}, now)
                             : show(Entry{text.c_str(), false, nullptr, messageFor(result)}, now);
    if (!drawn) return;
    drop();
    LOG_DBG("LKUP", "Draw: %lu ms at %u MHz (to text, laid out, sent to the panel)", millis() - start,
            static_cast<unsigned>(getCpuFrequencyMhz()));
  }

  static uint8_t panelId(const Panel panel) { return panel == Panel::A ? dual_panel::PANEL_A : dual_panel::PANEL_B; }

  // On the panel the selection is not on, with no hint tabs. False when it was
  // not drawn: a key went down where the refresh would block (then a later
  // pass draws it), or panel A cannot take it.
  bool show(const Entry& entry, const uint32_t now) {
    const Panel panel = other(selectionPanel);
    // In night mode the driver refreshes with the keys waiting; a key down goes first.
    if (dual_panel::refreshBlocks(panelId(panel)) && key_contact::closed()) {
      plan.deferred(now);
      return false;
    }
    if (panel == Panel::B) {
      dual_panel::showDrawnHoldingHints(orientation, &drawEntry, &entry);
    } else if (!dual_panel::showDrawnOnPanelA(&drawEntry,
                                              &entry)) {  // panel A's renderer is in the reader's orientation
      // Panel B no longer holds this screen's frame (night mode turned): the
      // entry waits for the next selection rather than draw over it.
      LOG_DBG("LKUP", "Entry not drawn: panel B does not hold the frame");
      drop();
      return false;
    }
    entryOnPanel.drew(panel, dual_panel::refreshCount(panelId(panel)));
    return true;
  }

  // Frees the last lookup's text: up to MAX_DEFINITION_BYTES.
  void drop() {
    std::string().swap(definition);
    std::string().swap(headword);
    found = false;
    isText = false;
  }

  const GfxRenderer::Orientation orientation;
  const int firstPage;           // the page the selection's first page offset is
  bool onSpread;                 // pages are picked on the panel that shows them
  const bool mirrored;           // panel B is read first
  const bool panelAShowsSpread;  // panel A shows the reader's page, nothing since
  bool routeChosen = false;      // onSpread settled by the first frame
  Panel selectionPanel = Panel::A;
  Plan plan;
  Source source = Source::Closed;
  Dictionary dict;
  // The last lookup, between its pass and the draw's.
  std::string definition;
  std::string headword;
  bool found = false;
  bool isText = false;  // `definition` turned into plain text
  Dictionary::LookupResult result = Dictionary::LookupResult::NotFound;
  EntryOnPanel entryOnPanel;
};

}  // namespace

void attach(ClipSelectionActivity& selection, const GfxRenderer& renderer, const int firstPage, const bool panelBHeld,
            const bool panelAShowsSpread) {
  if (!dual_panel::present()) return;
  // A spread shows the reader's pages on both panels; panel B holding the
  // companion, Word notes or a pinned page is not one.
  const bool onSpread = dual_panel::spreadActive(renderer) && !panelBHeld;
  auto watcher = makeUniqueNoThrow<Watcher>(renderer.getOrientation(), firstPage, onSpread,
                                            dual_panel::spreadMirrored(renderer), panelAShowsSpread);
  if (!watcher) {
    LOG_ERR("LKUP", "OOM: Look up panel (%u bytes)", static_cast<unsigned>(sizeof(Watcher)));
    return;
  }
  selection.setSelectionWatcher(std::move(watcher));
}

}  // namespace lookup_peek

#endif
