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
#include <InflateReader.h>
#include <Utf8.h>
#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "JacketFaces.h"
#include "clock_band.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"

// tinflate.c's checksummed entry point, which this never calls, links these.
extern "C" uint32_t uzlib_adler32(const void*, unsigned int, const uint32_t prev) { return prev; }
extern "C" uint32_t uzlib_crc32(const void*, unsigned int, const uint32_t crc) { return crc; }

namespace {
// JacketFaces.h's faces, with their glyph groups inflated on first use.
struct Face {
  const EpdFontData* data;
  const EpdFont& font;
  std::map<uint16_t, std::vector<uint8_t>> groups;
};
Face titleFaces[] = {{jacket_host::TITLE_DATA[0], jacket_host::TITLE_FACES[0], {}},
                     {jacket_host::TITLE_DATA[1], jacket_host::TITLE_FACES[1], {}},
                     {jacket_host::TITLE_DATA[2], jacket_host::TITLE_FACES[2], {}}};
Face authorFaces[] = {{jacket_host::AUTHOR_DATA[0], jacket_host::AUTHOR_FACES[0], {}},
                      {jacket_host::AUTHOR_DATA[1], jacket_host::AUTHOR_FACES[1], {}}};
static_assert(std::size(titleFaces) == jacket_host::TITLE_SIZES && std::size(authorFaces) == jacket_host::AUTHOR_SIZES,
              "one drawing face per JacketFaces.h face");

// A glyph's 2-bit rows, byte-aligned, as FontDecompressor keeps a group.
const uint8_t* glyphRows(Face& face, const EpdGlyph* glyph) {
  const EpdFontData* data = face.data;
  const auto index = static_cast<uint32_t>(glyph - data->glyph);
  if (!data->groups) return nullptr;  // every built-in face here is compressed
  for (uint16_t g = 0; g < data->groupCount; ++g) {
    const EpdFontGroup& group = data->groups[g];
    if (index < group.firstGlyphIndex || index >= group.firstGlyphIndex + group.glyphCount) continue;
    auto& bytes = face.groups[g];
    if (bytes.empty()) {
      bytes.resize(group.uncompressedSize);
      InflateReader reader;
      reader.init(false);
      reader.setSource(&data->bitmap[group.compressedOffset], group.compressedSize);
      if (!reader.read(bytes.data(), bytes.size())) return nullptr;
    }
    uint32_t offset = 0;
    for (uint32_t i = group.firstGlyphIndex; i < index; ++i) {
      const EpdGlyph& g2 = data->glyph[i];
      if (g2.width > 0 && g2.height > 0) offset += ((g2.width + 3) / 4) * g2.height;
    }
    return bytes.data() + offset;
  }
  return nullptr;
}

using Image = std::vector<uint8_t>;  // 1 = ink

void ink(Image& image, const int w, const int h, const int x, const int y) {
  if (x >= 0 && y >= 0 && x < w && y < h) image[y * w + x] = 1;
}

void drawGlyph(Face& face, Image& image, const int w, const int h, const uint32_t cp, const int cursorX,
               const int baseline) {
  const EpdGlyph* glyph = face.font.getGlyph(cp);
  if (!glyph || glyph->width == 0) return;
  const uint8_t* rows = glyphRows(face, glyph);
  if (!rows) return;
  const int stride = (glyph->width + 3) / 4;
  for (int gy = 0; gy < glyph->height; ++gy) {
    for (int gx = 0; gx < glyph->width; ++gx) {
      const int value = (rows[gy * stride + gx / 4] >> (6 - (gx % 4) * 2)) & 3;
      if (value != 0) ink(image, w, h, cursorX + glyph->left + gx, baseline - glyph->top + gy);  // BW: any grey
    }
  }
}

// GfxRenderer::drawText's loop: ligatures, kerning with differential rounding,
// combining marks over their base. y is the line box's top.
void drawText(Face& face, Image& image, const int w, const int h, const int x, const int y, const std::string& text) {
  const int baseline = y + face.data->ascender;
  int lastBaseX = x, lastBaseLeft = 0, lastBaseWidth = 0, lastBaseTop = 0;
  int32_t prevAdvanceFP = 0;
  uint32_t prevCp = 0;
  const char* cursor = text.c_str();
  uint32_t cp;
  while ((cp = utf8NextCodepoint(reinterpret_cast<const uint8_t**>(&cursor)))) {
    if (utf8IsCombiningMark(cp)) {
      const EpdGlyph* mark = face.font.getGlyph(cp);
      if (!mark) continue;
      const auto anchor = combiningMark::anchorFor(cp);
      const int raise = combiningMark::raiseAboveBase(anchor, mark->top, mark->height, lastBaseTop);
      drawGlyph(face, image, w, h, cp,
                combiningMark::anchorOver(anchor, lastBaseX, lastBaseLeft, lastBaseWidth, mark->left, mark->width),
                baseline - raise);
      continue;
    }
    cp = face.font.applyLigatures(cp, cursor);
    if (prevCp != 0) lastBaseX += fp4::toPixel(prevAdvanceFP + face.font.getKerning(prevCp, cp));
    const EpdGlyph* glyph = face.font.getGlyph(cp);
    lastBaseLeft = glyph ? glyph->left : 0;
    lastBaseWidth = glyph ? glyph->width : 0;
    lastBaseTop = glyph ? glyph->top : 0;
    prevAdvanceFP = glyph ? glyph->advanceX : 0;
    drawGlyph(face, image, w, h, cp, lastBaseX, baseline);
    prevCp = cp;
  }
}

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
  Image image(static_cast<size_t>(WIDTH) * HEIGHT, 0);
  for (size_t i = 0; i < plan.titleLines.size(); ++i) {
    drawText(titleFaces[plan.titleSize], image, WIDTH, HEIGHT, MARGIN,
             plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading, plan.titleLines[i]);
  }
  if (!plan.author.empty()) {
    drawText(authorFaces[plan.authorSize], image, WIDTH, HEIGHT, MARGIN, plan.layout.authorTop, plan.author);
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

void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
  const auto be = [f](const uint32_t v) {
    const uint8_t b[4] = {static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8),
                          static_cast<uint8_t>(v)};
    fwrite(b, 1, 4, f);
  };
  be(static_cast<uint32_t>(data.size()));
  fwrite(type, 1, 4, f);
  if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
  uLong crc = crc32(0, reinterpret_cast<const Bytef*>(type), 4);
  if (!data.empty()) crc = crc32(crc, data.data(), static_cast<uInt>(data.size()));
  be(static_cast<uint32_t>(crc));
}

// 8-bit grey PNG.
bool writePng(const std::string& path, const std::vector<uint8_t>& grey, const int w, const int h) {
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(h) * (w + 1));
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), grey.begin() + static_cast<long>(y) * w, grey.begin() + static_cast<long>(y + 1) * w);
  }
  uLongf size = compressBound(static_cast<uLong>(raw.size()));
  std::vector<uint8_t> packed(size);
  if (compress(packed.data(), &size, raw.data(), static_cast<uLong>(raw.size())) != Z_OK) return false;
  packed.resize(size);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  static const uint8_t SIGNATURE[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  fwrite(SIGNATURE, 1, sizeof(SIGNATURE), f);
  const std::vector<uint8_t> header = {static_cast<uint8_t>(w >> 24),
                                       static_cast<uint8_t>(w >> 16),
                                       static_cast<uint8_t>(w >> 8),
                                       static_cast<uint8_t>(w),
                                       static_cast<uint8_t>(h >> 24),
                                       static_cast<uint8_t>(h >> 16),
                                       static_cast<uint8_t>(h >> 8),
                                       static_cast<uint8_t>(h),
                                       8,
                                       0,
                                       0,
                                       0,
                                       0};
  chunk(f, "IHDR", header);
  chunk(f, "IDAT", packed);
  chunk(f, "IEND", {});
  return fclose(f) == 0;
}

std::vector<uint8_t> grey(const Image& image) {
  std::vector<uint8_t> out(image.size());
  for (size_t i = 0; i < image.size(); ++i) out[i] = image[i] ? 0 : 255;
  return out;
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
    if (!writePng(name, grey(image), jacket::WIDTH, jacket::HEIGHT)) {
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
  if (!writePng(sheetPath, sheet, sheetW, sheetH)) return 1;
  printf("%s\n", sheetPath.c_str());
  return 0;
}
