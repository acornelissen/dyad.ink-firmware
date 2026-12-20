#include "SettingHelp.h"

#if FREEINK_DEVICE_DYADINK

#include <cstring>
#include <iterator>

#include "CoverFlourish.h"
#include "activities/settings/SettingsActivity.h"

namespace setting_help {

namespace {

struct KeyHelp {
  const char* key;
  StrId help;
};

// Rows of the settings list, by their persisted key, in list order.
constexpr KeyHelp ROWS[] = {
    {"sleepScreen", StrId::STR_HELP_SLEEP_SCREEN},
    {"sleepScreenCoverMode", StrId::STR_HELP_SLEEP_COVER_MODE},
    {"sleepScreenCoverFilter", StrId::STR_HELP_SLEEP_COVER_FILTER},
    {"quickResumeSleepScreen", StrId::STR_HELP_QUICK_RESUME_TIMEOUT},
    {"hideBatteryPercentage", StrId::STR_HELP_HIDE_BATTERY},
    {"refreshFrequency", StrId::STR_HELP_REFRESH_FREQ},
    {"spreadTurns", StrId::STR_HELP_SPREAD_TURNS},
    {"tallMode", StrId::STR_HELP_TALL_MODE},
    {"buttonHints", StrId::STR_HELP_BUTTON_HINTS},
    {"chapterEdgeProgress", StrId::STR_HELP_CHAPTER_EDGE_PROGRESS},
    {"chapterEndCard", StrId::STR_HELP_CHAPTER_END_CARD},
    {"eveningWarmth", StrId::STR_HELP_EVENING_WARMTH},
    {"lidBookmarks", StrId::STR_HELP_LID_BOOKMARKS},
    {"comicPageOrder", StrId::STR_HELP_COMIC_PAGE_ORDER},
    {"spreadCleanup", StrId::STR_HELP_SPREAD_CLEANUP},
    {"uiTheme", StrId::STR_HELP_UI_THEME},
    {"fadingFix", StrId::STR_HELP_FADING_FIX},
    {"frontlightRestoreOnWake", StrId::STR_HELP_RESTORE_LIGHT_ON_WAKE},
    {"screenInverted", StrId::STR_HELP_NIGHT_MODE},
    {"fontFamily", StrId::STR_HELP_FONT_FAMILY},
    {"fontSize", StrId::STR_HELP_FONT_SIZE},
    {"lineHeight", StrId::STR_HELP_LINE_SPACING},
    {"screenMargin", StrId::STR_HELP_SCREEN_MARGIN},
    {"paragraphAlignment", StrId::STR_HELP_PARA_ALIGNMENT},
    {"embeddedStyle", StrId::STR_HELP_EMBEDDED_STYLE},
    {"hyphenationEnabled", StrId::STR_HELP_HYPHENATION},
    {"orientation", StrId::STR_HELP_ORIENTATION},
    {"textAntiAliasing", StrId::STR_HELP_TEXT_AA},
    {"imageRendering", StrId::STR_HELP_IMAGES},
    {"readerMenuStyle", StrId::STR_HELP_READER_MENU_STYLE},
    {"vocabularyHistoryEnabled", StrId::STR_HELP_SAVE_VOCABULARY},
    {"sideButtonLayout", StrId::STR_HELP_SIDE_BTN_LAYOUT},
    {"frontButtonFollowOrientation", StrId::STR_HELP_FRONT_BTN_FOLLOW},
    {"sideButtonFollowOrientation", StrId::STR_HELP_SIDE_BTN_FOLLOW},
    {"longPressButtonBehavior", StrId::STR_HELP_LONG_PRESS_BEHAVIOR},
    {"buttonChords", StrId::STR_HELP_BUTTON_CHORDS},
    {"tiltPageTurn", StrId::STR_HELP_TILT_PAGE_TURN},
    {"backShortToFileBrowser", StrId::STR_HELP_BACK_SHORT_TO_FILE_BROWSER},
    {"sleepTimeoutMinutes", StrId::STR_HELP_TIME_TO_SLEEP},
    {"showHiddenFiles", StrId::STR_HELP_SHOW_HIDDEN_FILES},
    {"libraryUseMetadata", StrId::STR_HELP_LIBRARY_USE_METADATA},
    {"removeReadBooksFromRecents", StrId::STR_HELP_REMOVE_READ_FROM_RECENTS},
    {"moveFinishedToReadFolder", StrId::STR_HELP_MOVE_FINISHED_TO_READ},
    {"frontlightBrightness", StrId::STR_HELP_BRIGHTNESS},
    {"frontlightWarmth", StrId::STR_HELP_WARMTH},
    {"frontlightOn", StrId::STR_HELP_FRONTLIGHT},
    {"statusBarTimeLeft", StrId::STR_HELP_STATUS_TIME_LEFT},
    {"clockFormat", StrId::STR_HELP_CLOCK_FORMAT},
    {"coverLayout", StrId::STR_HELP_COVER_LAYOUT},
    {"coverDeck", StrId::STR_HELP_COVER_DECK},
    {"coverShowClock", StrId::STR_HELP_COVER_SHOW_CLOCK},
    {"coverShowMoon", StrId::STR_HELP_COVER_SHOW_MOON},
    {"coverShowProgress", StrId::STR_HELP_COVER_SHOW_PROGRESS},
    {"coverShowBattery", StrId::STR_HELP_COVER_SHOW_BATTERY},
    {"coverShowCharging", StrId::STR_HELP_COVER_SHOW_CHARGING},
    {"coverBatteryDays", StrId::STR_HELP_COVER_BATTERY_DAYS},
    {"coverChargingScreen", StrId::STR_HELP_COVER_CHARGING_SCREEN},
    {"coverColophon", StrId::STR_HELP_COVER_COLOPHON},
    {"coverFlourish", StrId::STR_HELP_COVER_FLOURISH},
    {"coverDust", StrId::STR_HELP_COVER_DUST},
    {"coverReveal", StrId::STR_HELP_COVER_REVEAL},
    {"coverShowGoal", StrId::STR_HELP_COVER_SHOW_GOAL},
    {"readingGoalMinutes", StrId::STR_HELP_READING_GOAL},
    {"coverPet", StrId::STR_HELP_COVER_PET},
    {"clockTimezone", StrId::STR_HELP_TIMEZONE},
};

struct ActionHelp {
  StrId name;
  StrId help;
};

// Action rows (SettingsActivity::rebuildSettings) carry no key, so they go by
// their name.
constexpr ActionHelp ACTIONS[] = {
    {StrId::STR_FRONTLIGHT, StrId::STR_HELP_FRONTLIGHT_PANEL},
    {StrId::STR_COVER_PET, StrId::STR_HELP_COVER_PET},
    {StrId::STR_LANGUAGE, StrId::STR_HELP_LANGUAGE},
    {StrId::STR_KEYBOARD_LAYOUTS, StrId::STR_HELP_KEYBOARD_LAYOUTS},
    {StrId::STR_TEXT_SETTINGS, StrId::STR_HELP_TEXT_SETTINGS},
    {StrId::STR_MANAGE_FONTS, StrId::STR_HELP_MANAGE_FONTS},
    {StrId::STR_CLOCK, StrId::STR_HELP_CLOCK},
    {StrId::STR_CUSTOMISE_STATUS_BAR, StrId::STR_HELP_CUSTOMISE_STATUS_BAR},
    {StrId::STR_CLEAR_READING_CACHE, StrId::STR_HELP_CLEAR_READING_CACHE},
    {StrId::STR_WIFI_NETWORKS, StrId::STR_HELP_WIFI_NETWORKS},
    {StrId::STR_BT_PAGE_TURNER, StrId::STR_HELP_BT_PAGE_TURNER},
    {StrId::STR_KOREADER_SYNC, StrId::STR_HELP_SYNC},
    {StrId::STR_OPDS_SERVERS, StrId::STR_HELP_OPDS_SERVERS},
    {StrId::STR_PLUGINS, StrId::STR_HELP_PLUGINS},
    {StrId::STR_CHECK_UPDATES, StrId::STR_HELP_CHECK_UPDATES},
    {StrId::STR_SD_FIRMWARE_UPDATE, StrId::STR_HELP_SD_FIRMWARE_UPDATE},
    {StrId::STR_ABOUT, StrId::STR_HELP_ABOUT},
};

// One per sleep screen value, in CrossPointSettings' order.
constexpr StrId SLEEP_SCREEN_CHOICES[] = {
    StrId::STR_HELP_SLEEP_DARK,         StrId::STR_HELP_SLEEP_LIGHT,        StrId::STR_HELP_SLEEP_CUSTOM,
    StrId::STR_HELP_SLEEP_COVER,        StrId::STR_HELP_SLEEP_COVER_CUSTOM, StrId::STR_HELP_SLEEP_NONE,
    StrId::STR_HELP_SLEEP_QUICK_RESUME, StrId::STR_HELP_SLEEP_TRANSPARENT,  StrId::STR_HELP_SLEEP_COVER_TRANSPARENT,
};

// One per closing flourish, in cover_flourish::Kind's order (its stored values).
constexpr StrId FLOURISH_CHOICES[] = {
    StrId::STR_HELP_FLOURISH_OFF,  StrId::STR_HELP_FLOURISH_RIBBON, StrId::STR_HELP_FLOURISH_CURTAIN,
    StrId::STR_HELP_FLOURISH_IRIS, StrId::STR_HELP_FLOURISH_INK,    StrId::STR_HELP_FLOURISH_PET,
};
static_assert(std::size(FLOURISH_CHOICES) == cover_flourish::KIND_COUNT, "a help line per closing flourish");

}  // namespace

StrId forRow(const SettingInfo& s) {
  if (s.key) {
    for (const auto& row : ROWS) {
      if (std::strcmp(row.key, s.key) == 0) return row.help;
    }
    return StrId::STR_NONE_OPT;
  }
  for (const auto& action : ACTIONS) {
    if (action.name == s.nameId) return action.help;
  }
  return StrId::STR_NONE_OPT;
}

const char* textFor(const SettingInfo& s) {
  const StrId help = forRow(s);
  return help == StrId::STR_NONE_OPT ? nullptr : I18N.get(help);
}

std::vector<StrId> forChoices(const SettingInfo& s) {
  if (s.key && std::strcmp(s.key, "sleepScreen") == 0) {
    return {std::begin(SLEEP_SCREEN_CHOICES), std::end(SLEEP_SCREEN_CHOICES)};
  }
  if (s.key && std::strcmp(s.key, "coverFlourish") == 0) {
    return {std::begin(FLOURISH_CHOICES), std::end(FLOURISH_CHOICES)};
  }
  return {};
}

}  // namespace setting_help

#endif
