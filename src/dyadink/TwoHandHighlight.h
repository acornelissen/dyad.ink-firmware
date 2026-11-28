#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

class ClipSelectionActivity;

// dip-q1f.28: highlighting with both hands. The keys on the left edge move
// the selection's first word and those on the right its last, whichever way
// up the reader is held (HandleKeys.h), while panel B shows the text so far.
namespace two_hand_highlight {

void attach(ClipSelectionActivity& selection, bool upsideDown);

}  // namespace two_hand_highlight

#endif
