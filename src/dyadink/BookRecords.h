#pragma once

#include <string>

// dyad.ink keeps records by a book's path: the colophon (dip-2hi.17), the
// cover's highlight and last line (dip-q1f.11, .9). A book renamed, moved or
// deleted on the device, the web page or WebDAV takes them along, as
// upstream does for clippings.
namespace book_records {

#if FREEINK_DEVICE_DYADINK
void moved(const std::string& fromBookPath, const std::string& toBookPath);
void removed(const std::string& bookPath);
#else
inline void moved(const std::string&, const std::string&) {}
inline void removed(const std::string&) {}
#endif

}  // namespace book_records
