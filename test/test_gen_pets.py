"""The cover pets' sleep pose facing left: its Zzz reversed in place, so they
read the right way round once the sprite is mirrored (scripts/gen_pets.py)."""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import gen_pets  # noqa: E402

Z = [  # a 4 x 4 Z: the top bar, the stroke from top right to bottom left, the foot
    "zzzz",
    "..z.",
    ".z..",
    "zzzz",
]


def art(name: str) -> dict[str, list[str]]:
    return gen_pets.parse(gen_pets.ART / f"{name}.txt")


def mirrored(rows: list[str]) -> list[str]:
    return [row[::-1] for row in rows]


def shape(rows: list[str], cells: list[tuple[int, int]]) -> list[str]:
    """The letter's cells as rows of its own box."""
    top, left = min(y for y, _ in cells), min(x for _, x in cells)
    bottom, right = max(y for y, _ in cells), max(x for _, x in cells)
    return ["".join(rows[y][x] if (y, x) in cells else "." for x in range(left, right + 1)) for y in range(top, bottom + 1)]


class LettersTest(unittest.TestCase):
    def test_each_pet_sleeps_with_its_zs_and_no_other_pose_has_letters(self):
        counts = {}
        for name in gen_pets.NAMES:
            poses = art(name)
            counts[name] = len(gen_pets.letters(poses[gen_pets.SLEEP]))
            for pose, rows in poses.items():
                if pose != gen_pets.SLEEP:
                    self.assertEqual(gen_pets.letters(rows), [], f"{name} {pose}")
        self.assertEqual(counts, {"howard": 1, "bernard": 2, "maude": 2})

    def test_every_letter_is_a_z_reading_the_right_way_facing_right(self):
        for name in gen_pets.NAMES:
            rows = art(name)[gen_pets.SLEEP]
            for cells in gen_pets.letters(rows):
                self.assertEqual(shape(rows, cells), Z, name)

    def test_letters_that_touch_only_at_a_corner_are_one_letter(self):
        rows = ["z..", ".z.", "..z"]
        self.assertEqual(gen_pets.letters(rows), [[(0, 0), (1, 1), (2, 2)]])

    def test_letters_a_cell_apart_are_two(self):
        self.assertEqual(gen_pets.letters(["z.z"]), [[(0, 0)], [(0, 2)]])


class FacingLeftTest(unittest.TestCase):
    def test_only_the_letters_change(self):
        for name in gen_pets.NAMES:
            rows = art(name)[gen_pets.SLEEP]
            left = gen_pets.facing_left(rows, name)
            boxes = set()
            for cells in gen_pets.letters(rows):
                xs, ys = [x for _, x in cells], [y for y, _ in cells]
                boxes |= {(y, x) for y in range(min(ys), max(ys) + 1) for x in range(min(xs), max(xs) + 1)}
            for y in range(gen_pets.ROWS):
                for x in range(gen_pets.COLS):
                    if (y, x) not in boxes:
                        self.assertEqual(left[y][x], rows[y][x], f"{name} row {y} column {x}")

    def test_each_letter_is_reversed_where_it_stands(self):
        for name in gen_pets.NAMES:
            rows = art(name)[gen_pets.SLEEP]
            left = gen_pets.facing_left(rows, name)
            before, after = gen_pets.letters(rows), gen_pets.letters(left)
            self.assertEqual(len(after), len(before), name)
            for was, now in zip(before, after):
                self.assertEqual(shape(left, now), mirrored(shape(rows, was)), name)
                self.assertEqual({x for _, x in now}, {x for _, x in was}, name)  # the same box
                self.assertEqual({y for y, _ in now}, {y for y, _ in was}, name)

    def test_mirrored_to_face_left_the_zs_read_the_right_way(self):
        for name in gen_pets.NAMES:
            rows = art(name)[gen_pets.SLEEP]
            drawn = mirrored(gen_pets.facing_left(rows, name))
            letters = gen_pets.letters(drawn)
            self.assertEqual(len(letters), len(gen_pets.letters(rows)), name)
            for cells in letters:
                self.assertEqual(shape(drawn, cells), Z, name)
            # Each where the mirror puts it, on the side its head is.
            def box(cells: list[tuple[int, int]]) -> tuple[int, int, int, int]:
                ys, xs = [y for y, _ in cells], [x for _, x in cells]
                return (min(ys), min(xs), max(ys), max(xs))

            facing_right = {(t, gen_pets.COLS - 1 - r, b, gen_pets.COLS - 1 - l)
                            for t, l, b, r in map(box, gen_pets.letters(rows))}
            self.assertEqual({box(cells) for cells in letters}, facing_right, name)

    def test_a_letter_with_the_pet_in_its_box_is_refused(self):
        rows = ["zz#", ".z.", "zzz"]
        with self.assertRaises(SystemExit):
            gen_pets.facing_left(rows, "test")


class HeaderTest(unittest.TestCase):
    def test_pet_sprites_h_holds_what_the_generator_makes_of_the_art(self):
        # Formatting aside (clang-format runs after the generator): the bytes.
        def numbers(text: str) -> list[str]:
            return re.findall(r"0x[0-9A-F]{2}", text)

        poses, sleeps = gen_pets.sprites()
        self.assertEqual(numbers(gen_pets.OUT.read_text()), numbers(gen_pets.header(poses, sleeps)))


if __name__ == "__main__":
    unittest.main()
