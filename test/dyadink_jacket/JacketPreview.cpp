// dip-q1f.34: writes typographic jackets as PNGs for the owner to judge, with
// the jacket code the firmware runs (JacketPattern.h, JacketType.h), the faces
// the tests measure (JacketFaces.h) and the firmware's own compressed Noto
// Sans glyphs, set as GfxRenderer::drawText sets them in BW mode. Not a test:
// the host test project's DyadinkJacketPreview target, which needs zlib (for
// the PNGs). `mise run jacket-preview` builds and runs it; by hand:
//   DyadinkJacketPreview <output directory>
// Each book gets NN-name.png, the frame as cached, and sheet.png shows them
// all under the clock band (its digits from ulp/clock_band.c; the date rows
// are left black).
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "JacketFaces.h"
#include "PreviewDraw.h"
#include "clock_band.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"

namespace {
using preview::Image;

// JacketFaces.h's faces, drawn with PreviewDraw.h.
preview::Face titleFaces[] = {preview::Face(jacket_host::TITLE_DATA[0]), preview::Face(jacket_host::TITLE_DATA[1]),
                              preview::Face(jacket_host::TITLE_DATA[2])};
preview::Face authorFaces[] = {preview::Face(jacket_host::AUTHOR_DATA[0]), preview::Face(jacket_host::AUTHOR_DATA[1])};
static_assert(std::size(titleFaces) == jacket_host::TITLE_SIZES && std::size(authorFaces) == jacket_host::AUTHOR_SIZES,
              "one drawing face per JacketFaces.h face");

struct Book {
  const char* name;
  const char* title;
  const char* author;
  const char* path;
};

// CoverInfo.cpp's buildJacketFrame, with this file's drawing for the renderer's.
Image jacketFor(const Book& book, jacket::Plan& plan) {
  using namespace jacket;
  plan = jacket::plan(book.title, book.author, book.path, jacket_host::Faces{});
  Image image = preview::blankImage(WIDTH, HEIGHT);
  const auto plot = preview::plotImage(image, WIDTH, HEIGHT);
  for (size_t i = 0; i < plan.titleLines.size(); ++i) {
    preview::drawText(titleFaces[plan.titleSize], plot, MARGIN,
                      plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading, plan.titleLines[i]);
  }
  if (!plan.author.empty()) {
    preview::drawText(authorFaces[plan.authorSize], plot, MARGIN, plan.layout.authorTop, plan.author);
  }
  uint8_t row[ROW_BYTES];
  for (int y = 0; y < HEIGHT; ++y) {
    if (!artRow(plan.pattern, plan.layout.fieldRows, y, row)) continue;
    for (int x = 0; x < WIDTH; ++x) image[y * WIDTH + x] = ((row[x / 8] >> (7 - x % 8)) & 1) ? 0 : 1;
  }
  return image;
}

void bandOver(Image& image) {
  int8_t cells[5];
  clock_band_glyphs(10 * 60 + 24, 0, cells);
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  for (int y = CLOCK_BAND_FIRST_ROW; y < CLOCK_LCD_HEIGHT; ++y) {
    const int bandRow = y - CLOCK_BAND_FIRST_ROW;
    if (bandRow < CLOCK_BAND_ROWS) {
      clock_band_line(cells, nullptr, nullptr, bandRow, line);
    } else {
      std::memset(line, 0, sizeof(line));
    }
    for (int x = 0; x < jacket::WIDTH; ++x) image[y * jacket::WIDTH + x] = ((line[x / 8] >> (7 - x % 8)) & 1) ? 0 : 1;
  }
}

const char* familyName(const jacket::Family family) {
  static const char* const NAMES[] = {"stripes", "chevrons", "dots", "arcs", "rings", "checks"};
  static_assert(std::size(NAMES) == jacket::FAMILY_COUNT, "a name for each family");
  return NAMES[static_cast<int>(family)];
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  static const Book BOOKS[] = {
      {"short-title", "Emma", "Jane Austen", "/Books/emma.epub"},
      {"long-title", "The Curious Incident of the Dog in the Night-Time", "Mark Haddon", "/Books/curious.epub"},
      {"longer-title",
       "The Life and Opinions of Tristram Shandy, Gentleman, with a Digression on Noses and the Uncle Toby",
       "Laurence Sterne", "/Books/shandy.epub"},
      {"one-long-word", "Honorificabilitudinitatibus", "William Shakespeare", "/Books/love.epub"},
      {"no-author", "Beowulf", "", "/Books/beowulf.epub"},
      {"no-title-file-name", "", "", "/Books/notes_from_the_field.epub"},
      {"accented", "\xC3\x80 la recherche du temps perdu", "Marcel Proust", "/Books/proust.epub"},
      {"accented-author", "Cien a\xC3\xB1os de soledad",
       "Gabriel Garc\xC3\xAD"
       "a M\xC3\xA1rquez",
       "/Books/cien.epub"},
      {"novel-middlemarch", "Middlemarch", "George Eliot", "/Books/middlemarch.epub"},
      {"novel-remains", "The Remains of the Day", "Kazuo Ishiguro", "/Books/remains.epub"},
      {"novel-eyes", "Their Eyes Were Watching God", "Zora Neale Hurston", "/Books/eyes.epub"},
      {"novel-wuthering", "Wuthering Heights", "Emily Bront\xC3\xAB", "/Books/wuthering.epub"},
      {"novel-kindred", "Kindred", "Octavia E. Butler", "/Books/kindred.epub"},
      {"novel-possession", "Possession", "A. S. Byatt", "/Books/possession.epub"},
      {"novel-dracula", "Dracula", "Bram Stoker", "/Books/dracula.epub"},
      {"novel-darkness", "Heart of Darkness", "Joseph Conrad", "/Books/darkness.epub"},
      {"novel-karenina", "Anna Karenina", "Leo Tolstoy", "/Books/karenina.epub"},
      {"novel-expectations", "Great Expectations", "Charles Dickens", "/Books/expectations.epub"},
      {"cyrillic", "\xD0\x92\xD0\xBE\xD0\xB9\xD0\xBD\xD0\xB0 \xD0\xB8 \xD0\xBC\xD0\xB8\xD1\x80",
       "\xD0\x9B\xD0\xB5\xD0\xB2 \xD0\xA2\xD0\xBE\xD0\xBB\xD1\x81\xD1\x82\xD0\xBE\xD0\xB9", "/Books/voina.epub"},
      {"greek-undrawable", "\xE1\xBC\xB8\xCE\xBB\xE1\xBD\xB7\xCE\xB1\xCF\x82",
       "\xE1\xBD\x9D\xCE\xBC\xCE\xB7\xCF\x81\xCE\xBF\xCF\x82", "/Books/ilias.epub"},
      {"symbol-dropped", "Pok\xC3\xA9mon\xE2\x84\xA2 Adventures", "Hidenori Kusaka", "/Books/pokemon.epub"},
  };
  constexpr int COUNT = sizeof(BOOKS) / sizeof(BOOKS[0]);
  constexpr int COLUMNS = 4, GUTTER = 16;
  const int rows = (COUNT + COLUMNS - 1) / COLUMNS;
  const int sheetW = COLUMNS * jacket::WIDTH + (COLUMNS + 1) * GUTTER;
  const int sheetH = rows * jacket::HEIGHT + (rows + 1) * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
  for (int i = 0; i < COUNT; ++i) {
    jacket::Plan plan;
    Image image = jacketFor(BOOKS[i], plan);
    char name[128];
    snprintf(name, sizeof(name), "%s/%02d-%s.png", dir.c_str(), i + 1, BOOKS[i].name);
    if (!preview::writePng(name, preview::toGrey(image), jacket::WIDTH, jacket::HEIGHT)) {
      fprintf(stderr, "cannot write %s\n", name);
      return 1;
    }
    const auto& p = plan.pattern;
    printf("%s: %s period %d ink %d variant %d%s%s; field %d rows; title %d pt, %zu lines; author %s\n", name,
           familyName(p.family), p.period, p.ink, p.variant, p.flip ? " flipped" : "", p.inverse ? " inverse" : "",
           plan.layout.fieldRows, 18 - 2 * plan.titleSize, plan.titleLines.size(),
           plan.author.empty() ? "none" : (plan.authorSize == 0 ? "14 pt" : "12 pt"));
    bandOver(image);
    const int left = GUTTER + (i % COLUMNS) * (jacket::WIDTH + GUTTER);
    const int top = GUTTER + (i / COLUMNS) * (jacket::HEIGHT + GUTTER);
    for (int y = 0; y < jacket::HEIGHT; ++y) {
      for (int x = 0; x < jacket::WIDTH; ++x)
        sheet[(top + y) * sheetW + left + x] = image[y * jacket::WIDTH + x] ? 0 : 255;
    }
  }
  const std::string sheetPath = dir + "/sheet.png";
  if (!preview::writePng(sheetPath, sheet, sheetW, sheetH)) return 1;
  printf("%s\n", sheetPath.c_str());
  return 0;
}
