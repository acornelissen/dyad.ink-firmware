#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <Epub.h>
#include <Epub/FootnoteEntry.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activities/Activity.h"

// dip-q1f.3: the notes cited on the visible spread, shown on panel B while
// panel A keeps the page. PREV and NEXT step through them, SELECT (Go to)
// jumps to the note as the single-panel reader does, MENU (Back) returns to
// the spread. Panel A is never drawn on.
class NotesPanelActivity final : public Activity {
 public:
  NotesPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub, int spineIndex,
                     std::vector<FootnoteEntry> notes)
      : Activity("NotesPanel", renderer, mappedInput),
        epub(std::move(epub)),
        spineIndex(spineIndex),
        notes(std::move(notes)),
        texts(this->notes.size()) {}

 private:
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  // The note's text, read from the book on first use.
  const std::string& noteText(size_t index);

  std::shared_ptr<Epub> epub;
  const int spineIndex;
  std::vector<FootnoteEntry> notes;
  std::vector<std::optional<std::string>> texts;
  size_t current = 0;
  // Panel A's refresh count as the notes opened: the page is beside them only
  // while nothing else has drawn there (the quick panel can open over them).
  uint32_t panelARefreshes = 0;
};

#endif
