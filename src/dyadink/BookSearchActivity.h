#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <Epub.h>
#include <GfxRenderer.h>

#include <memory>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"

class MappedInputManager;

// dip-q1f.31: searching inside the open book. The keyboard takes a word or a
// phrase; the hits list on panel A as the scan finds them, from the reader's
// place onward, and panel B shows the focused hit's passage. SELECT finishes
// with a ProgressChangeResult for the reader; MENU cancels. The last search
// is kept while the board is awake, so opening Search again in the same book
// shows it.
class BookSearchActivity final : public UiListActivity {
 public:
  // `spineIndex` and `visibleTextOffset`: the reader's place, where the scan starts.
  BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub,
                     int spineIndex, uint32_t visibleTextOffset);

  void onEnter() override;
  void render(RenderLock&& lock) override;

 private:
  enum class State : uint8_t { Asking, Scanning, Paused, Done };
  // The rows after the hits.
  enum class Row : uint8_t { Hit, Searching, FindMore, NewSearch };

  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  bool handleCustomInput() override;
  void onBackButton() override;
  // No idle clock drop or light sleep between the chapters of a scan.
  bool skipLoopDelay() override { return state == State::Scanning; }

  Row rowAt(int index) const;
  void askPhrase();
  void startSearch(const std::string& phrase);
  void beginPage();
  void scanChapter();
  void stopScan();
  void rebuildRows();
  void cancel();

  std::shared_ptr<Epub> epub;
  int startSpine;
  uint32_t startOffset;
  State state = State::Asking;
  bool asked = false;        // the keyboard has been opened for State::Asking
  bool armed = false;        // the key that started the scan is up, so a key now stops it
  bool swallowKeys = false;  // the key that stopped the scan is still down
  size_t pageLimit = 0;      // hits at which this scan pauses
  unsigned long lastDrawMs = 0;
  std::string searchingLabel;
  std::vector<freeink::ui::ListItem> rowItems;
};

#endif
