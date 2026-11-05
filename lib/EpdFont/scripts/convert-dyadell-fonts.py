#!/usr/bin/env python3
"""Build Dyadell's Archivo UI faces (dip-7cg.55) for dyad.ink.

Archivo ships as one variable font (wdth, wght). Each face is a static
instance at normal width, rendered by fontconvert.py at the size the Dyadell
token table asks for (fontconvert sizes are points at 150 dpi: px = pt * 150 / 72).
Text faces keep the Ubuntu faces' fallbacks (Noto Sans, Hebrew, Arabic) so
the UI's non-Latin text still draws; the large faces carry only what they show.

    mise run fonts:dyadell
"""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SCRIPTS = Path(__file__).resolve().parent
FONTS = SCRIPTS.parent / "builtinFonts"
SOURCE = FONTS / "source"
ARCHIVO = SOURCE / "Archivo" / "Archivo[wdth,wght].ttf"
ARROWS = ["0x2190,0x2193"]  # ← ↑ → ↓ for "← Back" and "→"

# name, points, weight, fallback style ("Regular"/"Bold") or None, only-intervals
FACES = [
    ("archivo_7_label", 7, 600, "Bold", None),
    ("archivo_7_hint", 7, 400, "Regular", None),  # the key hints: lighter than labels
    ("archivo_8_regular", 8, 400, "Regular", None),
    ("archivo_8_bold", 8, 600, "Bold", None),
    ("archivo_10_regular", 10, 400, "Regular", None),
    ("archivo_10_bold", 10, 600, "Bold", None),
    ("archivo_11_regular", 11, 400, "Regular", None),
    ("archivo_11_medium", 11, 500, "Bold", None),
    ("archivo_15_light", 15, 300, None, ["0x0020,0x007E", "0x00A0,0x00FF", "0x0100,0x017F", "0x2010,0x2026",
                                         "0x2039,0x203A"]),
]


def arabic_intervals():
    """The Arabic code points the Ubuntu UI faces carry, read from their script."""
    text = (SCRIPTS / "convert-builtin-fonts.sh").read_text()
    return re.findall(r"--additional-intervals (0x[0-9A-Fa-f]+,0x[0-9A-Fa-f]+)", text)


def main() -> None:
    arabic = arabic_intervals()
    with tempfile.TemporaryDirectory() as tmp:
        instances = {}
        for weight in sorted({w for _, _, w, _, _ in FACES}):
            font = instancer.instantiateVariableFont(TTFont(ARCHIVO), {"wght": weight, "wdth": 100})
            path = Path(tmp) / f"Archivo-{weight}.ttf"
            font.save(path)
            instances[weight] = path
        for name, size, weight, fallback, only in FACES:
            cmd = [sys.executable, str(SCRIPTS / "fontconvert.py"), name, str(size), str(instances[weight])]
            if fallback:
                cmd += [str(SOURCE / "NotoSans" / f"NotoSans-{fallback}.ttf"),
                        str(SOURCE / "NotoSansHebrew" / f"NotoSansHebrew-{fallback}.ttf"),
                        str(SOURCE / "NotoSansArabic" / f"NotoSansArabic-{fallback}.ttf")]
                for interval in ["0x05D0,0x05EA", *arabic]:
                    cmd += ["--additional-intervals", interval]
            for interval in ARROWS:
                cmd += ["--additional-intervals", interval]
            for interval in only or []:
                cmd += ["--only-intervals", interval]
            out = FONTS / f"{name}.h"
            text = subprocess.run(cmd, check=True, capture_output=True, text=True, cwd=SCRIPTS).stdout
            # Stable "Command used" comments: no temporary or home paths, so
            # regenerating one face leaves the others unchanged.
            text = text.replace(tmp, "<archivo-instance>").replace(str(SCRIPTS.parent.parent.parent), ".")
            out.write_text(text)
            print(f"{out.name}: {out.stat().st_size} bytes")


if __name__ == "__main__":
    main()
