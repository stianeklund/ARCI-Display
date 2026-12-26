"""The fonts that tools/make_ui_fonts.py made have the proportions of their design.

Run with: python -m unittest discover -s tools

Automatic hinting in the converter once pressed the digits of the band keys 7 % and stretched other words up to 8 %.
"""

import pathlib
import re
import unittest

FONTS = pathlib.Path(__file__).parent.parent / "main" / "ui" / "theme" / "fonts"

# Heights in the design, share of the font size. All cuts of Vernier have the same
HEIGHTS = {"0": 0.764, "2": 0.752, "3": 0.764, "8": 0.764, "E": 0.740, "H": 0.740, "O": 0.764, "z": 0.560, "o": 0.584}
# Letters with straight sides, so that their width can be measured. The largest size of a cut decides what is right
WIDTHS = "0HEon"
HEIGHT_LIMIT, WIDTH_LIMIT = 0.03, 0.04


class Font:
    """The letters of a file by lv_font_conv, with 4 bits for each pixel and without compression."""

    def __init__(self, path: pathlib.Path):
        self.text = path.read_text(encoding="utf-8")
        bitmap = re.search(r"glyph_bitmap\[\] = \{(.*?)\n\};", self.text, re.S).group(1)
        self.bitmap = [int(value, 16) for value in re.findall(r"0x[0-9a-f]+", re.sub(r"/\*.*?\*/", "", bitmap))]
        self.glyphs = [tuple(map(int, glyph)) for glyph in re.findall(
            r"\.bitmap_index = (\d+), \.adv_w = \d+, \.box_w = (\d+), \.box_h = (\d+)", self.text)]
        self.characters = self.read_characters()

    def read_characters(self) -> dict:
        """The number of the glyph of each character. The converter writes the character in a comment before its pixels."""
        names = re.findall(r'/\* U\+([0-9A-F]+) ', self.text)
        return {chr(int(name, 16)): number + 1 for number, name in enumerate(names)}

    def ink(self, character: str) -> tuple:
        """Width and height in pixels. A grey edge counts as a part of a pixel."""
        start, width, height = self.glyphs[self.characters[character]]
        pixels = [self.bitmap[start + i // 2] >> (0 if i % 2 else 4) & 15 for i in range(width * height)]
        rows = [pixels[row * width:(row + 1) * width] for row in range(height)]
        return sum(max(column) for column in zip(*rows)) / 15, sum(max(row) for row in rows) / 15


def fonts_of(board: pathlib.Path) -> dict:
    """The sizes of each cut."""
    cuts = {}
    for path in board.glob("ui_font_*.c"):
        cut, size = re.fullmatch(r"ui_font_(\w+)_(\d+)", path.stem).groups()
        if cut != "symbols":
            cuts.setdefault(cut, {})[int(size)] = Font(path)
    return cuts


class ProportionsTest(unittest.TestCase):
    def check(self, board: str, cut: str, size: int, character: str, what: str, found: float, wanted: float, limit: float):
        with self.subTest(board=board, font=f"ui_font_{cut}_{size}", character=character):
            self.assertLessEqual(abs(found / wanted - 1), limit, f"{what} is {found:.1f} pixels, the design has {wanted:.1f}")

    def test_proportions(self):
        boards = {path.name: fonts_of(path) for path in FONTS.iterdir() if path.is_dir()}
        self.assertEqual(set(boards), {"800x480", "1280x720"})
        largest = {}
        for cuts in boards.values():
            for cut, sizes in cuts.items():
                size = max(sizes)
                if size > largest.get(cut, (0, None))[0]:
                    largest[cut] = (size, sizes[size])
        for board, cuts in boards.items():
            for cut, sizes in cuts.items():
                reference_size, reference = largest[cut]
                for size, font in sizes.items():
                    for character in HEIGHTS.keys() | set(WIDTHS):
                        if character not in font.characters:
                            continue
                        width, height = font.ink(character)
                        if character in HEIGHTS:
                            self.check(board, cut, size, character, "height", height, HEIGHTS[character] * size, HEIGHT_LIMIT)
                        if character in WIDTHS:
                            wanted = reference.ink(character)[0] * size / reference_size
                            self.check(board, cut, size, character, "width", width, wanted, WIDTH_LIMIT)


if __name__ == "__main__":
    unittest.main()
