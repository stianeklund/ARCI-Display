#!/usr/bin/env python3
"""Make the fonts of the new UI in main/ui/theme/fonts from the font files in assets/fonts.

    python tools/make_ui_fonts.py

Needs Node.js: the converter lv_font_conv is fetched with npx. A firmware build does not need this script,
because the generated files are in the project.

The text fonts in assets/fonts are cut-down copies of Roboto Condensed. To make those again, for example with
more characters (needs `pip install fonttools uharfbuzz`):

    python tools/make_ui_fonts.py --prepare RobotoCondensed[wght].ttf

The source is https://github.com/google/fonts, ofl/robotocondensed, version 3.008.

The digits of the frequency are from the font Vernier, see assets/fonts/ORIGIN.md.
"""

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = "assets/fonts"
OUTPUT = "main/ui/theme/fonts"
CONVERTER = "lv_font_conv@1.5.3"

BOLD = "RobotoCondensed-Bold.ttf"
MEDIUM = "RobotoCondensed-Medium.ttf"
DIGITS = "Vernier-Bold.otf"

# The minus sign, dashes, ellipsis, degree and infinity are used by the design
TEXT = "0x20-0x7E,0xB0,0x2013,0x2014,0x2026,0x2212,0x221E"
# Letters such as æøå, for antenna names. Not in size 40: memory names only have ASCII.
LATIN_1 = "0xC0-0xD6,0xD8-0xF6,0xF8-0xFF"

# Pixel sizes for each board. The design has the same sizes on both, at scale 1.0 and 1.5.
BOARDS = {
    "800x480": {"names": (16, 18, 20, 22, 24, 26, 28), "bold": (40,), "medium": (16, 18), "digits": (62, 114)},
    "1280x720": {"names": (24, 27, 30, 33, 36, 39, 42), "bold": (60,), "medium": (24, 27), "digits": (101, 187)},
}


def convert(font: str, size: int, characters: str, options: list, target: str) -> str:
    """Run lv_font_conv and return the text of the file it made."""
    npx = shutil.which("npx")
    if npx is None:
        sys.exit("npx not found: install Node.js")
    subprocess.run(
        [npx, "--yes", CONVERTER, "--size", str(size), "--bpp", "4", "--font", f"{SOURCES}/{font}", *options,
         "-r", characters, "--format", "lvgl", "--no-compress", "--lv-include", "lvgl.h", "-o", target],
        cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    return (ROOT / target).read_text(encoding="utf-8")


def line_metrics(text: str) -> dict:
    return {key: re.search(rf"\.{key} = (-?\d+),", text).group(1) for key in ("line_height", "base_line")}


def make_text_font(font: str, size: int, target: str, extra: str = "") -> None:
    options = ["--force-fast-kern-format"]
    plain = convert(font, size, TEXT, options, target)
    if not extra:
        return
    # Accents above capitals would make the line higher and move every label, so the plain letters decide
    text = convert(font, size, f"{TEXT},{extra}", options, target)
    for key, value in line_metrics(plain).items():
        text = re.sub(rf"\.{key} = -?\d+,", f".{key} = {value},", text)
    (ROOT / target).write_text(text, encoding="utf-8", newline="\n")


def make_all() -> None:
    for board, sizes in BOARDS.items():
        folder = f"{OUTPUT}/{board}"
        for size in sizes["names"]:
            make_text_font(BOLD, size, f"{folder}/ui_font_bold_{size}.c", LATIN_1)
        for size in sizes["bold"]:
            make_text_font(BOLD, size, f"{folder}/ui_font_bold_{size}.c")
        for size in sizes["medium"]:
            make_text_font(MEDIUM, size, f"{folder}/ui_font_medium_{size}.c")
        if not (ROOT / SOURCES / DIGITS).exists():
            print(f"{board}: {SOURCES}/{DIGITS} is missing, so the digits of the frequency are kept as they are")
            continue
        for size in sizes["digits"]:
            # Automatic hinting would put the "4" one pixel below the other digits
            convert(DIGITS, size, "0x2E,0x30-0x39", ["--autohint-off", "--no-kerning"],
                    f"{folder}/ui_font_freq_{size}.c")
        print(f"{board}: done")


def code_points(ranges: str) -> list:
    points = []
    for part in ranges.split(","):
        first, _, last = part.partition("-")
        points += range(int(first, 16), int(last or first, 16) + 1)
    return points


def prepare(source: Path, weight: int, characters: str, target: Path) -> None:
    """Fix the weight, keep the characters we use, and write the kerning as a plain table.

    lv_font_conv does not read most of the kerning in this font, and does not say so."""
    import uharfbuzz as hb
    from fontTools import subset
    from fontTools.ttLib import TTFont, newTable
    from fontTools.ttLib.tables._k_e_r_n import KernTable_format_0
    from fontTools.varLib import instancer

    points = code_points(characters)
    font = instancer.instantiateVariableFont(TTFont(source, recalcTimestamp=False), {"wght": weight})
    with tempfile.TemporaryDirectory() as folder:
        whole = Path(folder) / "whole.ttf"
        font.save(whole)
        shaper = hb.Font(hb.Face(whole.read_bytes()))
        font = TTFont(whole, recalcTimestamp=False, lazy=False)

    def width(text: str, kerning: bool) -> int:
        buffer = hb.Buffer()
        buffer.add_str(text)
        buffer.guess_segment_properties()
        hb.shape(shaper, buffer, {"kern": kerning, "liga": False})
        return sum(position.x_advance for position in buffer.glyph_positions)

    names = font.getBestCmap()
    pairs = {}
    for left in points:
        for right in points:
            text = chr(left) + chr(right)
            if difference := width(text, True) - width(text, False):
                pairs[names[left], names[right]] = difference

    options = subset.Options(layout_features=[], hinting=True, name_IDs=["*"], notdef_outline=True, glyph_names=True)
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=points)
    subsetter.subset(font)
    for tag in ("GPOS", "GSUB", "GDEF"):
        if tag in font:
            del font[tag]
    table = KernTable_format_0()
    table.version, table.coverage, table.apple, table.kernTable = 0, 1, False, pairs
    font["kern"] = kern = newTable("kern")
    kern.version, kern.kernTables = 0, [table]
    font.save(target)
    print(f"{target.name}: {len(points)} characters, {len(pairs)} kerning pairs")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--prepare", type=Path, metavar="TTF", help="first make the text fonts in assets/fonts again")
    source = parser.parse_args().prepare
    if source:
        prepare(source, 700, f"{TEXT},{LATIN_1}", ROOT / SOURCES / BOLD)
        prepare(source, 500, TEXT, ROOT / SOURCES / MEDIUM)
    make_all()


if __name__ == "__main__":
    main()
