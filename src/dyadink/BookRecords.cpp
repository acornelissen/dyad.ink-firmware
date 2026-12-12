#include "BookRecords.h"

#if FREEINK_DEVICE_DYADINK

#include <FsHelpers.h>

#include "CoverInfo.h"
#include "PaceStore.h"

namespace book_records {

void moved(const std::string& fromBookPath, const std::string& toBookPath) {
  cover_info::bookMoved(fromBookPath, toBookPath);
  // Only a reflowable book has a colophon: other files skip the lookup in /.crosspoint.
  if (FsHelpers::hasReflowableBookExtension(fromBookPath)) pace_store::moveColophon(fromBookPath, toBookPath);
}

void removed(const std::string& bookPath) {
  if (!FsHelpers::hasReflowableBookExtension(bookPath)) return;
  pace_store::removeColophon(bookPath);
}

}  // namespace book_records

#endif  // FREEINK_DEVICE_DYADINK
