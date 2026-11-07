#pragma once

#include <BoardConfig.h>
#include <I18n.h>

#include <vector>

struct SettingInfo;

// dip-7cg.52: panel B explains the focused settings row, and the highlighted
// choice while a row's choices are open. The text is kept here, by the row's
// persisted key (by its name for an action row, which has no key), so the
// settings list stays upstream's (dip-2hi.3).
namespace setting_help {

#if FREEINK_DEVICE_DYADINK
// The row's explanation, or STR_NONE_OPT when it has none.
StrId forRow(const SettingInfo& s);
// The row's explanation as text, or nullptr when it has none.
const char* textFor(const SettingInfo& s);
// One explanation per choice, in the row's value order; empty when it has none.
std::vector<StrId> forChoices(const SettingInfo& s);
#else
inline StrId forRow(const SettingInfo&) { return StrId::STR_NONE_OPT; }
inline const char* textFor(const SettingInfo&) { return nullptr; }
inline std::vector<StrId> forChoices(const SettingInfo&) { return {}; }
#endif

}  // namespace setting_help
