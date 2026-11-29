#pragma once

// dip-7cg.57: the dyad.ink stores in /.crosspoint that are written as a
// temp file and renamed over (safe_write), as bare file names. main.cpp puts
// them after the upstream stores in the one list store_recovery scans.
// clang-format off
#define DYADINK_STORES \
  "pace.bin", "reading_log.bin", "reading_week.bin", "pet_stats.bin", \
  "home_place.txt", "cover_info.bin", "cover_logo.bin", "cover_charging.bin", \
  "cover_highlight.txt", "last_line.txt", "sleep_frame.bin"
// clang-format on
