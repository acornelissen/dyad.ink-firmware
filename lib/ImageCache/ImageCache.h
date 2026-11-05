#pragma once

#include <string>

// dip-7cg.56: cached cover images (cover BMPs, thumbnails) that survive a
// reset mid-write. A generator writes partPath(path) and commits it; a reader
// asks bmpReady(path), which removes a file cut short so it is made again.
namespace image_cache {

// A BMP's file and info headers.
constexpr size_t BMP_HEADER_BYTES = 54;

// True when `path` holds a whole BMP: "BM", at least its headers, and no
// shorter than the size its header declares. A file that is not (empty,
// truncated, not a BMP) is removed, so the next generate writes it afresh.
bool bmpReady(const std::string& path);

// Where a generator writes `path` before committing it.
std::string partPath(const std::string& path);

// Moves the written part over `path`. False leaves no file at `path`.
bool commit(const std::string& path);

// A cover that cannot be made (no cover, or a format the converters do not
// read) is remembered beside its path, so it is not tried again; an empty BMP
// would be taken for one cut short.
void markUnavailable(const std::string& path);
bool unavailable(const std::string& path);

}  // namespace image_cache
