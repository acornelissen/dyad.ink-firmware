"""Generate src/dyadink/PetSprites.h: the cover pets' sprites (dip-q1f.23).

Reads scripts/pets/<name>.txt, one per character in PET_* order (Howard,
Bernard, Benny). Each holds the eight poses of ulp/pet.h, in order, each under
a "== <pose>" line: 24 x 18 cells, facing right, '.' clear, '#' black, 'o'
white and ':' grey (one black cell in four, the rest white). A white halo one
cell wide is added round each sprite, above its bottom row, so the pet stands
out from a busy cover. Each sprite is packed as ulp/pet.h describes: the shape
plane then the ink plane, 3 bytes a row, leftmost cell in the MSB.

'z' is a black cell of a letter: the sleep pose's Zzz. Each letter is the
cells of 'z' that touch, side or corner. The sprites face right and are
mirrored to face left, which would turn the letters back to front, so the
sleep pose is also written facing left with each letter reversed within its
own box: mirrored, it reads the right way round.

Writes a preview of every pose at four times the cover display's size, on
plain grey, to .pio/pets-preview.png, with each pet asleep facing left (the
mirrored sprite) at the end of its row.

Usage: mise run pets
"""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / "scripts/pets"
OUT = ROOT / "src/dyadink/PetSprites.h"
PREVIEW = ROOT / ".pio/pets-preview.png"
NAMES = ["howard", "bernard", "benny"]
POSES = ["stand", "look", "walk_a", "walk_b", "sleep", "read", "trick", "sulk"]
COLS, ROWS = 24, 18
CLEAR, BLACK, WHITE, GREY, LETTER = ".", "#", "o", ":", "z"
SLEEP = "sleep"


def parse(path: Path) -> dict[str, list[str]]:
    poses: dict[str, list[str]] = {}
    current = None
    for number, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.rstrip()
        if line.startswith("#!") or not line:
            continue
        if line.startswith("== "):
            current = line[3:].strip()
            if current in poses:
                sys.exit(f"{path.name}:{number}: pose '{current}' twice")
            poses[current] = []
            continue
        if current is None:
            sys.exit(f"{path.name}:{number}: art before the first '== <pose>'")
        if len(line) != COLS or set(line) - {CLEAR, BLACK, WHITE, GREY, LETTER}:
            sys.exit(f"{path.name}:{number}: want {COLS} cells of '{CLEAR}{BLACK}{WHITE}{GREY}{LETTER}', got {line!r}")
        poses[current].append(line)
    if list(poses) != POSES:
        sys.exit(f"{path.name}: want the poses {POSES} in that order, got {list(poses)}")
    for pose, rows in poses.items():
        if len(rows) != ROWS:
            sys.exit(f"{path.name}: pose '{pose}' has {len(rows)} rows, want {ROWS}")
        # Only the sleep pose is drawn with its letters reversed (facing_left).
        if pose != SLEEP and any(LETTER in row for row in rows):
            sys.exit(f"{path.name}: pose '{pose}' has letters ('{LETTER}'); only '{SLEEP}' may")
    return poses


def letters(rows: list[str]) -> list[list[tuple[int, int]]]:
    """Each letter's (y, x) cells: the 'z' cells that touch, side or corner."""
    todo = {(y, x) for y, row in enumerate(rows) for x, c in enumerate(row) if c == LETTER}
    found = []
    while todo:
        stack = [min(todo)]
        todo.remove(stack[0])
        cells = []
        while stack:
            y, x = stack.pop()
            cells.append((y, x))
            for near in [(y + dy, x + dx) for dy in (-1, 0, 1) for dx in (-1, 0, 1)]:
                if near in todo:
                    todo.remove(near)
                    stack.append(near)
        found.append(sorted(cells))
    return sorted(found)


def facing_left(rows: list[str], where: str = "") -> list[str]:
    """The pose with each letter reversed within its own box, so that the pose
    mirrored (facing left) has its letters the right way round."""
    grid = [list(r) for r in rows]
    for cells in letters(rows):
        left = min(x for _, x in cells)
        right = max(x for _, x in cells)
        top = min(y for y, _ in cells)
        bottom = max(y for y, _ in cells)
        mine = set(cells)
        for y in range(top, bottom + 1):
            for x in range(left, right + 1):
                if (y, x) not in mine and rows[y][x] != CLEAR:
                    sys.exit(f"{where}: the letter at row {top}, column {left} has more than itself in its box")
        for y, x in cells:
            grid[y][x] = CLEAR
        for y, x in cells:
            grid[y][left + right - x] = LETTER
    return ["".join(r) for r in grid]


def resolve(rows: list[str]) -> list[str]:
    """Grey cells as one black cell in four, the rest white; letters black."""
    def cell(c: str, x: int, y: int) -> str:
        if c == GREY:
            return BLACK if x % 2 == 0 and y % 2 == 0 else WHITE
        return BLACK if c == LETTER else c

    return ["".join(cell(c, x, y) for x, c in enumerate(row)) for y, row in enumerate(rows)]


def halo(rows: list[str]) -> list[list[str]]:
    """The sprite with a white cell round its shape, above its bottom row."""
    grid = [list(r) for r in rows]
    out = [r[:] for r in grid]
    for y in range(ROWS - 1):
        for x in range(COLS):
            if grid[y][x] != CLEAR:
                continue
            near = any(
                0 <= y + dy < ROWS and 0 <= x + dx < COLS and grid[y + dy][x + dx] != CLEAR
                for dy in (-1, 0, 1)
                for dx in (-1, 0, 1)
            )
            if near:
                out[y][x] = WHITE
    return out


def pack(grid: list[list[str]]) -> bytes:
    shape, ink = bytearray(), bytearray()
    for row in grid:
        for byte in range(COLS // 8):
            s = i = 0
            for bit in range(8):
                cell = row[byte * 8 + bit]
                if cell != CLEAR:
                    s |= 0x80 >> bit
                if cell == BLACK:
                    i |= 0x80 >> bit
            shape.append(s)
            ink.append(i)
    return bytes(shape + ink)


def sprites() -> tuple[list[list[list[list[str]]]], list[list[list[str]]]]:
    """Each character's poses, facing right, and its sleep pose for facing left
    (its letters reversed), resolved and with their halos."""
    poses, sleeps = [], []
    for name in NAMES:
        art = parse(ART / f"{name}.txt")
        poses.append([halo(resolve(rows)) for rows in art.values()])
        sleeps.append(halo(resolve(facing_left(art[SLEEP], f"{name}.txt"))))
    return poses, sleeps


def array(lines: list[str], data: bytes, indent: str) -> None:
    body = ", ".join(f"0x{b:02X}" for b in data)
    for start in range(0, len(body), 108):
        lines.append(f"{indent}{body[start : start + 108].strip()}")


def header(poses, sleeps) -> str:
    lines = [
        "// Generated by scripts/gen_pets.py from scripts/pets/*.txt. Do not edit.",
        "// dip-q1f.23: the cover pets' poses, packed as ulp/pet.h describes.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        '#include "pet.h"',
        "",
        "namespace pet_sprites {",
        f"static_assert(PET_COLS == {COLS} && PET_ROWS == {ROWS} && PET_FRAMES == {len(POSES)} && "
        f"PET_FRAME_SLEEP == {POSES.index(SLEEP)}, "
        '"scripts/gen_pets.py draws this size");',
        "",
        "// [character - 1][pose][byte]",
        "inline constexpr uint8_t SPRITES[PET_CHARACTERS][PET_FRAMES][PET_FRAME_BYTES] = {",
    ]
    for name, frames in zip(NAMES, poses):
        lines.append(f"    {{  // {name}")
        for pose, grid in zip(POSES, frames):
            lines.append(f"        {{  // {pose}")
            array(lines, pack(grid), "            ")
            lines.append("        },")
        lines.append("    },")
    lines += [
        "};",
        "",
        "// [character - 1][byte]: the sleep pose to mirror when it faces left, its",
        "// letters reversed so that they read the right way round once mirrored.",
        "inline constexpr uint8_t SLEEP_FACING_LEFT[PET_CHARACTERS][PET_FRAME_BYTES] = {",
    ]
    for name, grid in zip(NAMES, sleeps):
        lines.append(f"    {{  // {name}")
        array(lines, pack(grid), "        ")
        lines.append("    },")
    lines += ["};", "", "}  // namespace pet_sprites", ""]
    return "\n".join(lines)


def preview(poses, sleeps) -> None:
    from PIL import Image

    scale, gap = 4, 8
    cell_w, cell_h = COLS * 2 * scale, ROWS * 2 * scale
    columns = len(POSES) + 1  # and asleep facing left, mirrored as drawn
    sheet = Image.new("L", (columns * (cell_w + gap) + gap, len(NAMES) * (cell_h + gap) + gap), 255)
    px = sheet.load()
    for r, (frames, sleep) in enumerate(zip(poses, sleeps)):
        mirrored = [row[::-1] for row in sleep]
        for c, grid in enumerate(frames + [mirrored]):
            ox, oy = gap + c * (cell_w + gap), gap + r * (cell_h + gap)
            for y in range(cell_h):
                for x in range(cell_w):
                    cell = grid[y // (2 * scale)][x // (2 * scale)]
                    px[ox + x, oy + y] = {CLEAR: 150, BLACK: 0, WHITE: 255}[cell]
    PREVIEW.parent.mkdir(exist_ok=True)
    sheet.save(PREVIEW)


def main() -> None:
    poses, sleeps = sprites()
    OUT.write_text(header(poses, sleeps))
    preview(poses, sleeps)
    print(f"wrote {OUT.relative_to(ROOT)} and {PREVIEW.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
