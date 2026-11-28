#pragma once

#include <BoardConfig.h>
#include <I18n.h>

#include <vector>

struct SettingInfo;

// dip-7cg.52: Display on dyad.ink in groups, each under a heading. Kept here
// so upstream's settings screen only calls it (dip-2hi.7).
namespace setting_groups {

// Whether Display offers upstream's UI font row. Not on dyad.ink: the font
// rebinds the main renderer's UI slots, and panel B (its own renderer) would
// keep the built-in faces, so menus and their help would not match.
constexpr bool offersUiFont() { return !FREEINK_DEVICE_DYADINK; }

// Whether Controls sorts its rows into upstream's groups (Power button, Front
// buttons, ...). Not on dyad.ink: with six keys and no touch, its few rows sit
// in one list under Controls, as they did before the groups.
constexpr bool groupsControls() { return !FREEINK_DEVICE_DYADINK; }

#if FREEINK_DEVICE_DYADINK
// Sorts the Display rows into their groups, in order, and sets headings[i] to
// the heading above row i (STR_NONE_OPT elsewhere). headings is as long as rows.
void arrangeDisplay(std::vector<SettingInfo>& rows, std::vector<StrId>& headings);
#endif

}  // namespace setting_groups
