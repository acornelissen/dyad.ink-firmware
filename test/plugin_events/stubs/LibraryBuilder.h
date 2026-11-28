#pragma once
#include <string>

namespace library {
inline bool isLibraryBookFile(const std::string&) { return false; }
inline void markLibraryIndexDirty() {}
}  // namespace library
