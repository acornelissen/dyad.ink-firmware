#pragma once

#include <string>

#include "CoverFrame.h"

class Epub;

// FW-06: the cover display's frame for a book, cached in its .crosspoint
// directory as a raw cover_frame::FRAME_BYTES file (cover_frame rows, top
// first), one per fit mode.
namespace cover_art {

std::string framePath(const Epub& epub, cover_frame::Fit fit);

// Makes sure the frame file exists, building it from the book's full-size cover
// BMP (Epub::generateCoverBmp, so the epub must be loaded). False when the book
// has no usable cover or the build fails; a failed build leaves no file.
bool ensureFrame(const Epub& epub, cover_frame::Fit fit);

// The frame already cached for the book at bookPath, without loading the book.
// Empty when it was never built.
std::string cachedFrame(const std::string& bookPath, cover_frame::Fit fit);

// Any BMP as a frame file, written beside outPath and renamed over it.
bool buildFrame(const std::string& bmpPath, const std::string& outPath, cover_frame::Fit fit);

// The custom image layout (FW-04): /cover.bmp on the SD root as a frame,
// cached in /.crosspoint. False when there is no usable /cover.bmp.
bool ensureCustomFrame(std::string& outPath);

}  // namespace cover_art
