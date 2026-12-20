#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/crosspoint-sync-extensions-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT
json_dir="${ARDUINOJSON_DIR:-.pio/libdeps/default/ArduinoJson/src}"
c++ -std=c++20 -Wall -Wextra -Werror -Wno-unused-parameter -fno-exceptions -isystem "$json_dir" \
  -Itest/sync_extensions/stubs -Itest/clipping_sync/stubs -Itest/library_builder/stubs \
  -Itest/clipping_store/stubs -Isrc -Ilib/Memory -Ilib/KOReaderSync -Ilib/RequestDeadline -Ilib/Serialization -Ilib/Utf8 \
  test/sync_extensions/SyncExtensionsTest.cpp src/sync/SyncEngine.cpp src/sync/SyncRequest.cpp src/sync/BookmarkSync.cpp \
  src/clippings/ClippingSync.cpp src/ClippingStore.cpp lib/Utf8/Utf8.cpp src/sync/SyncOnSleep.cpp \
  src/sync/ReadingSessionLog.cpp src/util/BookmarkFile.cpp src/util/BookmarkUtil.cpp lib/Memory/BuildScratch.cpp \
  -o "$build_dir/test"
"$build_dir/test"
# The real progress client. Its source includes "KOReaderCredentialStore.h" from its own directory, so a
# copy is built, to take the stub store instead.
cp lib/KOReaderSync/KOReaderSyncClient.cpp "$build_dir/"
c++ -std=c++20 -Wall -Wextra -Werror -Wno-unused-parameter -fno-exceptions -isystem "$json_dir" \
  -Itest/sync_extensions/stubs -Itest/clipping_sync/stubs -Itest/library_builder/stubs \
  -Ilib/KOReaderSync -Ilib/RequestDeadline -Ilib/TaskWatchdog \
  test/sync_extensions/KOReaderSyncClientTest.cpp "$build_dir/KOReaderSyncClient.cpp" -o "$build_dir/client"
"$build_dir/client"
