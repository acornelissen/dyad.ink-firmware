#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

class ClipSelectionActivity;

// dip-q1f.28: highlighting with both hands. The left keys (L-PREV, L-NEXT)
// move the selection's first word and the right keys (R-PREV, R-NEXT) its
// last, while panel B shows the text so far.
namespace two_hand_highlight {

void attach(ClipSelectionActivity& selection);

}  // namespace two_hand_highlight

#endif
