#pragma once

// dip-q1f.25: the Word notes session, by name only, for the reader's header.
namespace gloss_panel {
class Session;
// Defined beside Session (GlossPanel.cpp), so the reader's inline constructor
// needs no full type.
struct SessionDeleter {
  void operator()(Session* session) const;
};
}  // namespace gloss_panel
