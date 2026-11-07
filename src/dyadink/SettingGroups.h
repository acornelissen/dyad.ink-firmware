#pragma once

#include <BoardConfig.h>
#include <I18n.h>

#include <vector>

struct SettingInfo;

// dip-7cg.52: Display on dyad.ink in groups, each under a heading. Kept here
// so upstream's settings screen only calls it (dip-2hi.7).
namespace setting_groups {

#if FREEINK_DEVICE_DYADINK
// Sorts the Display rows into their groups, in order, and sets headings[i] to
// the heading above row i (STR_NONE_OPT elsewhere). headings is as long as rows.
void arrangeDisplay(std::vector<SettingInfo>& rows, std::vector<StrId>& headings);
#endif

}  // namespace setting_groups
