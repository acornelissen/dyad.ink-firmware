#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <I18n.h>

#include <vector>

#include "activities/UiListActivity.h"
#include "activities/reader/EpubReaderMenuActivity.h"

// dip-0mv: an XTC book's reader menu. The same list as the EPUB menu, so its
// group headings look the same (rows arranged by reader_menu_groups). Closes
// with a MenuResult whose `action` is the chosen MenuAction; Back cancels.
class XtcReaderMenuActivity final : public UiListActivity {
 public:
  using MenuAction = EpubReaderMenuActivity::MenuAction;
  using MenuItem = EpubReaderMenuActivity::MenuItem;

  // `items` are already arranged; the menu opens on `openOn`.
  XtcReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::vector<MenuItem> items,
                        int openOn);

  void onEnter() override;
  bool handleHomeGesture() override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  int listCount() const override { return static_cast<int>(items.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleButtons() override;
  void drawChrome() override;
  void closeCancelled();

  std::vector<MenuItem> items;
  std::vector<freeink::ui::ListItem> rowItems;  // built once: the rows never change
  int openOn;
};

#endif
