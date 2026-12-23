"""Draw the cover display's clock band and pet over captured cover frames.

The ULP draws the band and the pet straight to the display, so bench captures
(CMD:SCREENSHOT_C) never show them. This puts them over the captures in
docs/images/screenshots with the firmware's own drawing code
(test/dyadink_cover_sim), writing NAME-sim.png beside each:

    mise run cover-sim

The band shows 17:20 on 23 December 2026, the goal ring at 60% with a 4-day
streak and the battery at 87%; the pet is Benny, posed by hand below.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SHOTS = ROOT / "docs/images/screenshots"
SIM = ROOT / "build/test/dyadink_cover_sim/DyadinkCoverSim"
SIZE = (336, 536)

STAND, LOOK, WALK_A, WALK_B, SLEEP, READ, TRICK, SULK = range(8)

# (capture or None for a blank page, mode, output, pose, facing left, pet x)
JOBS = [
    ("cover.png", "band", "cover-clock-sim.png", READ, 0, 240),
    ("cover-book-info.png", "bar", "cover-book-info-sim.png", LOOK, 0, -1),
    ("cover-last-line.png", "band", "cover-last-line-sim.png", TRICK, 0, 250),
    ("cover-if-found.png", "band", "cover-if-found-sim.png", WALK_A, 1, 150),
    (None, "large", "cover-clock-large-sim.png", SLEEP, 0, 140),
]


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        raw_in, raw_out = Path(tmp) / "in.raw", Path(tmp) / "out.raw"
        for src, mode, out, frame, flip, x in JOBS:
            arg = "-"
            if src:
                image = Image.open(SHOTS / src).convert("1")
                if image.size != SIZE:
                    print(f"{src}: {image.size}, not {SIZE}", file=sys.stderr)
                    return 1
                raw_in.write_bytes(image.tobytes())
                arg = str(raw_in)
            subprocess.run([str(SIM), mode, arg, str(raw_out), str(frame), str(flip), str(x)], check=True)
            Image.frombytes("1", SIZE, raw_out.read_bytes()).save(SHOTS / out)
            print(f"wrote {SHOTS.relative_to(ROOT) / out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
