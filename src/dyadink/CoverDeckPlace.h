#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>

// dip-q1f.36: the rotating deck's place (CoverDeck.h), kept in RTC memory
// through deep sleep, and the layout the cover display shows from it. Every
// reader of what the cover shows asks here; the layout setting itself is
// what the reader chose. Needs the settings loaded: the early wakes load
// them before they draw.
namespace cover_deck {

// The layout the cover display shows (CrossPointSettings::COVER_LAYOUT).
uint8_t shownLayout();

// Whether `which` can be on show before the next close: chosen, or in a
// deck that turns. What it draws from is kept while it is.
bool layoutInUse(uint8_t which);

// The deck is on and the chosen layout is one it holds.
bool deckTurns();

// Awake, on each pass: a change to the layout setting or the deck's starts
// the deck again at the chosen layout, which the next close keeps.
void noteSettings();

// At a lid close on the awake reader: the next layout with something to
// show. True when the layout shown changed.
bool advance();

// Bench only: choose `which` in memory, not saved; the next pass starts the
// deck at it.
void chooseLayout(uint8_t which);

}  // namespace cover_deck

#endif
