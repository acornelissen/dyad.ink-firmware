// dyad.ink's reader menu in groups under headings, the rare actions under More.
#include <gtest/gtest.h>

#include <utility>
#include <vector>

#include "dyadink/ReaderMenuGroups.h"

namespace {

// EpubReaderMenuActivity's MenuAction, in its order (test_reader_menu_groups.py
// checks the names), and one row upstream might add that no group names.
enum class Action {
  SELECT_CHAPTER,
  FOOTNOTES,
  TEXT_SETTINGS,
  NIGHT_MODE,
  FRONTLIGHT,
  BLUETOOTH,
  GO_TO_PERCENT,
  AUTO_PAGE_TURN,
  ROTATE_SCREEN,
  BOOKMARKS,
  SAVE_CLIPPING,
  VIEW_CLIPPINGS,
  TOGGLE_BOOKMARK,
  SCREENSHOT,
  DISPLAY_QR,
  GO_HOME,
  SYNC,
  DELETE_CACHE,
  DICTIONARY,
  COMPANION,
  SEARCH,
  PIN_PAGE,
  LOUPE,
  WORD_NOTES,
  MORE,
  NEW_UPSTREAM_ROW,
};

// EpubReaderMenuActivity::MenuItem.
struct Item {
  Action action;
  StrId labelId;
  StrId heading = StrId::STR_NONE_OPT;
};

using Heading = std::pair<size_t, StrId>;  // row index, heading above it

// The rows in the order buildMenuItems adds them, less the `absent` ones.
std::vector<Item> built(const std::vector<Action>& absent = {}) {
  static constexpr Action ORDER[] = {
      Action::SELECT_CHAPTER, Action::FOOTNOTES,      Action::BOOKMARKS,    Action::TOGGLE_BOOKMARK,
      Action::SAVE_CLIPPING,  Action::VIEW_CLIPPINGS, Action::COMPANION,    Action::PIN_PAGE,
      Action::WORD_NOTES,     Action::SEARCH,         Action::LOUPE,        Action::NIGHT_MODE,
      Action::FRONTLIGHT,     Action::BLUETOOTH,      Action::DICTIONARY,   Action::ROTATE_SCREEN,
      Action::AUTO_PAGE_TURN, Action::GO_TO_PERCENT,  Action::SCREENSHOT,   Action::DISPLAY_QR,
      Action::GO_HOME,        Action::SYNC,           Action::DELETE_CACHE, Action::TEXT_SETTINGS,
  };
  std::vector<Item> items;
  for (const Action action : ORDER) {
    bool missing = false;
    for (const Action a : absent) missing = missing || a == action;
    if (!missing) items.push_back({action, action == Action::PIN_PAGE ? StrId::STR_PIN_PAGE : StrId::STR_ROW});
  }
  return items;
}

std::vector<Action> actions(const std::vector<Item>& items) {
  std::vector<Action> out;
  for (const Item& item : items) out.push_back(item.action);
  return out;
}

std::vector<Heading> headings(const std::vector<Item>& items) {
  std::vector<Heading> out;
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i].heading != StrId::STR_NONE_OPT) out.emplace_back(i, items[i].heading);
  }
  return out;
}

TEST(ReaderMenuGroups, EveryRowUnderItsHeading) {
  std::vector<Item> items = built();
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);

  // clang-format off
  const std::vector<Action> expected = {
      // Go to
      Action::SELECT_CHAPTER, Action::SEARCH, Action::BOOKMARKS, Action::VIEW_CLIPPINGS, Action::FOOTNOTES,
      Action::GO_TO_PERCENT, Action::GO_HOME,
      // This page
      Action::TOGGLE_BOOKMARK, Action::SAVE_CLIPPING, Action::DICTIONARY, Action::PIN_PAGE, Action::LOUPE,
      // Panel B
      Action::COMPANION, Action::WORD_NOTES,
      // Display
      Action::TEXT_SETTINGS, Action::NIGHT_MODE, Action::FRONTLIGHT, Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN,
      // Connect
      Action::SYNC, Action::BLUETOOTH,
      Action::MORE,
  };
  // clang-format on
  EXPECT_EQ(actions(items), expected);
  const std::vector<Heading> expectedHeadings = {
      {0, StrId::STR_GROUP_GO_TO},  {7, StrId::STR_GROUP_THIS_PAGE}, {12, StrId::STR_GROUP_PANEL_B},
      {14, StrId::STR_CAT_DISPLAY}, {19, StrId::STR_GROUP_CONNECT},
  };
  EXPECT_EQ(headings(items), expectedHeadings);
  EXPECT_EQ(actions(more), (std::vector<Action>{Action::SCREENSHOT, Action::DISPLAY_QR, Action::DELETE_CACHE}));
}

TEST(ReaderMenuGroups, RowsKeepTheirLabels) {
  std::vector<Item> items = built();
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);

  for (const Item& item : items) {
    const StrId label = item.action == Action::PIN_PAGE ? StrId::STR_PIN_PAGE
                        : item.action == Action::MORE   ? StrId::STR_MORE_ACTIONS
                                                        : StrId::STR_ROW;
    EXPECT_EQ(item.labelId, label);
  }
}

// A plain book in landscape on a board without a light: no footnotes,
// bookmarks, clippings, panel B rows, loupe, frontlight, page turner,
// dictionary or sync.
TEST(ReaderMenuGroups, AbsentRowsDoNotShow) {
  std::vector<Item> items = built({Action::FOOTNOTES, Action::BOOKMARKS, Action::VIEW_CLIPPINGS, Action::COMPANION,
                                   Action::PIN_PAGE, Action::WORD_NOTES, Action::LOUPE, Action::FRONTLIGHT,
                                   Action::BLUETOOTH, Action::DICTIONARY, Action::SYNC});
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);

  // clang-format off
  const std::vector<Action> expected = {
      // Go to
      Action::SELECT_CHAPTER, Action::SEARCH, Action::GO_TO_PERCENT, Action::GO_HOME,
      // This page
      Action::TOGGLE_BOOKMARK, Action::SAVE_CLIPPING,
      // Display
      Action::TEXT_SETTINGS, Action::NIGHT_MODE, Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN,
      Action::MORE,
  };
  // clang-format on
  EXPECT_EQ(actions(items), expected);
  // Panel B and Connect have no rows here, so no headings.
  const std::vector<Heading> expectedHeadings = {
      {0, StrId::STR_GROUP_GO_TO}, {4, StrId::STR_GROUP_THIS_PAGE}, {6, StrId::STR_CAT_DISPLAY}};
  EXPECT_EQ(headings(items), expectedHeadings);
}

// A group's heading goes to whichever of its rows comes first on this book.
TEST(ReaderMenuGroups, TheFirstRowPresentCarriesTheHeading) {
  std::vector<Item> items = built({Action::SYNC, Action::COMPANION});
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);

  const auto at = [&](const Action action) {
    for (const Item& item : items) {
      if (item.action == action) return item.heading;
    }
    return StrId::STR_ROW;  // not in the menu
  };
  EXPECT_EQ(at(Action::BLUETOOTH), StrId::STR_GROUP_CONNECT);
  EXPECT_EQ(at(Action::WORD_NOTES), StrId::STR_GROUP_PANEL_B);
  EXPECT_EQ(at(Action::SYNC), StrId::STR_ROW);
  EXPECT_EQ(at(Action::COMPANION), StrId::STR_ROW);
}

TEST(ReaderMenuGroups, EachHeadingShowsOnce) {
  std::vector<Item> items = built();
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);
  EXPECT_EQ(headings(items).size(), 5u);
  for (const Item& item : more) EXPECT_EQ(item.heading, StrId::STR_NONE_OPT);
}

// A row upstream adds later shows rather than vanishing: after the groups,
// still above More.
TEST(ReaderMenuGroups, AnUnnamedRowStaysBeforeMore) {
  std::vector<Item> items = built();
  items.push_back({Action::NEW_UPSTREAM_ROW, StrId::STR_ROW});
  std::vector<Item> more;
  reader_menu_groups::arrange(items, more);

  ASSERT_GE(items.size(), 2u);
  EXPECT_EQ(items[items.size() - 2].action, Action::NEW_UPSTREAM_ROW);
  EXPECT_EQ(items[items.size() - 2].heading, StrId::STR_NONE_OPT);
  EXPECT_EQ(items.back().action, Action::MORE);
  EXPECT_EQ(items.back().labelId, StrId::STR_MORE_ACTIONS);
}

TEST(ReaderMenuGroups, NoMoreRowWithoutRareRows) {
  std::vector<Item> items = built({Action::SCREENSHOT, Action::DISPLAY_QR, Action::DELETE_CACHE});
  std::vector<Item> more = {{Action::SCREENSHOT, StrId::STR_ROW}};  // left from before: cleared
  reader_menu_groups::arrange(items, more);

  EXPECT_TRUE(more.empty());
  EXPECT_EQ(items.back().action, Action::BLUETOOTH);
  for (const Item& item : items) EXPECT_NE(item.action, Action::MORE);
}

}  // namespace
