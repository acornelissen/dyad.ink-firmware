#include <ArduinoJson.h>
#include <CrossPointPosition.h>
#include <HalClock.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <KOReaderCredentialStore.h>
#include <KOReaderDocumentId.h>
#include <KOReaderSyncClient.h>
#include <RequestDeadline.h>
#include <TrustedTime.h>
#include <esp_task_wdt.h>

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "ClippingStore.h"
#include "sync/BookmarkSync.h"
#include "sync/ReadingSessionLog.h"
#include "sync/SyncEngine.h"
#include "sync/SyncRequest.h"
#include "util/BookmarkFile.h"
#include "util/BookmarkUtil.h"

// The KOSync progress client and document ids are replaced by fakes: the engine's sequencing is under test.
// Like the real client's requests, the fakes fail at once when a RequestDeadline has passed.
std::vector<std::string> progressFetches;
int progressUploads = 0;
bool primaryProgressMissing = false;
bool remoteAhead = false;  // the server holds a position past the local one
int KOReaderSyncClient::lastHttpCode = 0;
KOReaderSyncClient::Error KOReaderSyncClient::getProgress(const std::string& documentHash, KOReaderProgress& out) {
  if (RequestDeadline::passed()) return NETWORK_ERROR;
  progressFetches.push_back(documentHash);
  const bool primary = documentHash == "filename-id";
  if (primary && primaryProgressMissing) return NOT_FOUND;
  out.progress = primary ? "/primary" : "/alternate";
  out.percentage = remoteAhead ? 0.75f : 0.25f;
  return OK;
}
KOReaderSyncClient::Error KOReaderSyncClient::updateProgress(const KOReaderProgress&) {
  if (RequestDeadline::passed()) return NETWORK_ERROR;
  ++progressUploads;
  return OK;
}
std::string KOReaderDocumentId::calculate(const std::string&) { return "binary-id"; }
std::string KOReaderDocumentId::calculateFromFilename(const std::string&) { return "filename-id"; }

namespace {
constexpr const char* book = "/book.epub";
const std::string document(32, 'a');
std::vector<std::string> uploads;

std::string hexId(const std::string& xpath) {
  char hex[BookmarkUtil::SYNC_ID_HEX_SIZE];
  BookmarkUtil::formatSyncId(BookmarkUtil::syncId(xpath), hex);
  return hex;
}

BookmarkEntry bookmark(const std::string& xpath, const bool synced) {
  BookmarkEntry entry;
  entry.xpath = xpath;
  entry.percentage = 0.5f;
  entry.summary = "summary";
  entry.synced = synced;
  return entry;
}

size_t acceptedCount(const std::string& body) {
  JsonDocument doc;
  deserializeJson(doc, body);
  return doc["items"].size();
}

void localDeletionIsRemembered() {
  fake::reset();
  // Never synced: nothing to tell a server.
  assert(BookmarkFile::save(book, {bookmark("/unsynced", false)}));
  assert(BookmarkFile::save(book, {}));
  BookmarkFile::SyncState none;
  std::vector<BookmarkEntry> empty;
  BookmarkFile::load(book, empty, &none);
  assert(none.deleted.empty());

  // A renamed bookmark is saved without its synced flag; deleting it must still reach the server.
  assert(BookmarkFile::saveSynced(book, {bookmark("/kept", true), bookmark("/removed", true)}, "reader@server"));
  assert(BookmarkFile::save(book, {bookmark("/kept", true), bookmark("/removed", false)}));
  assert(BookmarkFile::save(book, {bookmark("/kept", true)}));

  std::vector<BookmarkEntry> bookmarks;
  BookmarkFile::SyncState state;
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(bookmarks.size() == 1 && bookmarks[0].synced);
  assert(state.deleted.size() == 1 && state.deleted[0] == BookmarkUtil::syncId("/removed"));
}

void bookmarksMerge() {
  fake::reset();
  uploads.clear();
  const std::string account = SyncRequest::account() + "#" + document;
  BookmarkEntry renamed = bookmark("/renamed-there", true);
  renamed.name = "old name";
  assert(
      BookmarkFile::saveSynced(book, {bookmark("/gone-here", true), bookmark("/gone-there", true), renamed}, account));
  BookmarkEntry added = bookmark("/new-here", false);
  added.name = "mine";
  added.visibleTextOffset = 77;
  added.hasVisibleTextOffset = true;
  assert(BookmarkFile::save(book, {added, bookmark("/gone-there", true), renamed}));

  fake::server = [](const std::string& method, const std::string& url, const std::string& body) -> std::string {
    assert(url.find("/api/v1/bookmarks/" + document) != std::string::npos);
    if (method == "PUT") {
      uploads.push_back(body);
      return "{\"accepted\":" + std::to_string(acceptedCount(body)) + "}";
    }
    if (url.find("cursor=0") != std::string::npos) {
      return "{\"sync_version\":2,\"cursor\":5,\"more\":true,\"items\":[{\"id\":\"" + hexId("/new-there") +
             "\",\"xpath\":\"/new-there\",\"percentage\":0.25,\"summary\":\" far  away \",\"si\":3,\"pc\":9,\"pp\":2,"
             "\"name\":\"theirs\",\"vo\":1234,\"deleted\":0},{\"id\":\"" +
             hexId("/renamed-there") +
             "\",\"xpath\":\"/renamed-there\",\"percentage\":0.5,\"name\":\"new name\","
             "\"deleted\":0},{\"id\":\"" +
             hexId("/other") + "\",\"xpath\":\"/mismatch\",\"percentage\":0.1,\"deleted\":0}]}";
    }
    assert(url.find("cursor=5") != std::string::npos);
    return "{\"cursor\":9,\"more\":false,\"items\":[{\"id\":\"" + hexId("/gone-there") + "\",\"deleted\":1}]}";
  };

  SyncRequest sync;
  assert(sync.ready());
  assert(bookmarkSync::run(sync, book, document));

  // The local deletion is uploaded before the new bookmark.
  assert(uploads.size() == 2);
  assert(uploads[0] == "{\"items\":[{\"id\":\"" + hexId("/gone-here") + "\",\"deleted\":1}]}");
  assert(uploads[1].find("\"xpath\":\"/new-here\"") != std::string::npos);
  assert(uploads[1].find("\"name\":\"mine\",\"vo\":77") != std::string::npos);
  assert(uploads[1].find("/gone-there") == std::string::npos);

  std::vector<BookmarkEntry> bookmarks;
  BookmarkFile::SyncState state;
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(state.deleted.empty() && state.account == account);
  assert(bookmarks.size() == 3);
  assert(bookmarks[0].xpath == "/new-there" && bookmarks[0].synced && bookmarks[0].summary == "far away");
  assert(bookmarks[0].computedSpineIndex == 3 && bookmarks[0].computedChapterProgress == 2);
  assert(bookmarks[0].name == "theirs" && bookmarks[0].hasVisibleTextOffset && bookmarks[0].visibleTextOffset == 1234);
  assert(bookmarks[1].xpath == "/new-here" && bookmarks[1].synced && bookmarks[1].name == "mine");
  // A rename made on another device arrives; a server item without a name would leave it alone.
  assert(bookmarks[2].xpath == "/renamed-there" && bookmarks[2].name == "new name");

  // A second sync has nothing left to upload.
  uploads.clear();
  fake::server = [](const std::string& method, const std::string&, const std::string&) -> std::string {
    assert(method == "GET");
    return "{\"sync_version\":2,\"cursor\":0,\"more\":false,\"items\":[]}";
  };
  assert(bookmarkSync::run(sync, book, document));

  // Another account has none of these bookmarks, so all of them are uploaded again.
  syncCredentials.username = "other";
  fake::server = [](const std::string& method, const std::string&, const std::string& body) -> std::string {
    if (method == "GET") return "{\"sync_version\":2,\"cursor\":0,\"more\":false,\"items\":[]}";
    uploads.push_back(body);
    return "{\"accepted\":" + std::to_string(acceptedCount(body)) + "}";
  };
  assert(bookmarkSync::run(sync, book, document));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 3);
  syncCredentials.username = "reader";
}

void engineGatesEveryUpload() {
  fake::reset();
  assert(BookmarkFile::save(book, {bookmark("/local", false)}));
  assert(readingSessionLog::append(document, book, "A \"quoted\" title", 1700000000, false, 600, 0, 0));
  syncCredentials.enabled = false;  // Sync Clippings off
  progressFetches.clear();

  // A server without the extensions is probed, receives nothing else, and still syncs progress.
  int requests = 0;
  fake::server = [&](const std::string& method, const std::string&, const std::string&) -> std::string {
    assert(method == "GET");
    ++requests;
    return "{\"items\":[]}";
  };
  syncEngine::Pull pull = syncEngine::pull(book, false);
  assert(requests == 1 && pull.extensionsSynced);
  assert(pull.documentHash == "filename-id" && pull.result == KOReaderSyncClient::OK);
  assert(pull.remote.progress == "/primary" && !pull.alternate);

  // A plain KOSync server gets the standard progress request and no extension request at all.
  syncCredentials.serverType = KOReaderServerType::KOSYNC;
  progressFetches.clear();
  pull = syncEngine::pull(book, false);
  assert(requests == 1);
  assert(progressFetches == std::vector<std::string>{"filename-id"} && pull.remote.progress == "/primary");
  syncCredentials.serverType = KOReaderServerType::CROSSPOINT;

  // Smart sync adopts the record stored under the other document id when the primary has none.
  primaryProgressMissing = true;
  pull = syncEngine::pull(book, true);
  assert(pull.result == KOReaderSyncClient::OK && pull.remote.progress == "/alternate" && !pull.alternate);
  primaryProgressMissing = false;
  pull = syncEngine::pull(book, true);
  assert(pull.remote.progress == "/primary" && pull.alternate && pull.alternate->progress == "/alternate");

  // A supporting server receives the bookmark and the session.
  uploads.clear();
  fake::server = [](const std::string& method, const std::string& url, const std::string& body) -> std::string {
    if (method == "GET") return "{\"sync_version\":2,\"cursor\":0,\"more\":false,\"items\":[]}";
    uploads.push_back(url);
    if (url.find("/stats/sessions") != std::string::npos) {
      return "{\"accepted_session_ids\":[\"1700000000-a0a1a2a3a4a5\"]}";
    }
    return "{\"accepted\":" + std::to_string(acceptedCount(body)) + "}";
  };
  assert(syncEngine::pull(book, false).extensionsSynced);
  assert(uploads.size() == 2);
  assert(uploads[0].find("/api/v1/bookmarks/") != std::string::npos);
  assert(uploads[1].find("/api/v1/stats/sessions") != std::string::npos);
  syncCredentials.enabled = true;
}

void sessionsUploadOnce() {
  fake::reset();
  uploads.clear();
  bool acknowledge = false;
  fake::server = [&](const std::string& method, const std::string& url, const std::string& body) -> std::string {
    assert(method == "PUT" && url == "https://sync.test/api/v1/stats/sessions");
    uploads.push_back(body);
    if (!acknowledge) return "{\"until\":1}";
    JsonDocument request;
    deserializeJson(request, body);
    JsonDocument response;
    for (JsonObjectConst item : request["items"].as<JsonArrayConst>()) {
      response["accepted_session_ids"].add(item["session_id"].as<std::string>());
    }
    std::string json;
    serializeJson(response, json);
    return json;
  };

  assert(!readingSessionLog::append("not-a-document", book, "Title", 1700000000, false, 60, 0, 10));
  assert(readingSessionLog::append(document, book, "A \"quoted\" title", 1700000000, false, 600, 100, 250));
  assert(readingSessionLog::append(document, book, "A \"quoted\" title", fake::now + 3600, false, 600, 250,
                                   300));  // wrong clock: kept, not uploaded
  for (int i = 1; i <= 21; ++i)
    assert(readingSessionLog::append(document, book, "A \"quoted\" title", 1700000000 + i * 1000, false, 30, 0, 0));

  // Path and title are stored escaped, and a path too long for one line is left out.
  const auto& log = fake::files["/.crosspoint/reading_sessions.jsonl"]->bytes;
  const std::string stored(log.begin(), log.end());
  assert(stored.find("\"title\":\"A \\\"quoted\\\" title\",\"path\":\"/book.epub\"}\n") != std::string::npos);
  assert(readingSessionLog::append(document, std::string(600, 'p'), "Long", 1700050000, false, 30, 0, 0));
  const std::string grown(log.begin(), log.end());
  assert(grown.find("\"title\":\"Long\"}\n") != std::string::npos && grown.find("ppp") == std::string::npos);

  SyncRequest sync;
  // A server that does not list the stored ids leaves everything queued.
  assert(!readingSessionLog::upload(sync));
  assert(uploads.size() == 1);

  uploads.clear();
  acknowledge = true;
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 2);
  JsonDocument first;
  deserializeJson(first, uploads[0]);
  assert(first["device_id"] == "crosspoint-reader" && first["items"].size() == 20);
  // Every request carries the reader's clock so the server can correct a clock that runs ahead.
  assert(first["device_time"] == fake::now);
  JsonDocument second;
  deserializeJson(second, uploads[1]);
  assert(second["device_time"] == fake::now);
  assert(first["items"][0]["session_id"] == "1700000000-a0a1a2a3a4a5");
  assert(first["items"][0]["document"] == document);
  assert(uploads[0].find("title") == std::string::npos && uploads[0].find("/book.epub") == std::string::npos);
  assert(first["items"][0]["started_at"] == 1700000000 && first["items"][0]["ended_at"] == 1700000600);
  assert(first["items"][0]["seconds"] == 600 && first["items"][0]["utc_offset_minutes"].is<int>());
  assert(acceptedCount(uploads[1]) == 3);

  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.empty());

  // Only sessions added since the last upload are sent.
  assert(readingSessionLog::append(document, book, "A \"quoted\" title", 1700100000, false, 45, 0, 0));
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);

  // A power cut left an unfinished line. The next session starts on its own line and is uploaded.
  auto& bytes = fake::files["/.crosspoint/reading_sessions.jsonl"]->bytes;
  const char cut[] = "{\"doc\":\"";
  bytes.insert(bytes.end(), cut, cut + sizeof(cut) - 1);
  assert(readingSessionLog::append(document, book, "After the cut", 1700200000, false, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);

  // An unfinished last line is not uploaded, and the upload position stays in front of it.
  bytes.insert(bytes.end(), cut, cut + sizeof(cut) - 1);
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.empty());
  assert(readingSessionLog::append(document, book, "After the cut", 1700300000, false, 45, 0, 0));
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);

  // A clock that was never set sends no reading of it.
  const int64_t savedNow = fake::now;
  fake::now = 0;
  assert(readingSessionLog::append(document, book, "Unset clock", 1700400000, false, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  fake::now = savedNow;
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);
  JsonDocument unset;
  assert(!deserializeJson(unset, uploads[0]) && !unset["device_time"].is<int64_t>());

  // Without a clock chip, sessions follow the trusted clock.
  assert(readingSessionLog::clockNow() == fake::now);
  // A chip holding a plausible date wins, as on the status bar; one that was never set does not.
  fake::chipNow = 1000;
  assert(readingSessionLog::clockNow() == fake::now);
  const int64_t chip = fake::now - 7200;  // trusted clock two hours ahead of the chip
  fake::chipNow = chip;
  assert(readingSessionLog::clockNow() == chip);
  // A session stamped while the trusted clock ran ahead still uploads, with the chip as device_time.
  assert(readingSessionLog::append(document, book, "Chip clock", fake::now - 600, true, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  fake::chipNow = 0;
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);
  JsonDocument chipped;
  assert(!deserializeJson(chipped, uploads[0]) && chipped["device_time"] == chip);
  const auto& marked = fake::files["/.crosspoint/reading_sessions.jsonl"]->bytes;
  assert(
      std::string(marked.begin(), marked.end()).find("\"title\":\"Chip clock\",\"path\":\"/book.epub\",\"clk\":1}") !=
      std::string::npos);

  // A chip ahead of a lagging trusted clock: its sessions are not taken for future ones.
  fake::chipNow = fake::now + 3600;
  assert(readingSessionLog::append(document, book, "Chip ahead", fake::now + 1800, true, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);
  JsonDocument ahead;
  assert(!deserializeJson(ahead, uploads[0]) && ahead["device_time"] == fake::now + 3600);

  // The mark follows the clock the start came from, not the chip's state when the session is saved.
  fake::chipNow = 0;
  assert(readingSessionLog::append(document, book, "Chip start", 1700450000, true, 45, 0, 0));
  const auto& carried = fake::files["/.crosspoint/reading_sessions.jsonl"]->bytes;
  assert(
      std::string(carried.begin(), carried.end()).find("\"title\":\"Chip start\",\"path\":\"/book.epub\",\"clk\":1}") !=
      std::string::npos);
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.size() == 1 && acceptedCount(uploads[0]) == 1);
  JsonDocument unread;
  assert(!deserializeJson(unread, uploads[0]) && !unread["device_time"].is<int64_t>());

  // A chip session ahead of the trusted clock waits while the chip can't be read, with
  // everything behind it, and goes once the chip answers again.
  assert(readingSessionLog::append(document, book, "Chip waits", fake::now + 1800, true, 45, 0, 0));
  assert(readingSessionLog::append(document, book, "Behind it", 1700460000, false, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  assert(uploads.empty());
  fake::chipNow = fake::now + 3600;
  assert(readingSessionLog::upload(sync));
  fake::chipNow = 0;
  assert(uploads.size() == 2 && acceptedCount(uploads[0]) == 1 && acceptedCount(uploads[1]) == 1);

  // Sessions from the two clocks go in separate batches, each with its own clock's reading.
  fake::chipNow = 0;
  assert(readingSessionLog::append(document, book, "Trusted clock", 1700500000, false, 45, 0, 0));
  fake::chipNow = chip;
  assert(readingSessionLog::append(document, book, "Chip clock", 1700600000, true, 45, 0, 0));
  uploads.clear();
  assert(readingSessionLog::upload(sync));
  fake::chipNow = 0;
  assert(uploads.size() == 2 && acceptedCount(uploads[0]) == 1 && acceptedCount(uploads[1]) == 1);
  JsonDocument trustedBatch;
  JsonDocument chipBatch;
  assert(!deserializeJson(trustedBatch, uploads[0]) && trustedBatch["device_time"] == fake::now);
  assert(!deserializeJson(chipBatch, uploads[1]) && chipBatch["device_time"] == chip);
  assert(trustedBatch["items"][0]["started_at"] == 1700500000 && chipBatch["items"][0]["started_at"] == 1700600000);
}

// A bookmark the device kept by itself (closedAt set) stays on the device: never uploaded, never a
// server deletion, and never confused with the reader's own bookmark on the same page.
BookmarkEntry deviceBookmark(const std::string& xpath) {
  BookmarkEntry entry = bookmark(xpath, false);
  entry.closedAt = 1767225600;
  return entry;
}

size_t uploadedItemsWith(const std::string& xpath) {
  size_t n = 0;
  for (const std::string& body : uploads) {
    JsonDocument doc;
    deserializeJson(doc, body);
    for (JsonObjectConst item : doc["items"].as<JsonArrayConst>()) n += std::string(item["xpath"] | "") == xpath;
  }
  return n;
}

void deviceBookmarksStayLocal() {
  fake::reset();
  uploads.clear();
  const std::string account = SyncRequest::account() + "#" + document;
  assert(BookmarkFile::save(book, {deviceBookmark("/closed-here"), bookmark("/page", false), deviceBookmark("/page")}));
  fake::server = [](const std::string& method, const std::string&, const std::string& body) -> std::string {
    if (method == "PUT") {
      uploads.push_back(body);
      return "{\"accepted\":" + std::to_string(acceptedCount(body)) + "}";
    }
    // The server holds the reader's bookmark on /page, renamed elsewhere.
    return "{\"cursor\":1,\"more\":false,\"items\":[{\"id\":\"" + hexId("/page") +
           "\",\"xpath\":\"/page\",\"percentage\":0.5,\"name\":\"renamed\",\"deleted\":0}]}";
  };
  SyncRequest sync;
  assert(bookmarkSync::run(sync, book, document));
  // Not uploaded; the reader's bookmark on the same page is, once.
  assert(uploadedItemsWith("/closed-here") == 0);
  assert(uploadedItemsWith("/page") == 1);
  std::vector<BookmarkEntry> bookmarks;
  BookmarkFile::SyncState state;
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(bookmarks.size() == 3);
  for (const BookmarkEntry& entry : bookmarks) {
    if (entry.closedAt != 0) assert(!entry.synced && entry.name.empty());  // the rename is the reader's bookmark's
  }
  assert(bookmarks[1].xpath == "/page" && bookmarks[1].closedAt == 0 && bookmarks[1].synced);
  assert(bookmarks[1].name == "renamed");

  // One rolling off queues no deletion, even beside the reader's bookmark on the same page.
  assert(BookmarkFile::save(book, {bookmarks[1], bookmarks[2]}));
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(state.deleted.empty());
  assert(BookmarkFile::save(book, {bookmarks[0]}));
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(state.deleted.empty());
  // The reader's own bookmark removed while a device bookmark stays on that page: its deletion is recorded.
  assert(BookmarkFile::saveSynced(book, {bookmark("/page", true), deviceBookmark("/page")}, account));
  assert(BookmarkFile::save(book, {deviceBookmark("/page")}));
  assert(BookmarkFile::load(book, bookmarks, &state));
  assert(state.deleted.size() == 1 && state.deleted[0] == BookmarkUtil::syncId("/page"));
}

// A sync on the way into sleep runs inside one loop pass, request after request: each request feeds the
// loop task's watchdog where the task is subscribed, and never where it is not.
void everyRequestFeedsTheWatchdog() {
  fake::reset();
  fake::server = [](const std::string&, const std::string&, const std::string&) -> std::string { return "{}"; };
  SyncRequest sync;
  JsonDocument doc;
  fake::watchdogSubscribed = false;
  fake::watchdogFeeds = 0;
  assert(sync.send("https://sync.example/a", doc));
  assert(fake::watchdogFeeds == 0);
  fake::watchdogSubscribed = true;
  for (int i = 0; i < 3; ++i) assert(sync.send("https://sync.example/a", doc));
  doc.clear();
  doc["items"].to<JsonArray>();
  assert(sync.send("https://sync.example/a", doc, true));
  assert(fake::watchdogFeeds == 4);
  fake::watchdogSubscribed = false;
}

// A server that stores everything and has nothing to send back.
std::string storingServer(const std::string& method, const std::string& url, const std::string& body) {
  if (method == "GET") return "{\"sync_version\":2,\"cursor\":0,\"more\":false,\"items\":[]}";
  uploads.push_back(url);
  if (url.find("/stats/sessions") != std::string::npos) {
    JsonDocument request;
    deserializeJson(request, body);
    JsonDocument response;
    for (JsonObjectConst item : request["items"].as<JsonArrayConst>()) {
      response["accepted_session_ids"].add(item["session_id"].as<std::string>());
    }
    std::string json;
    serializeJson(response, json);
    return json;
  }
  return "{\"accepted\":" + std::to_string(acceptedCount(body)) + "}";
}

size_t uploadsTo(const std::string& path) {
  return std::count_if(uploads.begin(), uploads.end(),
                       [&](const std::string& url) { return url.find(path) != std::string::npos; });
}

bool clippingPending() {
  assert(CLIPPINGS.loadForBook(book, "", "", "epub"));
  const bool pending = CLIPPINGS.clippingCount() == 1 && CLIPPINGS.clippingAt(0)->pendingUpload;
  CLIPPINGS.unload();
  return pending;
}

bool bookmarkSynced(const std::string& xpath) {
  std::vector<BookmarkEntry> bookmarks;
  assert(BookmarkFile::load(book, bookmarks));
  return std::any_of(bookmarks.begin(), bookmarks.end(),
                     [&](const BookmarkEntry& entry) { return entry.xpath == xpath && entry.synced; });
}

// Runs Sync on sleep for the book on the fake clock and returns how long it took.
uint32_t syncOnSleep() {
  syncEngine::noteSleepBook(book, CrossPointPosition{});
  assert(syncEngine::prepareSleepSync());
  const uint32_t started = millis();
  syncEngine::syncOnSleep();
  assert(!syncEngine::sleepSyncPending());
  return millis() - started;
}

// Sleep waits for Sync on sleep. The position goes first; a server that then never finishes a reply, or never
// runs out of pages, is cut off at the time limit, and nothing unfinished is marked done.
void sleepSyncStopsAtItsTimeLimit() {
  constexpr uint32_t limit = syncEngine::SLEEP_SYNC_TIME_LIMIT_MS;
  constexpr const char* sessionsUploaded = "/.crosspoint/reading_sessions_sync.json";  // upload position
  fake::reset();
  CLIPPINGS.unload();
  uploads.clear();
  progressFetches.clear();
  progressUploads = 0;
  syncCredentials.enabled = true;  // Sync Clippings on
  assert(CLIPPINGS.loadForBook(book, "Book", "Author", "epub"));
  assert(CLIPPINGS.addClipping(0, 0, 0, 1, 0, 0, 1, "Chapter", 0, "quote", 1, 0, 3) == ClippingStore::AddResult::Added);
  CLIPPINGS.unload();
  assert(BookmarkFile::save(book, {bookmark("/local", false)}));
  assert(readingSessionLog::append(document, book, "Title", 1700000000, false, 600, 0, 0));

  // The clipping upload never finishes. Clippings go last on sleep, so the position, the bookmark and the reading
  // session are already up; the sync stops at the upload, and nothing starts after it.
  fake::server = storingServer;
  static int startedAtTheHang = 0;
  fake::neverFinishes = [](const std::string& method, const std::string& url) {
    const bool hangs = method == "PUT" && url.find("/api/v1/clippings/") != std::string::npos;
    if (hangs) startedAtTheHang = fake::requestsStarted;
    return hangs;
  };
  fake::requestsStarted = 0;
  uint32_t took = syncOnSleep();
  assert(took >= limit && took < limit + 100);
  assert(progressFetches == std::vector<std::string>{"filename-id"} && progressUploads == 1);
  assert(uploadsTo("/api/v1/bookmarks/") == 1 && uploadsTo("/stats/sessions") == 1);
  assert(bookmarkSynced("/local") && fake::files.count(sessionsUploaded) && clippingPending());
  assert(startedAtTheHang > 0 && fake::requestsStarted == startedAtTheHang);

  // The next sync sends the rest.
  fake::neverFinishes = nullptr;
  took = syncOnSleep();
  assert(took < limit);
  assert(uploadsTo("/api/v1/clippings/") == 1 && uploadsTo("/api/v1/bookmarks/") == 1 &&
         uploadsTo("/stats/sessions") == 1);
  assert(!clippingPending() && bookmarkSynced("/local") && fake::files.count(sessionsUploaded));
  assert(progressUploads == 2);

  // The clipping download never finishes (it takes a request per clipping, from the first, on every sync):
  // the position still goes up.
  progressUploads = 0;
  fake::neverFinishes = [](const std::string& method, const std::string& url) {
    return method == "GET" && url.find("?limit=1&format=reader&cursor=") != std::string::npos;
  };
  took = syncOnSleep();
  assert(took >= limit && took < limit + 100);
  assert(progressUploads == 1);

  // Slow replies (300 ms each) and bookmark pages that never end. The position and the bookmark upload ahead
  // of the pages are done and stay done; the reading session after them waits.
  fake::neverFinishes = nullptr;
  syncCredentials.enabled = false;
  assert(BookmarkFile::save(book, {bookmark("/later", false), bookmark("/local", true)}));
  assert(readingSessionLog::append(document, book, "Title", 1700001000, false, 600, 0, 0));
  const std::vector<uint8_t> positionBefore = fake::files[sessionsUploaded]->bytes;
  uploads.clear();
  progressUploads = 0;
  fake::latencyMs = 300;
  fake::server = [](const std::string& method, const std::string& url, const std::string& body) -> std::string {
    if (method == "PUT") return storingServer(method, url, body);
    const size_t at = url.find("cursor=");
    const uint64_t cursor = std::stoull(url.substr(at + 7));
    return "{\"sync_version\":2,\"cursor\":" + std::to_string(cursor + 1) + ",\"more\":true,\"items\":[{\"id\":\"" +
           hexId("/elsewhere") + "\",\"deleted\":1}]}";
  };
  took = syncOnSleep();
  assert(took >= limit && took < limit + 400);
  assert(progressUploads == 1);
  assert(uploadsTo("/api/v1/bookmarks/") == 1 && bookmarkSynced("/later"));
  assert(uploadsTo("/stats/sessions") == 0);
  assert(fake::files[sessionsUploaded]->bytes == positionBefore);

  // A server further ahead keeps its position; the extensions still run.
  fake::latencyMs = 0;
  fake::server = storingServer;
  uploads.clear();
  progressUploads = 0;
  remoteAhead = true;
  took = syncOnSleep();
  assert(took < limit && progressUploads == 0 && uploadsTo("/stats/sessions") == 1);
  remoteAhead = false;

  // Outside Sync on sleep nothing is cut off.
  assert(!RequestDeadline::passed());
  assert(syncEngine::pull(book, false).result == KOReaderSyncClient::OK);
  syncCredentials.enabled = true;
}

void summaryIsCutOnCharacterBoundary() {
  // 71 ASCII bytes and a two-byte character: a cut at 72 bytes would split it.
  assert(BookmarkUtil::sanitizeBookmarkSummary(std::string(71, 'a') + "\xC3\xA9").size() == 71);
  assert(BookmarkUtil::sanitizeBookmarkSummary(std::string(70, 'a') + "\xC3\xA9").size() == 72);
}
}  // namespace

int main() {
  fake::syncHeap = 100000;  // room for the heap transfer buffer and TLS
  localDeletionIsRemembered();
  bookmarksMerge();
  engineGatesEveryUpload();
  sessionsUploadOnce();
  summaryIsCutOnCharacterBoundary();
  everyRequestFeedsTheWatchdog();
  deviceBookmarksStayLocal();
  sleepSyncStopsAtItsTimeLimit();
  puts("Sync extension tests passed");
}
