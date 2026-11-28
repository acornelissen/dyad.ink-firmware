#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <memory>
#include <string>

#include "CoverWord.h"

// dip-q1f.30: the lid opened on a looked-up word on the cover display. Panel
// B shows its meaning and the sentence it was met in beside the first page,
// until the page turns.
namespace wake_word {

// At boot, once the settings are loaded and before the cover draws anything:
// whether this is a deep-sleep wake by the lid opening, with the EPUB reader
// about to resume `readerPath` (empty when it will not), on a word the cover
// shows.
void noteBoot(const std::string& readerPath);

// For the reader as it opens: the word's record, read from the card, or null
// when none is due. Only the first call after such a wake returns one.
std::unique_ptr<cover_word::Entry> take();

}  // namespace wake_word

#endif
