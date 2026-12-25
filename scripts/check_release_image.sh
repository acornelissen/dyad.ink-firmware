#!/bin/sh
# dip-7cg.68: a dyad.ink release image must carry no bench or serial command
# code (dip-7cg.45): nothing that presses keys or reads the panels over USB.
# Usage: scripts/check_release_image.sh [firmware.bin]
set -eu
image="${1:-.pio/build/dyadink-release/firmware.bin}"
test -f "$image" || { echo "no image at $image" >&2; exit 1; }
status=0
for marker in KEY_OK BOOTMARKS SCREENSHOT_START OTASTATE; do
  if grep -a -q "$marker" "$image"; then
    echo "release image carries bench code: found $marker" >&2
    status=1
  fi
done
# Keep the legacy unsigned GitHub API updater out of dyad.ink releases.
if ! grep -aFq 'https://github.com/acornelissen/dyad.ink-firmware/releases/latest/download/rev-a.ota' "$image"; then
  echo "release image lacks the signed Rev A feed" >&2
  status=1
fi
if grep -aFq 'api.github.com/repos/acornelissen/dyad.ink-firmware/releases/latest' "$image" ||
   grep -aFq 'api.github.com/repos/crosspoint-reader/crosspoint-reader/releases/latest' "$image"; then
  echo "release image carries an unsigned network update feed" >&2
  status=1
fi
[ "$status" -eq 0 ] && echo "release image: no bench code"
exit "$status"
