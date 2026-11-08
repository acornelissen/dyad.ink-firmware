#pragma once

#include <Xtc.h>

#include <memory>
#include <string>

#include "ReaderActivity.h"

class XtcReaderActivity final : public ReaderActivity {
  std::shared_ptr<Xtc> xtc;
  uint32_t currentPage = 0;

  enum class StatusBarOverlayPosition { Bottom, Top };
  struct StatusBarInfo {
    int currentPage;
    int pageCount;
    std::string title;
  };

  void renderPage();
#if FREEINK_DEVICE_DYADINK
  // dip-q1f.7: two pages across the panels (dyadink/ComicSpread.h).
  void renderSpread(uint32_t readingPage);
  // Running heads as EPUB spreads have: the book's title over the left (or
  // top) page, the chapter's over the right, one progress bar across both, to
  // `spreadEnd`.
  void renderSpreadStatusBar(GfxRenderer& renderer, uint32_t page, bool panelB, uint32_t spreadEnd) const;
  // dip-2hi.9: the chapter holding `page`, or empty.
  std::string chapterOf(uint32_t page) const;
  // dip-2hi.9: panel B beside a page shown without spreads.
  void showBookCard(uint32_t page) const;
#endif
  // Clears the status bar's strip over a page; the padding drawStatusBar takes.
  int clearStatusBarArea(const GfxRenderer& renderer, StatusBarOverlayPosition position) const;
  void openChapterSelection();
  // For `page`: a spread draws each panel's own (dip-q1f.7).
  void renderStatusBarOverlay(GfxRenderer& renderer, StatusBarOverlayPosition position, uint32_t page) const;
  StatusBarInfo getStatusBarInfo(uint32_t page) const;
  void saveProgress() const;
  void loadProgress();

  bool loadBook() override;
  std::string getBookTitle() const override { return xtc ? xtc->getTitle() : ""; }
  std::string getBookAuthor() const override { return xtc ? xtc->getAuthor() : ""; }
  std::string getBookThumbBmpPath() const override { return xtc ? xtc->getThumbBmpPath() : ""; }
  bool handleFormatInput() override;
  void renderBook() override;
  void applyInitialOrientation() override;

 public:
  explicit XtcReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                             bool allowFastInitialRefresh)
      : ReaderActivity("XtcReader", renderer, mappedInput, std::move(bookPath), allowFastInitialRefresh) {}
  ~XtcReaderActivity() override = default;

  bool pageTurn(bool isForward) override;
  bool skipPages(int amount) override;
  bool isAtEndOfBook() const override;
  void onReturnFromEndOfBook() override;

  ScreenshotInfo getScreenshotInfo() const override;
};
