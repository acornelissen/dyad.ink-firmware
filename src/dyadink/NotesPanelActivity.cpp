#include "NotesPanelActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <I18n.h>
#include <Logging.h>
#include <Print.h>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "MappedInputManager.h"
#include "NoteText.h"
#include "activities/reader/ReaderUtils.h"

namespace {
// Feeds a streamed chapter file to a note_text::Finder and stops the stream
// once the note is complete.
class FinderSink final : public Print {
 public:
  explicit FinderSink(note_text::Finder& finder) : finder(finder) {}
  size_t write(const uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, const size_t size) override {
    if (!more) return 0;  // readItemContentsToStream stops on a short write
    more = finder.feed(reinterpret_cast<const char*>(data), size);
    return size;
  }

 private:
  note_text::Finder& finder;
  bool more = true;
};
}  // namespace

void NotesPanelActivity::onEnter() {
  Activity::onEnter();
  panelARefreshes = dual_panel::refreshCount(dual_panel::PANEL_A);
  requestUpdate();
}

const std::string& NotesPanelActivity::noteText(const size_t index) {
  auto& text = texts[index];
  if (text) return *text;
  text.emplace();
  const std::string href = notes[index].href;
  const size_t hash = href.find('#');
  if (!epub || hash == std::string::npos || hash + 1 >= href.size()) return *text;
  const int spine = hash == 0 ? spineIndex : epub->resolveHrefToSpineIndex(href);
  if (spine < 0 || spine >= epub->getSpineItemsCount()) return *text;
  note_text::Finder finder(href.substr(hash + 1));
  FinderSink sink(finder);
  const auto started = millis();
  epub->readItemContentsToStream(epub->getSpineItem(spine).href, sink, 1024, true);
  *text = finder.text();
  LOG_DBG("NOTE", "Note %s: %u bytes in %lums", notes[index].number, static_cast<unsigned>(text->size()),
          millis() - started);
  return *text;
}

void NotesPanelActivity::loop() {
  // Something else drew on panel A (the quick panel, opened over the notes and
  // closed): back to the spread, which the reader redraws whole.
  // The footnote button that opened the notes closes them, as it returns
  // from a followed link in the reader.
  const bool footnoteButton = mappedInput.homeButtonAction() == HomeButtonAction::Footnotes ||
                              (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FOOTNOTES &&
                               mappedInput.wasReleased(MappedInputManager::Button::Power));
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) || footnoteButton ||
      dual_panel::refreshCount(dual_panel::PANEL_A) != panelARefreshes) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    ActivityResult result;
    result.data = FootnoteResult{notes[current].href};
    setResult(std::move(result));
    finish();
    return;
  }
  const auto turn = ReaderUtils::detectPageTurn(mappedInput);
  if (turn.next && current + 1 < notes.size()) {
    ++current;
    requestUpdate();
  } else if (turn.prev && current > 0) {
    --current;
    requestUpdate();
  }
}

void NotesPanelActivity::render(RenderLock&&) {
  if (notes.empty()) return;
  dual_panel::setHints(tr(STR_NOTE_GO_TO), current > 0 ? tr(STR_NOTE_PREVIOUS) : "",
                       current + 1 < notes.size() ? tr(STR_NOTE_NEXT) : "");
  const std::string heading = std::string(tr(STR_NOTE_HEADING)) + " " + notes[current].number;
  // Which note of how many, a single note too.
  const std::string position =
      std::to_string(current + 1) + " " + tr(STR_NOTE_POSITION) + " " + std::to_string(notes.size());
  dual_panel::showNote(heading, position, noteText(current));
}

#endif
