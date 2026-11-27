#pragma once

// dip-q1f.34: the jacket's faces on the host, as CoverInfo.cpp's
// buildJacketFrame gives them to jacket::plan() on the device (JACKET_TITLE_FONTS,
// JACKET_AUTHOR_FONTS): the tests measure with them and JacketPreview draws
// with them. Change this and CoverInfo.cpp together.
#include <EpdFont.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_18_bold.h>

#include <cstdint>
#include <string>

namespace jacket_host {

constexpr int TITLE_SIZES = 3;   // bold, largest first
constexpr int AUTHOR_SIZES = 2;  // regular, largest first
inline const EpdFontData* const TITLE_DATA[TITLE_SIZES] = {&notosans_18_bold, &notosans_16_bold, &notosans_14_bold};
inline const EpdFontData* const AUTHOR_DATA[AUTHOR_SIZES] = {&notosans_14_regular, &notosans_12_regular};
inline const EpdFont TITLE_FACES[TITLE_SIZES] = {EpdFont(TITLE_DATA[0]), EpdFont(TITLE_DATA[1]),
                                                 EpdFont(TITLE_DATA[2])};
inline const EpdFont AUTHOR_FACES[AUTHOR_SIZES] = {EpdFont(AUTHOR_DATA[0]), EpdFont(AUTHOR_DATA[1])};

// GfxRenderer::getTextWidth for a built-in face.
inline int width(const EpdFont& face, const std::string& text) {
  int w = 0, h = 0;
  face.getTextDimensions(text.c_str(), &w, &h);
  return w;
}

// The faces as jacket::plan() asks for them, as CoverInfo.cpp's JacketFaces
// gives them: a code point counts only when every face of its kind has it.
struct Faces {
  static bool covers(const EpdFont* faces, const int count, const uint32_t cp) {
    for (int i = 0; i < count; ++i) {
      if (!faces[i].hasCodepoint(cp)) return false;
    }
    return true;
  }
  int titleSizes() const { return TITLE_SIZES; }
  int authorSizes() const { return AUTHOR_SIZES; }
  bool canDrawTitle(const uint32_t cp) const { return covers(TITLE_FACES, TITLE_SIZES, cp); }
  bool canDrawAuthor(const uint32_t cp) const { return covers(AUTHOR_FACES, AUTHOR_SIZES, cp); }
  int titleWidth(const int size, const std::string& text) const { return width(TITLE_FACES[size], text); }
  int authorWidth(const int size, const std::string& text) const { return width(AUTHOR_FACES[size], text); }
  int titleLineHeight(const int size) const { return TITLE_DATA[size]->advanceY; }
  int authorLineHeight(const int size) const { return AUTHOR_DATA[size]->advanceY; }
};

}  // namespace jacket_host
