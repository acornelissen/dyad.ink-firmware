#include "CoverArt.h"

#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstring>
#include <memory>
#include <new>

#include "JacketPattern.h"

namespace cover_art {
namespace {
constexpr char CUSTOM_BMP[] = "/cover.bmp";
constexpr char FILL_NAME[] = "/cover_lcd_fill.bin";
constexpr char FIT_NAME[] = "/cover_lcd_fit.bin";
constexpr char CUSTOM_PREFIX[] = "/.crosspoint/cover_custom_";

bool endsWith(const std::string& s, const char* tail) {
  const size_t n = strlen(tail);
  return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}
}  // namespace

bool frameCached(const std::string& path) {
  HalFile existing;
  return Storage.openFileForRead("COV", path, existing) && existing.fileSize() == cover_frame::FRAME_BYTES;
}

std::string framePath(const Epub& epub, const cover_frame::Fit fit) {
  return epub.getCachePath() + (fit == cover_frame::Fit::Fill ? FILL_NAME : FIT_NAME);
}

std::string jacketPath(const Epub& epub) {
  // A new jacket design is a new name, so every book's jacket is made again.
  return epub.getCachePath() + "/cover_lcd_jacket" + std::to_string(jacket::DESIGN) + ".bin";
}

bool buildFrame(const std::string& bmpPath, const std::string& outPath, const cover_frame::Fit fit) {
  HalFile coverFile;
  if (!Storage.openFileForRead("COV", bmpPath, coverFile)) return false;
  Bitmap cover(coverFile);
  if (cover.parseHeaders() != BmpReaderError::Ok) return false;
  std::unique_ptr<uint8_t[]> rowBuffer(new (std::nothrow) uint8_t[cover.getRowBytes()]);
  if (!rowBuffer) return false;

  // Built beside the cache file and renamed over it, so an interrupted build
  // never leaves a frame that reads as complete.
  const std::string partPath = outPath + ".part";
  bool ok = false;
  {
    HalFile out;
    if (!Storage.openFileForWrite("COV", partPath, out)) return false;
    ok = cover_frame::render(
        cover.getWidth(), cover.getHeight(), fit,
        [&](const int y, uint8_t* gray) { return cover.readRowGray(y, gray, rowBuffer.get()) == BmpReaderError::Ok; },
        [&](int, const uint8_t* row) { return out.write(row, cover_frame::ROW_BYTES) == cover_frame::ROW_BYTES; });
    ok = out.close() && ok;  // dip-7cg.61: a failed close must not replace the frame
  }
  if (ok) {
    Storage.remove(outPath.c_str());
    ok = Storage.rename(partPath.c_str(), outPath.c_str());
  }
  if (!ok) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Cover display frame build failed: %s", bmpPath.c_str());
  }
  return ok;
}

bool ensureFrame(const Epub& epub, const cover_frame::Fit fit) {
  const std::string path = framePath(epub, fit);
  if (frameCached(path)) return true;
  const unsigned long start = millis();
  if (!epub.generateCoverBmp(false)) {
    LOG_DBG("COV", "No cover BMP for the cover display (%lu ms)", millis() - start);
    return false;
  }
  const unsigned long bmpMs = millis() - start;
  const bool built = buildFrame(epub.getCoverBmpPath(false), path, fit);
  LOG_DBG("COV", "Cover BMP in %lu ms, frame in %lu ms", bmpMs, millis() - start - bmpMs);
  return built;
}

std::string cachedFrame(const std::string& bookPath, const cover_frame::Fit fit) {
  // Constructing an Epub only derives its cache path; nothing is read.
  const Epub epub(bookPath, "/.crosspoint");
  const std::string path = framePath(epub, fit);
  if (frameCached(path)) return path;
  const std::string jacket = jacketPath(epub);
  return frameCached(jacket) ? jacket : std::string();
}

bool ensureCustomFrame(std::string& outPath) {
  HalFile source;
  if (!Storage.openFileForRead("COV", CUSTOM_BMP, source)) return false;
  // Keyed by the file's size and modification time, so replacing /cover.bmp
  // rebuilds the frame, even with one the same size (dip-7cg.44).
  outPath =
      CUSTOM_PREFIX + std::to_string(source.fileSize()) + "_" + std::to_string(source.modificationTime()) + ".bin";
  source.close();
  return frameCached(outPath) || buildFrame(CUSTOM_BMP, outPath, cover_frame::Fit::Fill);
}

bool isPicture(const std::string& path) {
  return endsWith(path, FILL_NAME) || endsWith(path, FIT_NAME) || path.rfind(CUSTOM_PREFIX, 0) == 0;
}

}  // namespace cover_art
