#include "SettingGroups.h"

#if FREEINK_DEVICE_DYADINK

#include <algorithm>
#include <cstring>
#include <iterator>

#include "activities/settings/SettingsActivity.h"

namespace setting_groups {

namespace {
// dip-7cg.52: Display on dyad.ink in groups, each under a heading, in this
// order; a setting not listed joins the last group.
struct DisplayGroup {
  StrId heading;
  const char* const* keys;
  size_t count;
};
constexpr const char* LIGHT_KEYS[] = {"\x01frontlight", "frontlightRestoreOnWake", "eveningWarmth"};
constexpr const char* SLEEP_KEYS[] = {"sleepTimeoutMinutes", "sleepScreen", "sleepScreenCoverMode",
                                      "sleepScreenCoverFilter", "quickResumeSleepScreen"};
constexpr const char* PAGE_KEYS[] = {"spreadTurns",         "refreshFrequency", "spreadCleanup",
                                     "fadingFix",           "screenInverted",   "tallMode",
                                     "chapterEdgeProgress", "chapterEndCard",   "comicPageOrder"};
constexpr const char* COVER_KEYS[] = {
    "coverLayout",      "coverDeck",           "\x02coverPet",     "coverShowClock",
    "coverShowMoon",    "coverShowProgress",   "coverShowBattery", "coverShowCharging",
    "coverBatteryDays", "coverChargingScreen", "coverColophon",    "coverDust",
    "coverReveal",      "coverFlourish",       "coverShowGoal",    "readingGoalMinutes"};
constexpr const char* LOOK_KEYS[] = {"uiTheme", "buttonHints", "hideBatteryPercentage"};
constexpr DisplayGroup DISPLAY_GROUPS[] = {
    {StrId::STR_GROUP_FRONTLIGHT, LIGHT_KEYS, std::size(LIGHT_KEYS)},
    {StrId::STR_GROUP_SLEEP, SLEEP_KEYS, std::size(SLEEP_KEYS)},
    {StrId::STR_GROUP_PAGES, PAGE_KEYS, std::size(PAGE_KEYS)},
    {StrId::STR_GROUP_COVER_DISPLAY, COVER_KEYS, std::size(COVER_KEYS)},
    {StrId::STR_GROUP_APPEARANCE, LOOK_KEYS, std::size(LOOK_KEYS)},
};

// Group and place within it, as one rank.
int displayRank(const SettingInfo& s) {
  const char* key = s.action == SettingAction::FrontlightPanel ? "\x01frontlight"
                    : s.action == SettingAction::CoverPet      ? "\x02coverPet"
                                                               : s.key;
  for (size_t g = 0; g < std::size(DISPLAY_GROUPS); ++g) {
    for (size_t k = 0; key && k < DISPLAY_GROUPS[g].count; ++k) {
      if (strcmp(key, DISPLAY_GROUPS[g].keys[k]) == 0) return static_cast<int>(g * 100 + k);
    }
  }
  return static_cast<int>((std::size(DISPLAY_GROUPS) - 1) * 100 + 99);
}
}  // namespace

void arrangeDisplay(std::vector<SettingInfo>& rows, std::vector<StrId>& headings) {
  std::stable_sort(rows.begin(), rows.end(),
                   [](const SettingInfo& a, const SettingInfo& b) { return displayRank(a) < displayRank(b); });
  int lastGroup = -1;
  for (size_t i = 0; i < rows.size(); ++i) {
    const int group = displayRank(rows[i]) / 100;
    if (group != lastGroup) headings[i] = DISPLAY_GROUPS[group].heading;
    lastGroup = group;
  }
}

}  // namespace setting_groups

#endif
