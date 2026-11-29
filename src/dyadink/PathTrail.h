#pragma once

#include <string>

// dip-7cg.54: Browse files' path footer as a trail from the card: "Card" at the
// top level, "Card / books / Connolly" inside folders. The caller keeps the
// end in view when the trail is too wide for the line.
namespace path_trail {

inline std::string make(const std::string& cardName, const std::string& path) {
  std::string trail = cardName;
  size_t at = 0;
  while (at < path.size()) {
    const size_t slash = path.find('/', at);
    const size_t end = slash == std::string::npos ? path.size() : slash;
    if (end > at) trail += " / " + path.substr(at, end - at);
    at = end + 1;
  }
  return trail;
}

}  // namespace path_trail
