// dip-q1f.36: the rotating deck's place and the layout it shows.
#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <vector>

#include "dyadink/CoverDeck.h"

namespace {
using cover_deck::Place;
using cover_deck::PLACE_MAGIC;
using cover_deck::SLOTS;
namespace layout = cover_deck::layout;

// Which layouts have something to show at this close, for HasSomething.
uint32_t withSomething = 0;
bool has(const uint8_t which) { return (withSomething >> which & 1u) != 0; }
void allHave() { withSomething = 0xFFu; }
void onlyHave(std::initializer_list<uint8_t> layouts) {
  withSomething = 0;
  for (const uint8_t l : layouts) withSomething |= 1u << l;
}

// The layouts shown after each of `count` closes, from the start.
std::vector<uint8_t> closes(const uint8_t chosen, const int count, const bool on = true) {
  std::vector<uint8_t> out;
  Place place = cover_deck::start(chosen);
  for (int i = 0; i < count; ++i) {
    place = cover_deck::next(on, chosen, place, has);
    out.push_back(cover_deck::shown(on, chosen, place));
  }
  return out;
}

constexpr uint8_t ALL_LAYOUTS[] = {layout::COVER_CLOCK, layout::COVER_ONLY, layout::CUSTOM,   layout::CLOCK_LARGE,
                                   layout::BOOK_INFO,   layout::HIGHLIGHT,  layout::IF_FOUND, layout::LAST_LINE};
}  // namespace

TEST(CoverDeck, OffShowsTheChosenLayoutWhateverThePlace) {
  allHave();
  for (const uint8_t chosen : ALL_LAYOUTS) {
    EXPECT_EQ(closes(chosen, 5, false), (std::vector<uint8_t>(5, chosen)));
    // A place a deck left behind before it was switched off.
    EXPECT_EQ(cover_deck::shown(false, chosen, Place{PLACE_MAGIC, chosen, layout::BOOK_INFO, 0}), chosen);
  }
}

TEST(CoverDeck, StartsAtTheChosenLayout) {
  for (const uint8_t chosen :
       {layout::COVER_CLOCK, layout::COVER_ONLY, layout::BOOK_INFO, layout::HIGHLIGHT, layout::LAST_LINE}) {
    EXPECT_EQ(cover_deck::shown(true, chosen, cover_deck::start(chosen)), chosen);
  }
}

TEST(CoverDeck, TheFirstCloseFromAStartKeepsTheChosenLayout) {
  allHave();
  const Place first = cover_deck::next(true, layout::BOOK_INFO, cover_deck::start(layout::BOOK_INFO), has);
  EXPECT_EQ(cover_deck::shown(true, layout::BOOK_INFO, first), layout::BOOK_INFO);
  EXPECT_EQ(cover_deck::shown(true, layout::BOOK_INFO, cover_deck::next(true, layout::BOOK_INFO, first, has)),
            layout::HIGHLIGHT);
}

TEST(CoverDeck, TurnsInOrderAndWrapsAround) {
  allHave();
  EXPECT_EQ(closes(layout::COVER_CLOCK, 6),
            (std::vector<uint8_t>{layout::COVER_CLOCK, layout::BOOK_INFO, layout::HIGHLIGHT, layout::LAST_LINE,
                                  layout::COVER_CLOCK, layout::BOOK_INFO}));
}

TEST(CoverDeck, StartsFromAChosenLayoutInsideTheDeck) {
  allHave();
  EXPECT_EQ(closes(layout::HIGHLIGHT, 4),
            (std::vector<uint8_t>{layout::HIGHLIGHT, layout::LAST_LINE, layout::COVER_CLOCK, layout::BOOK_INFO}));
  EXPECT_EQ(closes(layout::LAST_LINE, 3),
            (std::vector<uint8_t>{layout::LAST_LINE, layout::COVER_CLOCK, layout::BOOK_INFO}));
}

TEST(CoverDeck, CoverOnlyIsTheCoverItShows) {
  allHave();
  EXPECT_EQ(closes(layout::COVER_ONLY, 5),
            (std::vector<uint8_t>{layout::COVER_ONLY, layout::BOOK_INFO, layout::HIGHLIGHT, layout::LAST_LINE,
                                  layout::COVER_ONLY}));
  // From another chosen layout, the cover is Cover and clock.
  EXPECT_EQ(closes(layout::BOOK_INFO, 4).back(), layout::COVER_CLOCK);
}

TEST(CoverDeck, SkipsALayoutWithNothingToShow) {
  onlyHave({layout::COVER_CLOCK, layout::BOOK_INFO, layout::LAST_LINE});  // no highlight
  EXPECT_EQ(closes(layout::COVER_CLOCK, 4),
            (std::vector<uint8_t>{layout::COVER_CLOCK, layout::BOOK_INFO, layout::LAST_LINE, layout::COVER_CLOCK}));
  onlyHave({layout::COVER_CLOCK, layout::BOOK_INFO, layout::HIGHLIGHT});  // no last line
  EXPECT_EQ(closes(layout::COVER_CLOCK, 4),
            (std::vector<uint8_t>{layout::COVER_CLOCK, layout::BOOK_INFO, layout::HIGHLIGHT, layout::COVER_CLOCK}));
  onlyHave({layout::COVER_CLOCK, layout::BOOK_INFO});  // neither
  EXPECT_EQ(closes(layout::COVER_CLOCK, 4),
            (std::vector<uint8_t>{layout::COVER_CLOCK, layout::BOOK_INFO, layout::COVER_CLOCK, layout::BOOK_INFO}));
}

TEST(CoverDeck, StaysOnTheCoverWhenNothingElseHasAnything) {
  onlyHave({layout::COVER_CLOCK});
  EXPECT_EQ(closes(layout::COVER_CLOCK, 3), (std::vector<uint8_t>(3, layout::COVER_CLOCK)));
  // From a chosen layout with nothing either: kept once, then the cover.
  EXPECT_EQ(closes(layout::HIGHLIGHT, 3),
            (std::vector<uint8_t>{layout::HIGHLIGHT, layout::COVER_CLOCK, layout::COVER_CLOCK}));
}

TEST(CoverDeck, AChosenLayoutOutsideTheDeckNeverTurns) {
  allHave();
  for (const uint8_t chosen :
       {layout::CUSTOM, layout::CLOCK_LARGE, layout::IF_FOUND, layout::LITERARY_CLOCK, layout::WORD}) {
    EXPECT_FALSE(cover_deck::turns(true, chosen));
    EXPECT_EQ(closes(chosen, 4), (std::vector<uint8_t>(4, chosen)));
  }
}

TEST(CoverDeck, ASettingsChangeStartsAgainAtTheChosenLayout) {
  allHave();
  Place place = cover_deck::start(layout::COVER_CLOCK);
  for (int i = 0; i < 3; ++i) place = cover_deck::next(true, layout::COVER_CLOCK, place, has);
  ASSERT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, place), layout::HIGHLIGHT);
  // A place kept for another layout setting (changed off the device) is not
  // this one's.
  EXPECT_EQ(cover_deck::shown(true, layout::BOOK_INFO, place), layout::BOOK_INFO);
  EXPECT_EQ(cover_deck::shown(true, layout::LAST_LINE, place), layout::LAST_LINE);
  // The reset the firmware makes on a change: the chosen layout, kept by the
  // next close, then on round the deck.
  place = cover_deck::start(layout::LAST_LINE);
  EXPECT_EQ(cover_deck::shown(true, layout::LAST_LINE, place), layout::LAST_LINE);
  place = cover_deck::next(true, layout::LAST_LINE, place, has);
  EXPECT_EQ(cover_deck::shown(true, layout::LAST_LINE, place), layout::LAST_LINE);
  place = cover_deck::next(true, layout::LAST_LINE, place, has);
  EXPECT_EQ(cover_deck::shown(true, layout::LAST_LINE, place), layout::COVER_CLOCK);
}

TEST(CoverDeck, AnUntrustedPlaceFallsBackOnTheChosenLayout) {
  allHave();
  const Place outsideDeck{PLACE_MAGIC, layout::COVER_CLOCK, layout::IF_FOUND, 0};
  const Place otherCover{PLACE_MAGIC, layout::COVER_CLOCK, layout::COVER_ONLY, 0};  // not this deck's cover
  const Place noise{PLACE_MAGIC, layout::COVER_CLOCK, 0xFF, 0};
  const Place noiseFlag{PLACE_MAGIC, layout::COVER_CLOCK, layout::HIGHLIGHT, 0x5A};
  const Place noMagic{0x12345678, layout::COVER_CLOCK, layout::BOOK_INFO, 0};
  const Place noiseChosen{PLACE_MAGIC, 0xC3, layout::BOOK_INFO, 0};
  for (const Place& place : {outsideDeck, otherCover, noise, noiseFlag, noMagic, noiseChosen}) {
    EXPECT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, place), layout::COVER_CLOCK);
    EXPECT_EQ(cover_deck::shown(true, layout::BOOK_INFO, place), layout::BOOK_INFO);
    // The next close keeps the chosen layout, as after a start; then on.
    const Place first = cover_deck::next(true, layout::COVER_CLOCK, place, has);
    EXPECT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, first), layout::COVER_CLOCK);
    EXPECT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, cover_deck::next(true, layout::COVER_CLOCK, first, has)),
              layout::BOOK_INFO);
  }
}

TEST(CoverDeck, ThePlaceNamesItsLayoutNotASlot) {
  allHave();
  // Kept as Last line read: it shows Last line read, and goes on from it.
  const Place kept{PLACE_MAGIC, layout::COVER_CLOCK, layout::LAST_LINE, 0};
  EXPECT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, kept), layout::LAST_LINE);
  EXPECT_EQ(cover_deck::shown(true, layout::COVER_CLOCK, cover_deck::next(true, layout::COVER_CLOCK, kept, has)),
            layout::COVER_CLOCK);
  EXPECT_EQ(sizeof(Place), 8u);  // RTC memory, as before
}

TEST(CoverDeck, WhatADeckThatTurnsKeepsInUse) {
  for (const uint8_t which : {layout::COVER_CLOCK, layout::BOOK_INFO, layout::HIGHLIGHT, layout::LAST_LINE}) {
    EXPECT_TRUE(cover_deck::inUse(true, layout::COVER_CLOCK, which));
  }
  EXPECT_FALSE(cover_deck::inUse(true, layout::COVER_CLOCK, layout::IF_FOUND));
  EXPECT_FALSE(cover_deck::inUse(true, layout::COVER_CLOCK, layout::CLOCK_LARGE));
  EXPECT_FALSE(cover_deck::inUse(true, layout::COVER_CLOCK, layout::CUSTOM));
  EXPECT_FALSE(cover_deck::inUse(true, layout::COVER_CLOCK, layout::COVER_ONLY));
  EXPECT_TRUE(cover_deck::inUse(true, layout::COVER_ONLY, layout::COVER_ONLY));
  // Off, or chosen outside the deck: only the chosen layout.
  EXPECT_FALSE(cover_deck::inUse(false, layout::COVER_CLOCK, layout::HIGHLIGHT));
  EXPECT_TRUE(cover_deck::inUse(false, layout::HIGHLIGHT, layout::HIGHLIGHT));
  EXPECT_FALSE(cover_deck::inUse(true, layout::IF_FOUND, layout::LAST_LINE));
  EXPECT_TRUE(cover_deck::inUse(true, layout::IF_FOUND, layout::IF_FOUND));
}

TEST(CoverDeck, TheDeckHoldsEachLayoutOnce) {
  for (uint8_t slot = 0; slot < SLOTS; ++slot) {
    EXPECT_EQ(cover_deck::slotOf(cover_deck::DECK[slot], layout::COVER_CLOCK), slot);
  }
}
