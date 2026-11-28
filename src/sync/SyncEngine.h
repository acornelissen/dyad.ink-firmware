#pragma once

#include <KOReaderSyncClient.h>

#include <cstdint>
#include <optional>
#include <string>

class Epub;
struct CrossPointPosition;
struct SavedProgressPosition;

// One sync of one book with the configured server.
//
// Reading progress is the standard KOSync exchange (KOReaderSyncClient) and is
// all that a plain KOSync server ever receives. Servers that offer the
// CrossPoint Sync extensions also get clippings (when enabled), bookmarks, and
// reading sessions.
namespace syncEngine {

// The document id for the configured match method; empty when the book cannot be read.
std::string documentId(const std::string& bookPath);

// What the server holds at the start of a sync.
struct Pull {
  std::string documentHash;      // empty: the document id could not be calculated
  bool extensionsSynced = true;  // false: Sync Clippings is enabled and failed; progress was not fetched
  KOReaderSyncClient::Error result = KOReaderSyncClient::OK;  // NOT_FOUND: the server has no progress
  KOReaderProgress remote;
  // Smart sync only: the record stored under the other match method's id, for
  // the caller to compare once both positions can be mapped into the book.
  std::optional<KOReaderProgress> alternate;
};

// Clippings (when Sync Clippings is on), then bookmarks and reading sessions
// for a server that offers them; with `clippingsLast`, clippings after them,
// for a sync short of time: the clipping download takes a request per
// clipping. False only when Sync Clippings is on and failed. C3 callers hold a
// FrameBufferLoan with rendering locked.
bool syncExtensions(const std::string& bookPath, const std::string& documentHash, bool clippingsLast = false);

// Syncs the extensions, then fetches remote progress. Bookmarks and reading
// sessions are best effort; what was not sent stays queued on the SD card.
// C3 callers hold a FrameBufferLoan with rendering locked until this returns.
Pull pull(const std::string& bookPath, bool smartSync);

// Uploads the position the user or smart sync chose.
KOReaderSyncClient::Error push(const KOReaderProgress& progress);

// Builds the upload for a local position: the rich position and book metadata
// are included when the server type and settings allow them. epub may be null;
// the metadata then carries the filename only.
KOReaderProgress localProgress(const std::string& documentHash, const std::string& bookPath, Epub* epub,
                               const CrossPointPosition& position, const SavedProgressPosition& saved);

// Sync On Sleep. The reader records its book and position before sleep starts;
// syncOnSleep() runs after the reader has closed, when its memory is free.
void noteSleepBook(const std::string& bookPath, const CrossPointPosition& position);
// The reader may move a finished book while it closes; the recorded path follows it.
void sleepBookMoved(const std::string& from, const std::string& to);
bool sleepSyncPending();

// Maps the recorded position into the upload. The chapter mapper borrows the
// framebuffer: the caller holds a FrameBufferLoan with rendering locked, and
// nothing may be drawn from the framebuffer afterwards. False: nothing to sync.
bool prepareSleepSync();

// Sleep waits for the sync, so all of its requests share one time limit
// (RequestDeadline). A usual sync of the book just read takes seconds: three
// TLS handshakes (the extensions' connection and the two progress requests)
// and a few requests between them. Paging through dozens of clippings, one
// request each, can take half a minute.
constexpr uint32_t SLEEP_SYNC_TIME_LIMIT_MS = 45000;

// Syncs the recorded book without asking anything. The local position goes
// first, unless the server is further ahead, which is left for a manual sync;
// the extensions get the time left, up to SLEEP_SYNC_TIME_LIMIT_MS. The caller
// has WiFi up; C3 callers also hold a FrameBufferLoan with rendering locked,
// as for pull().
void syncOnSleep();

}  // namespace syncEngine
