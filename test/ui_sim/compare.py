"""Draws states of the UI with the real firmware code and compares them with the design.

    python compare.py BUILD_DIR                         every state that has a reference picture
    python compare.py BUILD_DIR SSB_receive             some states
    python compare.py BUILD_DIR SSB_receive --only 16,20,340,72     one part of the screen, in logical units

Everything outside the words must be equal. A word may differ a little, because the browser places letters on
parts of a pixel, but its ink must start and end at the same place. Every touch area of the design must exist
with the same size, and no others but OWN_TOUCH. Needs: pip install pillow numpy
"""
import argparse
import json
import pathlib
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

HERE = pathlib.Path(__file__).parent
# The colours in main/ui/theme/palette.h
PALETTE = (0x000000, 0x111317, 0x23272E, 0x2E333A, 0x272B31, 0x1A86E8, 0xD46AD0, 0xF2A93B, 0xFF4232, 0x55D884, 0xFFFFFF,
           0x969CA5, 0x5F656E)
SIZES = {"800x480": 1.0, "1280x720": 1.5}
EDGE_LIMIT = 48         # of 255: smooth edges may differ this much. Everywhere else the colour must be the same
INK = 48                # of 255: more than this away from the background is ink
SIDE_LIMIT = 1.5        # logical units a word may start or end away from the design,
SIDE_SHARE = 0.015      # or this part of its width: over a long word the parts of a pixel add up
VERTICAL_LIMIT = 1.0
TOUCH_LIMIT = 1.0       # logical units an edge of a touch area may differ
INK_COLOR_LIMIT = 20    # of 255: the strongest ink of a word. The greys of an idle and an unlit word are 55 apart
SHARE_LIMIT = 0.45      # part of the ink that may differ, which catches a wrong weight or place
# States that are compared in one place only: the rest of them belongs to parts that do not exist yet
FILTER_BOX = {"800x480": (376, 0, 176, 97), "1280x720": (402, 0, 192, 97)}
# Until the antenna strip exists a touch on ANT changes ANT 1 and 2. The design only shows the antenna
OWN_TOUCH = {"800x480": (346.0, 366.0, 166.0, 76.0), "1280x720": (369.3, 366.0, 178.7, 76.0)}
TYPED_IN = ("NAME", "CAT COMMANDS")     # Touch areas of the fields with a cursor. It stands after a word
CURSOR_Y, CURSOR_H = 29, 26
AREAS = {"Turn_notch": FILTER_BOX, "Outline_filter_with_notch": FILTER_BOX}


def load(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(int)


def screen_colors(image):
    """The same rounding to 16-bit colour as main/ui/theme/palette.h. The reference pictures are stored this way."""
    out = np.empty_like(image)
    for channel, bits in enumerate((5, 6, 5)):
        top = (1 << bits) - 1
        value = (image[..., channel] * top + 127) // 255
        out[..., channel] = value << (8 - bits) | value >> (2 * bits - 8)
    return out


def word_box(text, scale, shape):
    """Pixels around a word, with room for commas, wider letters and overshoot"""
    pad = 3 + text["w"] * 0.02
    x0, x1 = (text["x"] - pad) * scale, (text["x"] + text["w"] + pad) * scale
    below = 0.02 if set(text["str"]) <= set("0123456789.") else 0.32  # Nothing hangs below digits, but the step mark is there
    y0, y1 = (text["y"] - 2) * scale, (text["y"] + text["h"] * (1 + below) + 1) * scale
    return max(0, int(y0)), min(shape[0], int(y1) + 1), max(0, int(x0)), min(shape[1], int(x1) + 1)


def plain(image):
    """Pixels in a colour of the palette, in the middle of five equal ones across or down. So not a smooth edge."""
    colors = screen_colors(np.array([[c >> 16, c >> 8 & 255, c & 255] for c in PALETTE])[None])[0]
    code = image[..., 0] << 16 | image[..., 1] << 8 | image[..., 2]

    def in_run(code):
        """Along the second axis. A pixel between two other colours is a smooth edge"""
        run, edge = np.zeros(code.shape, bool), np.zeros(code.shape, bool)
        run[:, 2:-2] = np.all([code[:, 2:-2] == code[:, i:code.shape[1] - 4 + i] for i in range(5)], axis=0)
        above, here, below = code[:-2], code[1:-1], code[2:]
        edge[1:-1] = (above != here) & (here != below) & (above != below)
        return run & ~edge

    result = in_run(code) | in_run(code.T).T
    return result & np.isin(code, colors[:, 0] << 16 | colors[:, 1] << 8 | colors[:, 2])


def ink_edges(part, background):
    ink = np.abs(part - background).max(axis=2) > INK
    if not ink.any():
        return None, ink
    rows, columns = np.where(ink.any(axis=1))[0], np.where(ink.any(axis=0))[0]
    return (columns[0], columns[-1], rows[0], rows[-1]), ink


def ink_color(part, background, ink):
    """The strongest seventh of the ink, so not its smooth edges"""
    strength = np.abs(part - background).sum(axis=2)
    return np.median(part[ink & (strength >= np.quantile(strength[ink], 0.85))], axis=0)


def drawn_text(text, letters):
    """The characters our program drew where this word of the design is"""
    here = [(x, code) for code, x, y in letters
            if text["x"] - 2 <= x <= text["x"] + text["w"] + 2 and abs(y - text["y"] - text["h"]) < text["h"] * 0.4]
    return "".join(chr(int(code)) for _, code in sorted(here))


def mask_cursor(hits, words, ours, design, scale):
    """The cursor may move as much as the word it stands behind"""
    amber = screen_colors(np.array([[[0xF2, 0xA9, 0x3B]]]))[0, 0]
    for hit in (h for h in hits if h.get("name") in TYPED_IN):
        y0, y1 = int((hit["y"] + CURSOR_Y) * scale), int((hit["y"] + CURSOR_Y + CURSOR_H) * scale) + 1
        x0, x1 = int(hit["x"] * scale), int((hit["x"] + hit["w"]) * scale)
        found = [np.where((image[y0 + 1, x0:x1] == amber).all(axis=1))[0] for image in (ours, design)]
        if all(map(len, found)) and abs(found[0][0] - found[1][0]) <= SIDE_LIMIT * scale:
            words[y0:y1, x0 + min(f[0] for f in found):x0 + max(f[-1] for f in found) + 1] = True


def check_touch(hits, printed, only, own):
    inside = lambda a: not only or any(x <= a[0] + a[2] / 2 < x + w and y <= a[1] + a[3] / 2 < y + h for x, y, w, h in only)
    found = [tuple(map(float, line.split()[1:5])) for line in printed.splitlines() if line.startswith("touch ")]
    found = [f for f in found if any(abs(p - q) > 0.1 for p, q in zip(f, own))]
    problems = []
    for hit in hits:
        area = (hit["x"], hit["y"], hit["w"], hit["h"])
        if not inside(area):
            continue
        same = next((f for f in found if all(abs(p - q) <= TOUCH_LIMIT for p, q in
                                             zip((f[0], f[1], f[0] + f[2], f[1] + f[3]),
                                                 (area[0], area[1], area[0] + area[2], area[1] + area[3])))), None)
        if same:
            found.remove(same)
        else:
            problems.append(f'touch area "{hit.get("name", "")}" is missing: ' + " ".join(f"{v:.1f}" for v in area))
    problems += ["touch area that is not in the design: " + " ".join(f"{v:.1f}" for v in f) for f in found if inside(f)]
    return problems


def check(render, size, state, only, out):
    if not only and state in AREAS:
        only = [AREAS[state][size]]
    scale = SIZES[size]
    reference = HERE / "reference" / size
    ours_path = out / f"{state}_{size}.png"
    run = subprocess.run([str(render), state, str(ours_path)], capture_output=True, text=True, timeout=60)
    if run.returncode:
        return [f"render failed with code {run.returncode}: {(run.stdout + run.stderr).strip()[:300]}"]
    ours, design = load(ours_path), load(reference / f"{state}.png")
    log = json.loads((reference / f"{state}.json").read_text(encoding="utf8"))
    texts = log["texts"]
    counts = np.ones(ours.shape[:2], bool)
    if only:
        counts[:] = False
        for x, y, w, h in only:
            counts[round(y * scale):round((y + h) * scale), round(x * scale):round((x + w) * scale)] = True
    letters = [tuple(map(float, line.split()[1:])) for line in run.stdout.splitlines() if line.startswith("letter ")]
    problems, words = [], np.zeros(ours.shape[:2], bool)
    for text in texts:
        y0, y1, x0, x1 = word_box(text, scale, ours.shape)
        words[y0:y1, x0:x1] = True
        if not counts[y0:y1, x0:x1].all():
            continue
        theirs, mine = design[y0:y1, x0:x1], ours[y0:y1, x0:x1]
        background = theirs[1, 1]
        a, ink_a = ink_edges(theirs, background)
        b, ink_b = ink_edges(mine, background)
        where = f'word "{text["str"]}" at {text["x"]:.0f},{text["y"]:.0f}'
        if a is None or b is None:
            if a is not b:
                problems.append(f"{where}: {'missing' if b is None else 'should not be there'}")
            continue
        moved = [(q - p) / scale for p, q in zip(a, b)]
        side_limit = max(SIDE_LIMIT, SIDE_SHARE * (a[1] - a[0]) / scale)
        if max(map(abs, moved[:2])) > side_limit or max(map(abs, moved[2:])) > VERTICAL_LIMIT:
            problems.append(f"{where}: left, right, top, bottom moved " + ", ".join(f"{m:+.1f}" for m in moved))
        # The infinity sign is a shape, not a letter
        drawn, wanted = drawn_text(text, letters), text["str"].replace(" ", "").replace("\u221e", "")
        if drawn != wanted:
            problems.append(f'{where}: the text is "{drawn}"')
        colors = ink_color(theirs, background, ink_a), ink_color(mine, background, ink_b)
        if np.abs(colors[0] - colors[1]).max() > INK_COLOR_LIMIT:
            problems.append(f"{where}: the colour is {colors[1].astype(int).tolist()}, not {colors[0].astype(int).tolist()}")
        share = (np.abs(theirs - mine).max(axis=2) > 96).sum() / max(1, (ink_a | ink_b).sum())
        if share > SHARE_LIMIT:
            problems.append(f"{where}: {share:.0%} of the ink differs, wrong weight?")
    problems += check_touch(log["hits"], run.stdout, only, OWN_TOUCH[size])
    mask_cursor(log["hits"], words, ours, design, scale)
    difference = np.abs(ours - design).max(axis=2)
    different = difference > np.where(plain(design) & ~words, 0, EDGE_LIMIT)
    wrong = different & ~words & counts
    if wrong.any():
        ys, xs = np.where(wrong)
        cells = {}
        for x, y in zip(xs, ys):
            key = (int(x / scale) // 20 * 20, int(y / scale) // 20 * 20)
            cells[key] = cells.get(key, 0) + 1
        worst = sorted(cells.items(), key=lambda c: -c[1])[:10]
        problems.append(f"{wrong.sum()} pixels differ outside the words. Logical x,y of the worst 20x20 squares: "
                        + " ".join(f"{x},{y}:{n}" for (x, y), n in worst))
    picture = np.vstack([ours, design, np.where(different[..., None] & counts[..., None],
                                                np.where(words[..., None], [255, 200, 0], [255, 0, 0]), ours // 4)])
    Image.fromarray(picture.astype(np.uint8)).save(out / f"{state}_{size}_compare.png")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("states", nargs="*")
    parser.add_argument("--only", action="append", type=lambda s: tuple(float(v) for v in s.split(",")))
    parser.add_argument("--size", choices=SIZES, action="append")
    parser.add_argument("--out", type=pathlib.Path, help="folder for the pictures: ours, design, difference")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf8")
    out = args.out or args.build / "pictures"
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(size, state) for size in args.size or SIZES
            for state in args.states or sorted(p.stem for p in (HERE / "reference" / size).glob("*.png"))]
    render = {size: args.build / f"render_{size}{'.exe' if sys.platform == 'win32' else ''}" for size in SIZES}
    with ThreadPoolExecutor(8) as pool:
        results = list(pool.map(lambda j: check(render[j[0]], *j, args.only, out), jobs))
    for (size, state), problems in zip(jobs, results):
        print(f"{'DIFFERS' if problems else 'equal  '} {size:9} {state}")
        for problem in problems:
            print("          ", problem)
    return 1 if any(results) else 0


if __name__ == "__main__":
    sys.exit(main())
