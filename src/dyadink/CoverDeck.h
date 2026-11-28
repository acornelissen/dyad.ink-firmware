#pragma once

#include <cstdint>
#include <iterator>

// dip-q1f.36: the rotating deck. With the setting on, the cover display moves
// to the next layout of a fixed deck each time the lid closes on the awake
// reader, and shows it until the next close. The place is kept in RTC memory,
// which a power-on leaves as noise and a brown-out may corrupt, so every read
// is checked against the layout setting it was kept for.
namespace cover_deck {

// CrossPointSettings::COVER_LAYOUT's values, checked against it in CoverDeckPlace.cpp.
namespace layout {
constexpr uint8_t COVER_CLOCK = 0;
constexpr uint8_t COVER_ONLY = 1;
constexpr uint8_t CUSTOM = 2;
constexpr uint8_t CLOCK_LARGE = 3;
constexpr uint8_t BOOK_INFO = 4;
constexpr uint8_t HIGHLIGHT = 5;
constexpr uint8_t IF_FOUND = 6;
constexpr uint8_t LAST_LINE = 7;
constexpr uint8_t LITERARY_CLOCK = 8;  // not in the deck
constexpr uint8_t WORD = 9;            // not in the deck
}  // namespace layout

// The layouts about the open book, in the order they come. The cover's slot
// shows the cover variant the reader chose, Cover and clock unless it is
// Cover only. Not in it: Large clock (the ULP draws its whole page, in
// another clock mode), Custom image, and If found (its contact details stay).
constexpr uint8_t DECK[] = {layout::COVER_CLOCK, layout::BOOK_INFO, layout::HIGHLIGHT, layout::LAST_LINE};
constexpr uint8_t SLOTS = static_cast<uint8_t>(std::size(DECK));

// Slot `slot`'s layout for the chosen layout `chosen`.
constexpr uint8_t inSlot(const uint8_t slot, const uint8_t chosen) {
  return DECK[slot] == layout::COVER_CLOCK && chosen == layout::COVER_ONLY ? layout::COVER_ONLY : DECK[slot];
}

// The slot of `which` in the deck for the chosen layout `chosen`, or SLOTS
// when the deck does not hold it.
constexpr uint8_t slotOf(const uint8_t which, const uint8_t chosen) {
  for (uint8_t slot = 0; slot < SLOTS; ++slot) {
    if (inSlot(slot, chosen) == which) return slot;
  }
  return SLOTS;
}

// The deck turns with the setting on and a chosen layout it holds.
constexpr bool turns(const bool on, const uint8_t chosen) { return on && slotOf(chosen, chosen) < SLOTS; }

// The place, as kept in RTC memory. It names the layout, not a slot, so a
// deck changed by an update cannot read it as another layout. Plain data:
// RTC_NOINIT memory is not initialised.
struct Place {
  uint32_t magic;
  uint8_t chosen;   // the layout setting the place was kept for
  uint8_t showing;  // the layout shown
  uint8_t fresh;    // 1 from a start until the first close, which keeps the layout
};
constexpr uint32_t PLACE_MAGIC = 0x4445434B;  // 'DECK'

// The place a change to the layout setting or the deck's starts at: on the
// chosen layout, kept by the next close.
constexpr Place start(const uint8_t chosen) { return Place{PLACE_MAGIC, chosen, chosen, 1}; }

// A place kept whole, for this chosen layout, on a layout of its deck.
constexpr bool trusted(const Place& place, const uint8_t chosen) {
  return place.magic == PLACE_MAGIC && place.chosen == chosen && place.fresh <= 1 &&
         slotOf(place.showing, chosen) < SLOTS;
}

// The layout the cover shows: the chosen one, unless the deck turns from a
// place it can trust.
constexpr uint8_t shown(const bool on, const uint8_t chosen, const Place& place) {
  if (!turns(on, chosen) || !trusted(place, chosen)) return chosen;
  return place.showing;
}

// Whether `which` can be on show before the next close, so what it draws
// from (a highlight, the last line, the pace) is kept: chosen, or in a deck
// that turns.
constexpr bool inUse(const bool on, const uint8_t chosen, const uint8_t which) {
  return which == chosen || (turns(on, chosen) && slotOf(which, chosen) < SLOTS);
}

// Whether a layout has something of its own to show at this close.
using HasSomething = bool (*)(uint8_t which);

// The place after a close: the next layout, round the deck, that has
// something to show; the same one when no other has. The first close from a
// start keeps the chosen layout, as does one from a place it cannot trust
// (noise after a power-on). With the deck not turning, the start.
inline Place next(const bool on, const uint8_t chosen, const Place& place, const HasSomething has) {
  if (!turns(on, chosen)) return start(chosen);
  if (!trusted(place, chosen) || place.fresh != 0) return Place{PLACE_MAGIC, chosen, chosen, 0};
  const uint8_t from = slotOf(place.showing, chosen);
  for (uint8_t step = 1; step < SLOTS; ++step) {
    const uint8_t slot = static_cast<uint8_t>((from + step) % SLOTS);
    if (has(inSlot(slot, chosen))) return Place{PLACE_MAGIC, chosen, inSlot(slot, chosen), 0};
  }
  return Place{PLACE_MAGIC, chosen, place.showing, 0};
}

}  // namespace cover_deck
