#pragma once

// dip-q1f.17: the Diptynch's page keys sit PREV above NEXT on both outer edges
// (spec ERG-01), so either hand can hold it and either half turns pages, with
// no setting. The default key layout already does that: the side keys
// (L-PREV, L-NEXT) are the page keys and the front keys (R-PREV, R-NEXT) turn
// pages too. A side layout or front remap stored earlier would undo it, so
// they are put back to the default as the settings load. `Settings` is
// CrossPointSettings; turning upside down (frontButtonFollowOrientation) is left.
namespace fixed_keys {

// True when anything was put back (the settings want saving).
template <typename Settings>
bool apply(Settings& s) {
  const bool changed = s.sideButtonLayout != Settings::PREV_NEXT || s.frontButtonBack != Settings::FRONT_HW_BACK ||
                       s.frontButtonConfirm != Settings::FRONT_HW_CONFIRM ||
                       s.frontButtonLeft != Settings::FRONT_HW_LEFT || s.frontButtonRight != Settings::FRONT_HW_RIGHT;
  s.sideButtonLayout = Settings::PREV_NEXT;
  s.frontButtonBack = Settings::FRONT_HW_BACK;
  s.frontButtonConfirm = Settings::FRONT_HW_CONFIRM;
  s.frontButtonLeft = Settings::FRONT_HW_LEFT;
  s.frontButtonRight = Settings::FRONT_HW_RIGHT;
  return changed;
}

}  // namespace fixed_keys
