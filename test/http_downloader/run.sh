#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/crosspoint-http-downloader-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT
c++ -std=c++20 -Wall -Wextra -Werror -Wno-unused-parameter -fno-exceptions \
  '-DCROSSPOINT_VERSION="test"' -Itest/http_downloader/stubs -Isrc \
  test/http_downloader/HttpDownloaderTest.cpp src/network/HttpDownloader.cpp \
  -o "$build_dir/http_downloader"
"$build_dir/http_downloader"
