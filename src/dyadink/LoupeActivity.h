#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <memory>
#include <string>

#include "activities/Activity.h"
#include "dyadink/LoupeView.h"

// dip-q1f.27: the loupe for an EPUB image. Panel A shows the whole image and a
// frame round the region panel B shows enlarged; R-NEXT and R-PREV step
// through the regions (its comic panels, else a grid), and any other key
// returns to the page. The image is decoded once, as large as panel A holds
// it, into a pixel cache beside the book's own, read into PSRAM and deleted.
class LoupeActivity final : public Activity {
 public:
  LoupeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string imagePath)
      : Activity("Loupe", renderer, mappedInput), imagePath(std::move(imagePath)) {}

 private:
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // The image's grey pixels in the view and its regions found. False when it
  // cannot be decoded or PSRAM is short.
  bool prepare();
  void close();

  std::string imagePath;
  std::unique_ptr<loupe_view::View> view;
  // Written by the loop task under the render lock.
  int region = 0;
  // The render task's: what it has drawn, -1 before the first render.
  int shownRegion = -1;
  int count = 0;  // regions, 0 until prepared
  bool failed = false;
  int refreshesUntilClean = 0;
};

// dip-q1f.27: the reader menu offers Loupe when the reader, as it opens the
// menu, says the spread shows an image. The menu takes the offer as it builds
// its rows, so no other list of actions (the toolbar's More) finds it stale.
namespace loupe_entry {
void offer(bool image);
bool take();
}  // namespace loupe_entry

#endif
