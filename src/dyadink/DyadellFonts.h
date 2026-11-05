#pragma once

#include <string>

// dip-7cg.55: Dyadell's own Archivo faces beside the shared UI ids (which
// dyad.ink also fills with Archivo, see main.cpp). Hashes of the generated
// headers, as lib/EpdFont/scripts/build-font-ids.sh makes the others.
#define DYADELL_LABEL_FONT_ID (1638315290)  // 7 pt 600, caps labels: tabs, breadcrumb, groups
#define DYADELL_TITLE_FONT_ID (460470464)   // 15 pt 300, header titles
static_assert(DYADELL_LABEL_FONT_ID != 0, "Font ID collision with sentinel");
static_assert(DYADELL_TITLE_FONT_ID != 0, "Font ID collision with sentinel");

// Dyadell's tracked capitals (+2 px between letters): ASCII capitals, and each
// space tripled, since tracking leaves spaces alone and words would run
// together.
constexpr int DYADELL_LABEL_TRACKING = 2;
inline std::string dyadellCaps(const std::string& text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (const char c : text) {
    if (c == ' ') {
      out += "   ";
    } else {
      out += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    }
  }
  return out;
}
