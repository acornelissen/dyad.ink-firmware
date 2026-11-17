#include "LoupeActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <Epub/converters/ImageDecoderFactory.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/reader/ReaderUtils.h"

namespace loupe_entry {
namespace {
bool imageShown = false;
}
void offer(const bool image) { imageShown = image; }
bool take() {
  const bool shown = imageShown;
  imageShown = false;
  return shown;
}
}  // namespace loupe_entry

void LoupeActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void LoupeActivity::close() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void LoupeActivity::loop() {
  using Button = MappedInputManager::Button;
  bool done;
  int regions;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) return;  // the render is decoding or drawing
    done = failed;
    regions = count;
  }
  if (done) {
    close();
    return;
  }
  const auto front = ReaderUtils::getFrontPageTurnButtons(mappedInput);
  const bool next = mappedInput.wasPressed(front.next);
  const bool prev = mappedInput.wasPressed(front.previous);
  // SELECT, MENU and the page keys return to the page.
  if (mappedInput.wasReleased(Button::Confirm) || mappedInput.wasReleased(Button::Back) ||
      mappedInput.wasPressed(Button::PageForward) || mappedInput.wasPressed(Button::PageBack)) {
    close();
    return;
  }
  if ((!next && !prev) || regions == 0) return;
  {
    RenderLock lock(*this);
    const int to = next ? region + 1 : region - 1;
    if (to < 0 || to >= count) return;  // one image: no page to step on to
    region = to;
  }
  requestUpdate();
}

bool LoupeActivity::prepare() {
  ImageToFramebufferDecoder* decoder = ImageDecoderFactory::getDecoder(imagePath);
  if (!decoder || !Storage.exists(imagePath.c_str())) {
    LOG_ERR("LOUPE", "No image to decode: %s", imagePath.c_str());
    return false;
  }
  // As large as panel A holds it (the decoders shrink, never enlarge), in four
  // greys without dither: dither enlarged on panel B would show as a pattern,
  // and it hides the gutters.
  const std::string cachePath = imagePath + ".loupe";
  RenderConfig config;
  config.x = 0;
  config.y = 0;
  config.maxWidth = renderer.getScreenWidth();
  config.maxHeight = renderer.getScreenHeight();
  config.useGrayscale = true;
  config.useDithering = false;
  config.cachePath = cachePath;
  renderer.clearScreen();
  const bool decoded = decoder->decodeToFramebuffer(imagePath, renderer, config);
  HalFile file;
  bool ok = decoded && Storage.openFileForRead("LOUPE", cachePath, file);
  uint16_t w = 0;
  uint16_t h = 0;
  ok = ok && file.read(&w, 2) == 2 && file.read(&h, 2) == 2 && w > 0 && h > 0 && w <= config.maxWidth &&
       h <= config.maxHeight;
  const size_t rowBytes = (static_cast<size_t>(w) + 3) / 4;
  HalMemory::PsramBuffer packed;
  if (ok) {
    packed = HalMemory::allocatePsram(rowBytes * h);
    ok = packed && file.read(packed.get(), rowBytes * h) == static_cast<int>(rowBytes * h);
  }
  if (file.isOpen()) file.close();
  Storage.remove(cachePath.c_str());
  if (!ok) {
    LOG_ERR("LOUPE", "Could not decode %s", imagePath.c_str());
    return false;
  }
  view = makeUniqueNoThrow<loupe_view::View>();
  if (!view || !view->reserve(renderer, w, h)) return false;
  // The cache's 2-bit pixels, 0 black to 3 white, four to a byte, high bits first.
  uint8_t* const out = view->source();
  for (uint16_t y = 0; y < h; y++) {
    const uint8_t* row = packed.get() + rowBytes * y;
    for (uint16_t x = 0; x < w; x++) {
      const uint8_t v = (row[x >> 2] >> (6 - (x & 3) * 2)) & 0x03;
      out[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(v * 85);
    }
  }
  view->setOrigin((renderer.getScreenWidth() - w) / 2, (renderer.getScreenHeight() - h) / 2);
  // Comic page order decides a manga page's panels, as in a comic book.
  view->setPage(0, SETTINGS.comicPageOrder == CrossPointSettings::COMIC_PAGES_RIGHT_TO_LEFT);
  return true;
}

void LoupeActivity::render(RenderLock&&) {
  if (failed) return;
  if (!view) {
    if (!prepare()) {
      view.reset();
      failed = true;  // the loop closes the loupe
      return;
    }
    count = view->regions().count;
  }
  const bool first = shownRegion < 0;
  const int index = region;
  // A clean refresh to start, as the menu leaves panel A, then the reader's
  // refresh frequency.
  const bool clean = first || refreshesUntilClean <= 1;
  refreshesUntilClean = clean ? SETTINGS.getRefreshFrequency() : refreshesUntilClean - 1;
  view->show(renderer, index, first, clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  shownRegion = index;
}

#endif
