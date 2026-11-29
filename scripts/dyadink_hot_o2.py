"""dyad.ink: build the libraries on the reading path for speed, not size.

The firmware builds with -Os. On the dyad.ink (16 MB flash, an app slot
with room to spare) the libraries that lay out and draw a page are built
with -O2 instead: page layout and the parser, glyph rasterising and its
caches, the renderer, and the decompressors and image decoders those
paths call. The rest of the firmware stays at -Os, and so does every
other board. -O2 comes after -Os on the command line, so it wins.

Jump tables are allowed again in these libraries: -fno-jump-tables and
-fno-tree-switch-conversion are only needed for code placed in IRAM,
and none of these libraries is.
"""

Import("env")  # noqa: F821  (PlatformIO SCons global)

HOT_LIBRARIES = {
    # Page layout, its parser and text
    "Epub",
    "expat",
    "Utf8",
    # Glyphs: TrueType and built-in faces, shaping, the renderer
    "EpdFont",
    "FreeInkFont",
    "OtShaper",
    "GfxRenderer",
    # Decompressing chapters and fonts, decoding images
    "InflateReader",
    "uzlib",
    "miniz",
    "JPEGDEC",
    "PNGdec",
}

SIZE_ONLY_FLAGS = ("-fno-jump-tables", "-fno-tree-switch-conversion")


def _speed_up(builder):
    flags = [f for f in builder.env.get("CCFLAGS", []) if f not in SIZE_ONLY_FLAGS]
    builder.env.Replace(CCFLAGS=flags)
    builder.env.Append(CCFLAGS=["-O2"])


for lib_builder in env.GetLibBuilders():  # noqa: F821
    if lib_builder.name in HOT_LIBRARIES:
        _speed_up(lib_builder)
        print(f"dyadink: {lib_builder.name} built with -O2")
