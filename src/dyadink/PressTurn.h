#pragma once

#include <cstdint>
#include <memory>

#include "dyadink/SpreadLayout.h"
#include "util/PageTurn.h"

// dip-7cg.76.4: with a long press set (chapter skip), a page key turns when it
// comes up, for only then is it known not to be a hold or half of a chord.
// The turn's card reads need not wait for that. As the key goes down, the pages
// the turn would show are loaded and their glyphs warmed; the release turns as
// before and its render takes them. Nothing shown, saved or counted changes
// before the release, and a press that becomes a hold, a chord or meets another
// key leaves only warm caches.
namespace press_turn {

// One loop frame's keys, as the reader sees them.
struct Keys {
  uint8_t held = 0;          // keys down now, any key
  int8_t turn = 0;           // the keys down turn forward (+1), back (-1), or neither (0)
  bool pressed = false;      // a key went down this frame
  unsigned long heldMs = 0;  // how long the press has been down
};

enum class Step : uint8_t {
  None,
  // Have the turn's pages ready. Asked again each frame of the press: a busy
  // render can stop one try, and a render in between frees what was loaded.
  Prepare,
  // The press will not turn: free what was loaded for it.
  Drop,
};

// Follows each press of the reader's keys. A press is prepared when a page key
// goes down alone, and dropped when a second key joins it (a chord or any
// other key), when it is held to `holdMs` (the long press) or when the reader
// stops allowing it. Its release keeps what was loaded: the turn's render
// takes it. One that is not prepared as it goes down is not prepared later.
class Tracker {
 public:
  // `allowed`: the reader turns on release and shows a page with nothing over it.
  Step update(const Keys& keys, const unsigned long holdMs, const bool allowed) {
    if (keys.held == 0) {
      turn = 0;
      spent = false;
      return Step::None;
    }
    const bool alone = keys.held == 1 && keys.heldMs < holdMs && allowed;
    if (turn != 0) {
      if (alone && keys.turn == turn) return Step::Prepare;
      turn = 0;
      spent = true;
      return Step::Drop;
    }
    if (!spent && keys.pressed && alone && keys.turn != 0) {
      turn = keys.turn;
      return Step::Prepare;
    }
    spent = true;
    return Step::None;
  }

  bool forward() const { return turn > 0; }

 private:
  int8_t turn = 0;     // the press being prepared, 0 for none
  bool spent = false;  // a press not prepared: nothing until every key is up
};

// How the reader shows the chapter's pages.
enum class Layout : uint8_t {
  Single,     // one page
  Spread,     // whole spreads: two pages a turn
  Staggered,  // a spread, one page a turn
  Companion,  // one page, panel B held (the companion, a pinned page or Word notes)
};

struct Pages {
  int count = 0;
  int index[2] = {-1, -1};
};

// The pages the render after a turn from `page` draws, as EpubReaderActivity's
// pageTurn() and prepareSpread() would have it. None when the turn leaves the
// chapter (another section is loaded then) or reaches pages not laid out yet.
constexpr Pages pagesAfterTurn(const bool forward, const uint16_t page, const uint16_t pageCount,
                               const bool morePagesFollow, const Layout layout) {
  Pages pages;
  const auto add = [&pages, pageCount](const int index) {
    if (index < 0 || index >= pageCount) return;
    if (pages.count > 0 && pages.index[0] == index) return;
    pages.index[pages.count++] = index;
  };
  if (layout == Layout::Spread) {
    const uint16_t left = spread::leftPageOf(page);
    if (forward ? !spread::forwardStaysInSection(page, pageCount, morePagesFollow, false)
                : !spread::backwardStaysInSection(page, false)) {
      return pages;
    }
    const auto shown = spread::shownPages(static_cast<uint16_t>(forward ? left + 2 : left - 2), pageCount, false);
    add(shown.a);
    add(shown.b);
    return pages;
  }
  // The other layouts move one page a turn.
  bool stays = page > 0;
  if (forward) {
    stays = layout == Layout::Single ? page_turn::forwardStaysInSection(page, pageCount, morePagesFollow)
                                     : spread::forwardStaysInSection(page, pageCount, morePagesFollow, true);
  }
  if (!stays) return pages;
  const auto next = static_cast<uint16_t>(forward ? page + 1 : page - 1);
  if (layout == Layout::Staggered) {
    const auto shown = spread::shownPages(next, pageCount, true);
    add(shown.a);
    add(shown.b);
  } else {
    add(next);
  }
  return pages;
}

// The pages loaded for a press, kept for the render that turns. Each is keyed
// by the section it came from (its serial, new for every layout) and its
// index, so a render can only take the very page it would load from the card.
template <typename PageT>
class Prepared {
 public:
  static constexpr int SIZE = 2;  // a spread's two pages

  // Page `index` of section `serial` was loaded, or tried: a page the card
  // would not give is not asked for again in every frame.
  bool has(const uint32_t serial, const int index) const {
    for (const auto& e : entries) {
      if (e.used && e.serial == serial && e.index == index) return true;
    }
    return false;
  }

  // Frees every page but those of `serial` among `pages`.
  void keepOnly(const uint32_t serial, const Pages& pages) {
    for (auto& e : entries) {
      if (!e.used) continue;
      bool wanted = false;
      for (int i = 0; i < pages.count; ++i) wanted = wanted || (e.serial == serial && e.index == pages.index[i]);
      if (!wanted) e = Entry{};
    }
  }

  // `page` may be null: tried, and the card gave nothing.
  void put(const uint32_t serial, const int index, std::unique_ptr<PageT> page) {
    Entry* slot = &entries[SIZE - 1];
    for (auto& e : entries) {
      if (!e.used || (e.serial == serial && e.index == index)) {
        slot = &e;
        break;
      }
    }
    *slot = Entry{true, serial, index, std::move(page)};
  }

  // The page if it was loaded for this section, else null; either way the
  // entry is gone.
  std::unique_ptr<PageT> take(const uint32_t serial, const int index) {
    for (auto& e : entries) {
      if (e.used && e.serial == serial && e.index == index) {
        auto page = std::move(e.page);
        e = Entry{};
        return page;
      }
    }
    return nullptr;
  }

  void clear() {
    for (auto& e : entries) e = Entry{};
  }

  int held() const {
    int n = 0;
    for (const auto& e : entries) n += e.page != nullptr;
    return n;
  }

 private:
  struct Entry {
    bool used = false;
    uint32_t serial = 0;
    int index = -1;
    std::unique_ptr<PageT> page;
  };
  Entry entries[SIZE];
};

}  // namespace press_turn
