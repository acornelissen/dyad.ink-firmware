// dyad.ink's reader menu in groups under headings, the rare actions last, under More.
#include <gtest/gtest.h>

#include <algorithm>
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
  reader_menu_groups::arrange(items);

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
      Action::TEXT_SETTINGS, Action::NIGHT_MODE, Action::FRONTLIGHT,
      // Connect
      Action::SYNC, Action::BLUETOOTH,
      // More
      Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN, Action::SCREENSHOT, Action::DISPLAY_QR, Action::DELETE_CACHE,
  };
  // clang-format on
  EXPECT_EQ(actions(items), expected);
  const std::vector<Heading> expectedHeadings = {
      {0, StrId::STR_GROUP_GO_TO},  {7, StrId::STR_GROUP_THIS_PAGE}, {12, StrId::STR_GROUP_PANEL_B},
      {14, StrId::STR_CAT_DISPLAY}, {17, StrId::STR_GROUP_CONNECT},  {19, StrId::STR_MORE_ACTIONS},
  };
  EXPECT_EQ(headings(items), expectedHeadings);
}

TEST(ReaderMenuGroups, RowsKeepTheirLabels) {
  std::vector<Item> items = built();
  reader_menu_groups::arrange(items);

  for (const Item& item : items) {
    EXPECT_EQ(item.labelId, item.action == Action::PIN_PAGE ? StrId::STR_PIN_PAGE : StrId::STR_ROW);
  }
}

// A plain book in landscape on a board without a light: no footnotes,
// bookmarks, clippings, panel B rows, loupe, frontlight, page turner,
// dictionary or sync.
TEST(ReaderMenuGroups, AbsentRowsDoNotShow) {
  std::vector<Item> items = built({Action::FOOTNOTES, Action::BOOKMARKS, Action::VIEW_CLIPPINGS, Action::COMPANION,
                                   Action::PIN_PAGE, Action::WORD_NOTES, Action::LOUPE, Action::FRONTLIGHT,
                                   Action::BLUETOOTH, Action::DICTIONARY, Action::SYNC});
  reader_menu_groups::arrange(items);

  // clang-format off
  const std::vector<Action> expected = {
      // Go to
      Action::SELECT_CHAPTER, Action::SEARCH, Action::GO_TO_PERCENT, Action::GO_HOME,
      // This page
      Action::TOGGLE_BOOKMARK, Action::SAVE_CLIPPING,
      // Display
      Action::TEXT_SETTINGS, Action::NIGHT_MODE,
      // More
      Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN, Action::SCREENSHOT, Action::DISPLAY_QR, Action::DELETE_CACHE,
  };
  // clang-format on
  EXPECT_EQ(actions(items), expected);
  // Panel B and Connect have no rows here, so no headings.
  const std::vector<Heading> expectedHeadings = {{0, StrId::STR_GROUP_GO_TO},
                                                 {4, StrId::STR_GROUP_THIS_PAGE},
                                                 {6, StrId::STR_CAT_DISPLAY},
                                                 {8, StrId::STR_MORE_ACTIONS}};
  EXPECT_EQ(headings(items), expectedHeadings);
}

// A group's heading goes to whichever of its rows comes first on this book.
TEST(ReaderMenuGroups, TheFirstRowPresentCarriesTheHeading) {
  std::vector<Item> items = built({Action::SYNC, Action::COMPANION, Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN});
  reader_menu_groups::arrange(items);

  const auto at = [&](const Action action) {
    for (const Item& item : items) {
      if (item.action == action) return item.heading;
    }
    return StrId::STR_ROW;  // not in the menu
  };
  EXPECT_EQ(at(Action::BLUETOOTH), StrId::STR_GROUP_CONNECT);
  EXPECT_EQ(at(Action::WORD_NOTES), StrId::STR_GROUP_PANEL_B);
  EXPECT_EQ(at(Action::SCREENSHOT), StrId::STR_MORE_ACTIONS);
  EXPECT_EQ(at(Action::SYNC), StrId::STR_ROW);
  EXPECT_EQ(at(Action::COMPANION), StrId::STR_ROW);
  EXPECT_EQ(at(Action::ROTATE_SCREEN), StrId::STR_ROW);
}

TEST(ReaderMenuGroups, EachHeadingShowsOnce) {
  std::vector<Item> items = built();
  reader_menu_groups::arrange(items);
  EXPECT_EQ(headings(items).size(), 6u);
}

// A row upstream adds later shows rather than vanishing: after the other
// groups, unheaded, with More still last.
TEST(ReaderMenuGroups, AnUnnamedRowStaysBeforeMore) {
  std::vector<Item> items = built();
  items.push_back({Action::NEW_UPSTREAM_ROW, StrId::STR_ROW});
  reader_menu_groups::arrange(items);

  const std::vector<Action> order = actions(items);
  const size_t row = std::find(order.begin(), order.end(), Action::NEW_UPSTREAM_ROW) - order.begin();
  ASSERT_GT(row, 0u);
  ASSERT_LT(row + 1, items.size());
  EXPECT_EQ(items[row - 1].action, Action::BLUETOOTH);
  EXPECT_EQ(items[row].heading, StrId::STR_NONE_OPT);
  EXPECT_EQ(items[row + 1].action, Action::ROTATE_SCREEN);
  EXPECT_EQ(items[row + 1].heading, StrId::STR_MORE_ACTIONS);
  EXPECT_EQ(items.back().action, Action::DELETE_CACHE);
}

TEST(ReaderMenuGroups, AnEmptyMoreGroupShowsNoHeading) {
  std::vector<Item> items = built(
      {Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN, Action::SCREENSHOT, Action::DISPLAY_QR, Action::DELETE_CACHE});
  reader_menu_groups::arrange(items);

  EXPECT_EQ(items.back().action, Action::BLUETOOTH);
  EXPECT_EQ(headings(items).size(), 5u);
  for (const Item& item : items) EXPECT_NE(item.heading, StrId::STR_MORE_ACTIONS);
}

// dip-0mv: an XTC book's menu has three rows (the chapter row only with chapters);
// they take the EPUB menu's order and headings, and Panel B, Display, Connect
// and More show none.
TEST(ReaderMenuGroups, XtcMenuWithChapters) {
  std::vector<Item> items = {
      {Action::LOUPE, StrId::STR_ROW}, {Action::SELECT_CHAPTER, StrId::STR_ROW}, {Action::GO_HOME, StrId::STR_ROW}};
  reader_menu_groups::arrange(items);

  EXPECT_EQ(actions(items), (std::vector<Action>{Action::SELECT_CHAPTER, Action::GO_HOME, Action::LOUPE}));
  EXPECT_EQ(headings(items), (std::vector<Heading>{{0, StrId::STR_GROUP_GO_TO}, {2, StrId::STR_GROUP_THIS_PAGE}}));
}

TEST(ReaderMenuGroups, XtcMenuWithoutChapters) {
  std::vector<Item> items = {{Action::LOUPE, StrId::STR_ROW}, {Action::GO_HOME, StrId::STR_ROW}};
  reader_menu_groups::arrange(items);

  EXPECT_EQ(actions(items), (std::vector<Action>{Action::GO_HOME, Action::LOUPE}));
  EXPECT_EQ(headings(items), (std::vector<Heading>{{0, StrId::STR_GROUP_GO_TO}, {1, StrId::STR_GROUP_THIS_PAGE}}));
}

}  // namespace
