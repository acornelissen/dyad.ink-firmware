#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// A single bookmark entry — a position in a book.
struct BookmarkEntry {
  static constexpr std::size_t MAX_NAME_LENGTH = 128;

  std::string xpath;    // XPath-like progress string
  std::string summary;  // First few words of a page to help identify it
  std::string name;     // Optional user-provided label
  float percentage;     // Progress percentage (0.0 to 1.0)

  uint16_t computedSpineIndex = 0;        // Spine index at the time of bookmarking
  uint16_t computedChapterPageCount = 0;  // Total page count of the chapter at the time of bookmarking
  uint16_t computedChapterProgress = 0;   // Number of pages into the chapter at the time of bookmarking

  // Exact visible-codepoint offset of the bookmarked page within its spine. Unlike the page
  // number above it is immune to re-pagination, so it lands on the right page under any
  // font/margin/orientation. Absent (hasVisibleTextOffset == false) for pre-offset bookmarks.
  bool hasVisibleTextOffset = false;
  uint32_t visibleTextOffset = 0;

  // dip-q1f.18: kept when the lid closed, at this time (epoch seconds, UTC);
  // 0 for a bookmark the reader made.
  int64_t closedAt = 0;
  // The sync server already holds this bookmark, so only its removal needs uploading.
  bool synced = false;

  // A bookmark the device kept by itself (closedAt set) stays on this device:
  // bookmark sync neither uploads it, nor records its removal, nor matches the
  // server's copy of a bookmark on the same page to it.
  bool deviceOnly() const { return closedAt != 0; }
};
