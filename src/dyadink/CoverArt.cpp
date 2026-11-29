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

// ensureFrame()'s stop check, latched: the converters take a plain function,
// and a stop must still read as one once the key that made it is let go.
// Main loop only.
bool (*frameStopCheck)() = nullptr;
bool frameStopped = false;
bool frameStopLatched() {
  if (!frameStopped && frameStopCheck && frameStopCheck()) frameStopped = true;
  return frameStopped;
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

bool buildFrame(const std::string& bmpPath, const std::string& outPath, const cover_frame::Fit fit,
                bool (*shouldStop)()) {
  HalFile coverFile;
  if (!Storage.openFileForRead("COV", bmpPath, coverFile)) return false;
  Bitmap cover(coverFile);
  if (cover.parseHeaders() != BmpReaderError::Ok) return false;
  std::unique_ptr<uint8_t[]> rowBuffer(new (std::nothrow) uint8_t[cover.getRowBytes()]);
  if (!rowBuffer) return false;

  // Built beside the cache file and renamed over it, so an interrupted build
  // never leaves a frame that reads as complete.
  const std::string partPath = outPath + ".part";
  // The sink captures this alone, so it fits std::function's inline storage.
  struct Rows {
    HalFile file;
    bool (*shouldStop)();
    bool stopped;
  } rows{HalFile(), shouldStop, false};
  if (!Storage.openFileForWrite("COV", partPath, rows.file)) return false;
  bool ok = cover_frame::render(
      cover.getWidth(), cover.getHeight(), fit,
      [&](const int y, uint8_t* gray) { return cover.readRowGray(y, gray, rowBuffer.get()) == BmpReaderError::Ok; },
      [&rows](int, const uint8_t* row) {
        rows.stopped = rows.shouldStop && rows.shouldStop();
        return !rows.stopped && rows.file.write(row, cover_frame::ROW_BYTES) == cover_frame::ROW_BYTES;
      });
  ok = rows.file.close() && ok;  // dip-7cg.61: a failed close must not replace the frame
  if (ok) {
    Storage.remove(outPath.c_str());
    ok = Storage.rename(partPath.c_str(), outPath.c_str());
  }
  if (!ok) {
    Storage.remove(partPath.c_str());
    if (!rows.stopped) LOG_ERR("COV", "Cover display frame build failed: %s", bmpPath.c_str());
  }
  return ok;
}

Build ensureFrame(const Epub& epub, const cover_frame::Fit fit, bool (*shouldStop)()) {
  const std::string path = framePath(epub, fit);
  if (frameCached(path)) return Build::Ready;
  frameStopCheck = shouldStop;
  frameStopped = false;
  bool (*const check)() = shouldStop ? &frameStopLatched : nullptr;
  const unsigned long start = millis();
  Build result = Build::Failed;
  if (!epub.generateCoverBmp(false, false, check)) {
    if (!frameStopped) LOG_DBG("COV", "No cover BMP for the cover display (%lu ms)", millis() - start);
  } else {
    const unsigned long bmpMs = millis() - start;
    if (buildFrame(epub.getCoverBmpPath(false), path, fit, check)) result = Build::Ready;
    LOG_DBG("COV", "Cover BMP in %lu ms, frame in %lu ms", bmpMs, millis() - start - bmpMs);
  }
  if (result != Build::Ready && frameStopped) {
    result = Build::Stopped;
    LOG_INF("COV", "Cover frame build stopped after %lu ms", millis() - start);
  }
  frameStopCheck = nullptr;
  return result;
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
