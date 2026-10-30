#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

#include <string>

// FW-04 Book info: the open book's title, author and progress as the cover
// display's frame, on white, with the clock band over its bottom rows.
namespace cover_info {

// Draws the page for APP_STATE.openEpubPath into a frame file and names it in
// outPath. False when no book is open or the draw or write fails. Takes the
// render lock: panel A's renderer draws it, into scratch, not its framebuffer.
bool buildFrame(std::string& outPath);

}  // namespace cover_info

#endif
