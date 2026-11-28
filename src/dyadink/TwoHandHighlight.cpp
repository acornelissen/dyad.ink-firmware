#include "TwoHandHighlight.h"

#if FREEINK_DEVICE_DYADINK

#include "DualPanel.h"
#include "HandleKeys.h"
#include "MappedInputManager.h"
#include "activities/reader/ClipSelectionActivity.h"

namespace two_hand_highlight {

void attach(ClipSelectionActivity& selection, const bool upsideDown) {
  // The side keys are L-PREV and L-NEXT, the front pair R-PREV and R-NEXT
  // (fixed_keys keeps the front pair unremapped).
  selection.setHandleKeys(
      handle_keys::forOrientation<ClipSelectionActivity::HandleKeys, MappedInputManager::Button>(upsideDown));
  selection.setSelectionPreview(&dual_panel::showSelection);
}

}  // namespace two_hand_highlight

#endif
