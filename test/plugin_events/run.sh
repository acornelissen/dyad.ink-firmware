#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/crosspoint-plugin-events-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT
json_dir="${ARDUINOJSON_DIR:-.pio/libdeps/default/ArduinoJson/src}"
c++ -std=c++20 -Wall -Wextra -Werror -Wno-unused-parameter -fno-exceptions -isystem "$json_dir" \
  -Itest/plugin_events/stubs -Itest/sync_extensions/stubs -Itest/clipping_sync/stubs -Itest/library_builder/stubs \
  -Isrc -Ilib/Fnv1a -Ilib/FsHelpers \
  test/plugin_events/PluginEventsTest.cpp src/util/PluginEvents.cpp src/util/PluginHttp.cpp \
  -o "$build_dir/test"
"$build_dir/test"
