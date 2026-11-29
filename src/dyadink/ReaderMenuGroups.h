#pragma once

#include <I18n.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

// dip-7cg.52: dyad.ink's reader menu in groups, each under a heading, with the
// rarely used actions last, under More. Kept here so upstream's menu only
// calls it (dip-2hi). A template over the menu's row type, which has `action`,
// `labelId` and `heading`, so the host test can run it on a stand-in.
namespace reader_menu_groups {

// Sorts the rows into their groups, in order, and gives each group's first row
// the group's heading; a group with no rows on this book shows no heading. A
// row that no group names stays, after the other groups and before More.
template <typename Item>
void arrange(std::vector<Item>& items) {
  using Action = decltype(Item::action);
  struct Group {
    StrId heading;
    const Action* actions;
    size_t count;
  };
  // Go home last in its group, not first: the menu opens on the first row, and
  // a stray SELECT should not leave the book.
  static constexpr Action GO_TO_ROWS[] = {Action::SELECT_CHAPTER, Action::SEARCH,    Action::BOOKMARKS,
                                          Action::VIEW_CLIPPINGS, Action::FOOTNOTES, Action::GO_TO_PERCENT,
                                          Action::GO_HOME};
  static constexpr Action PAGE_ROWS[] = {Action::TOGGLE_BOOKMARK, Action::SAVE_CLIPPING, Action::DICTIONARY,
                                         Action::PIN_PAGE, Action::LOUPE};
  static constexpr Action PANEL_B_ROWS[] = {Action::COMPANION, Action::WORD_NOTES};
  static constexpr Action DISPLAY_ROWS[] = {Action::TEXT_SETTINGS, Action::NIGHT_MODE, Action::FRONTLIGHT};
  static constexpr Action CONNECT_ROWS[] = {Action::SYNC, Action::BLUETOOTH};
  static constexpr Action MORE_ROWS[] = {Action::ROTATE_SCREEN, Action::AUTO_PAGE_TURN, Action::SCREENSHOT,
                                         Action::DISPLAY_QR, Action::DELETE_CACHE};
  static constexpr Group GROUPS[] = {
      {StrId::STR_GROUP_GO_TO, GO_TO_ROWS, std::size(GO_TO_ROWS)},
      {StrId::STR_GROUP_THIS_PAGE, PAGE_ROWS, std::size(PAGE_ROWS)},
      {StrId::STR_GROUP_PANEL_B, PANEL_B_ROWS, std::size(PANEL_B_ROWS)},
      {StrId::STR_CAT_DISPLAY, DISPLAY_ROWS, std::size(DISPLAY_ROWS)},
      {StrId::STR_GROUP_CONNECT, CONNECT_ROWS, std::size(CONNECT_ROWS)},
  };
  static constexpr Group MORE_GROUP = {StrId::STR_MORE_ACTIONS, MORE_ROWS, std::size(MORE_ROWS)};

  std::vector<Item> arranged;
  arranged.reserve(items.size());
  const auto place = [&](const Group& group) {
    StrId heading = group.heading;
    for (size_t k = 0; k < group.count; ++k) {
      for (const Item& item : items) {
        if (item.action != group.actions[k]) continue;
        arranged.push_back(item);
        arranged.back().heading = heading;
        heading = StrId::STR_NONE_OPT;  // the group's later rows sit under the same heading
      }
    }
  };
  for (const Group& group : GROUPS) place(group);
  for (const Item& item : items) {
    const auto same = [&](const Item& placed) { return placed.action == item.action; };
    const bool inMore = std::find(std::begin(MORE_ROWS), std::end(MORE_ROWS), item.action) != std::end(MORE_ROWS);
    if (!inMore && std::none_of(arranged.begin(), arranged.end(), same)) arranged.push_back(item);
  }
  place(MORE_GROUP);
  items = std::move(arranged);
}

}  // namespace reader_menu_groups
