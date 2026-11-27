#pragma once

#include <cstdint>

// dip-7cg.75.12: the charging screen's label sheet is rendered and written to
// the card. Doing that on every sleep costs time and a card write; the sheet
// only changes with the UI language, or with a firmware that changes the words,
// fonts or layout, so it is rebuilt only then (or when the file is gone).
namespace label_sheet {

// What the sheet was built for: the language and the firmware version.
constexpr uint32_t signature(const uint8_t language, const char* version) {
  uint32_t hash = 2166136261u;  // FNV-1a
  for (const char* c = version; *c != '\0'; ++c) hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619u;
  return (hash ^ language) * 16777619u;
}

// `builtForKnown` is false when nothing was kept (a power-on): the sheet on the
// card, if any, is of an unknown build.
inline bool needsBuild(const bool fileExists, const bool builtForKnown, const uint32_t builtFor,
                       const uint32_t wanted) {
  return !fileExists || !builtForKnown || builtFor != wanted;
}

}  // namespace label_sheet
