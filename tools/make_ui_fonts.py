#!/usr/bin/env python3
"""Make the fonts of the new UI in main/ui/theme/fonts from the font files in assets/fonts.

    python tools/make_ui_fonts.py

Needs Node.js: the converter lv_font_conv is fetched with npx. A firmware build does not need this script,
because the generated files are in the project.

The fonts are Vernier 2.100 (assets/fonts/ORIGIN.md): Vernier Wide for the words on keys and lamps, Vernier Keys for the
large keys of a strip, Vernier Text for the places with less room, and Vernier for the frequency, the clock and as the
lighter weight of the notes. The symbols are in all of them.
"""

import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = "assets/fonts"
OUTPUT = "main/ui/theme/fonts"
CONVERTER = "lv_font_conv@1.5.3"
PARALLEL_JOBS = 8

BOLD = "VernierText-Bold.otf"
MEDIUM = "Vernier-Bold.otf"
WIDE = "VernierWide-Bold.otf"
KEYS = "VernierKeys-Bold.otf"
DIGITS = "Vernier-Bold.otf"

# The minus sign, dashes, ellipsis, degree and infinity are used by the design
TEXT = "0x20-0x7E,0xB0,0x2013,0x2014,0x2026,0x2212,0x221E"
# Letters such as æøå, for antenna names. Not in size 40: memory names only have ASCII.
LATIN_1 = "0xC0-0xD6,0xD8-0xF6,0xF8-0xFF"
CLOCK = "0x2D,0x30-0x3A"  # Dashes stand in it until the time is known
GEAR = "0xE010"
MENU_AND_LOCK = "0xE000,0xE011-0xE018"

# Pixel sizes for each board. The design has the same sizes on both, at scale 1.0 and 1.5.
# Each symbol size takes the font whose lines fall best on whole pixels.
BOARDS = {
    "800x480": {"names": (16, 18, 20, 22, 24, 28), "bold": (40,), "medium": (16, 18),
                "wide": (16, 18, 20, 22, 24, 26, 28), "keys": 32,
                "digits": (31, 62, 73, 107), "clock": 40,
                "symbols": ((24, BOLD, MENU_AND_LOCK), (28, DIGITS, GEAR), (32, BOLD, GEAR))},
    "1280x720": {"names": (24, 27, 30, 33, 36, 42), "bold": (60,), "medium": (24, 27),
                 "wide": (24, 27, 30, 33, 36, 39, 42), "keys": 48,
                 "digits": (52, 101, 122, 175), "clock": 60,
                 "symbols": ((36, DIGITS, MENU_AND_LOCK), (42, DIGITS, GEAR), (48, BOLD, GEAR))},
}


def run_converter(*arguments: str) -> None:
    npx = shutil.which("npx")
    if npx is None:
        sys.exit("npx not found: install Node.js")
    subprocess.run([npx, "--yes", CONVERTER, *arguments], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)


def convert(font: str, size: int, characters: str, options: list, target: str) -> str:
    """Run lv_font_conv and return the text of the file it made.

    Without automatic hinting. It moves the lines of the letters to whole pixels, which made words up to 8 % too wide
    and digits up to 7 % too low, by another amount in each size. tools/test_ui_fonts.py checks the proportions.
    """
    run_converter("--size", str(size), "--bpp", "4", "--font", f"{SOURCES}/{font}", "--autohint-off", *options,
                  "-r", characters, "--format", "lvgl", "--no-compress", "--lv-include", "lvgl.h", "-o", target)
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


def add_board(pool: ThreadPoolExecutor, board: str, sizes: dict) -> list:
    """Start the conversions of one board. Each makes a file of its own, so their order does not matter."""
    folder = f"{OUTPUT}/{board}"
    jobs = []
    for size in sizes["names"]:
        jobs.append(pool.submit(make_text_font, BOLD, size, f"{folder}/ui_font_bold_{size}.c", LATIN_1))
    for size in sizes["bold"]:
        jobs.append(pool.submit(make_text_font, BOLD, size, f"{folder}/ui_font_bold_{size}.c"))
    for size in sizes["medium"]:
        jobs.append(pool.submit(make_text_font, MEDIUM, size, f"{folder}/ui_font_medium_{size}.c"))
    for size in sizes["wide"]:
        jobs.append(pool.submit(make_text_font, WIDE, size, f"{folder}/ui_font_wide_{size}.c", LATIN_1))
    # The names of antennas are on these keys too
    jobs.append(pool.submit(make_text_font, KEYS, sizes["keys"], f"{folder}/ui_font_keys_{sizes['keys']}.c", LATIN_1))
    for size in sizes["digits"]:
        jobs.append(pool.submit(convert, DIGITS, size, "0x2E,0x30-0x39", ["--no-kerning"],
                                f"{folder}/ui_font_freq_{size}.c"))
    jobs.append(pool.submit(convert, DIGITS, sizes["clock"], CLOCK, ["--no-kerning"],
                            f"{folder}/ui_font_clock_{sizes['clock']}.c"))
    for size, font, characters in sizes["symbols"]:
        jobs.append(pool.submit(convert, font, size, characters, ["--no-kerning"], f"{folder}/ui_font_symbols_{size}.c"))
    return jobs


def make_all() -> None:
    run_converter("--version")  # Fetches the converter once, before the parallel runs need it
    with ThreadPoolExecutor(PARALLEL_JOBS) as pool:
        jobs = {board: add_board(pool, board, sizes) for board, sizes in BOARDS.items()}
        for board, board_jobs in jobs.items():
            for job in board_jobs:
                job.result()
            print(f"{board}: done")


if __name__ == "__main__":
    make_all()
