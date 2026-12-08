#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>

class ClipSelectionActivity;

// dip-gya: while Look up's word picker is on one panel, the other shows the
// dictionary entry for the selection once it rests, drawn in the reader's
// orientation. On a spread each page is picked on the panel that shows it;
// otherwise on panel A. `firstPage` is the picker's first page; `panelBHeld`
// that panel B holds the companion, Word notes or a pinned page; and
// `panelAShowsSpread` that panel A still shows the reader's page (not a menu,
// nor the definition screen Look up returns from). The picker owns what this
// attaches, and with it the open dictionary.
namespace lookup_peek {

void attach(ClipSelectionActivity& selection, const GfxRenderer& renderer, int firstPage, bool panelBHeld,
            bool panelAShowsSpread);

}  // namespace lookup_peek

#endif
