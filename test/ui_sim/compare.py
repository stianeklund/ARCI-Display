"""Draws states of the UI with the real firmware code and compares them with the design and with our approved pictures.

    python compare.py BUILD_DIR                         every state that has a reference picture
    python compare.py BUILD_DIR SSB_receive             some states
    python compare.py BUILD_DIR SSB_receive --only 16,380,340,60    one part of the screen, in logical units
    python compare.py BUILD_DIR --approve [state...]    save the pictures of the main screen as approved, after looking at them

The settings, and the main screen below the frequencies, must be as in reference/, the design. Everything outside the
words must be equal. A word may differ a little, because the browser places letters on parts of a pixel, but its ink
must start and end at the same place. Every touch area of the design must exist with the same size, and no others.

The top panel and the frequencies are no longer drawn as in the design. There the design only decides the texts and the
touch areas: all of them must be there, and no others. How it looks is in approved/, pictures and touch areas of our
own firmware, which must be the same to the last pixel.

The layouts with the received sound are not in the design. With the small one (Waterfall_) the screen below the
frequencies must be as the state without that name, where the design has it, above that only approved/ decides. With the
large one (Waterfall_top_) the whole screen is our own, so only approved/ decides.

The word F-KEYS beside one large meter is in the design where the names above the F-keys are off. It now belongs to
TOUCH KEY (Touch_key_). With OFF (Names_off_) the screen is the same without the word and its touch area.
Needs: pip install pillow numpy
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
PALETTE = (0x000000, 0x111317, 0x23272E, 0x2E333A, 0x363B43, 0x1A86E8, 0xD46AD0, 0xF2A93B, 0xFF4232, 0x55D884, 0xFFFFFF,
           0x969CA5, 0x5F656E)
SIZES = {"800x480": 1.0, "1280x720": 1.5}
EDGE_LIMIT = 48         # of 255: smooth edges may differ this much. Everywhere else the colour must be the same
STRAY = 8               # of 255: one step of a 16-bit colour. One pixel at the tip of a smooth edge may be that much off
INK = 48                # of 255: more than this away from the background is ink
SIDE_LIMIT = 1.5        # logical units a word may start or end away from the design,
SIDE_SHARE = 0.015      # or this part of its width: over a long word the parts of a pixel add up
VERTICAL_LIMIT = 1.0
TOUCH_LIMIT = 1.0       # logical units an edge of a touch area may differ
INK_COLOR_LIMIT = 20    # of 255: the strongest ink of a word. The greys of an idle and an unlit word are 55 apart
SHARE_LIMIT = 0.45      # part of the ink that may differ, which catches a wrong weight or place
OWN_LAYOUT_HEIGHT = 368  # Above this the main screen has its own layout
OWN_SCREEN = "Waterfall_top_"  # Before a name: the whole screen has its own layout
NOT_IN_DESIGN = "Waterfall_"  # Before a name: below that height the design of the state without it
TYPED_IN = ("NAME", "CAT COMMANDS")     # Touch areas of the fields with a cursor. It stands after a word
CURSOR_Y, CURSOR_H = 29, 26
TRIANGLE_W, TRIANGLE_H = 11, 7  # It stands 4 to 8 units behind the word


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


def is_main_screen(state):
    return not state.startswith(("Settings", "Edit", "New", "Confirm"))


def approved_height(size, state):
    return round((480 if state.startswith(OWN_SCREEN) else OWN_LAYOUT_HEIGHT) * SIZES[size])


def design_of(reference, state):
    """The name of the state of the design, and its texts and touch areas. None where the design has no such state"""
    designed = state.removeprefix(NOT_IN_DESIGN)
    without_word = "Names_off_" in designed and not (reference / f"{designed}.png").exists()
    if without_word:
        designed = designed.replace("Names_off_", "Touch_key_")
    if state.startswith(OWN_SCREEN) or not (reference / f"{designed}.png").exists():
        return designed, None
    log = json.loads((reference / f"{designed}.json").read_text(encoding="utf8"))
    if without_word:
        log["texts"] = [t for t in log["texts"] if t["str"] != "F-KEYS"]
        log["hits"] = [h for h in log["hits"] if h.get("name") != "F-KEYS"]
    return designed, log


def word_box(text, scale, shape):
    """Pixels around a word, with room for commas, wider letters and overshoot"""
    pad = min(6, max(3, text["w"] * 0.02))  # Less than there is to a triangle
    x0, x1 = (text["x"] - pad) * scale, (text["x"] + text["w"] + pad) * scale
    below = 0.02 if set(text["str"]) <= set("0123456789.") else 0.32  # Nothing hangs below digits, not even a comma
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
    """Left, right, top and bottom of the ink, in parts of a pixel: a smooth edge fills only a part of its last pixel"""
    strength = np.abs(part - background).max(axis=2)
    ink = strength > INK
    if not ink.any():
        return None, ink

    def ends(lines):
        filled = np.where(lines > INK)[0]
        first, last = filled[0], filled[-1]
        return first + 1 - lines[first] / lines.max(), last + lines[last] / lines.max()
    return (*ends(strength.max(axis=0)), *ends(strength.max(axis=1))), ink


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


def mask_triangles(texts, words, ours, design, scale):
    """A triangle behind a word may move as much as the word"""
    for text in texts:
        left, middle = text["x"] + text["w"] + 3, text["y"] + text["h"] / 2
        y0, y1 = int((middle - TRIANGLE_H) * scale), int((middle + TRIANGLE_H) * scale)
        x0, x1 = int(left * scale), int((left + TRIANGLE_W + 8) * scale)
        if y0 < 0 or x1 > ours.shape[1]:
            continue
        a, b = (ink_edges(image[y0:y1, x0:x1], design[y0, x0])[0] for image in (design, ours))
        if a is None or b is None:
            continue
        size = (a[1] - a[0] + 1) / scale, (a[3] - a[2] + 1) / scale
        is_triangle = abs(size[0] - TRIANGLE_W) <= 1 and abs(size[1] - TRIANGLE_H) <= 1
        if is_triangle and max(abs(p - q) for p, q in zip(a, b)) <= SIDE_LIMIT * scale:
            words[y0:y1, x0:x1] = True


def check_touch(hits, printed, only):
    inside = lambda a: not only or any(x <= a[0] + a[2] / 2 < x + w and y <= a[1] + a[3] / 2 < y + h for x, y, w, h in only)
    found = [tuple(map(float, line.split()[1:5])) for line in printed.splitlines() if line.startswith("touch ")]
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


def check_texts(texts, letters):
    """Every text of the design in our own layout, and no other. The place does not matter"""
    lines = []  # Letters on one line, from left to right
    for code, x, y in sorted(letters, key=lambda letter: letter[2]):
        if y >= OWN_LAYOUT_HEIGHT:
            continue
        if not lines or y - lines[-1][-1][0] > 0.5:
            lines.append([])
        lines[-1].append((y, x, chr(int(code))))
    lines = ["".join(letter for _, _, letter in sorted(line, key=lambda i: i[1])) for line in lines]
    wanted = [t["str"] for t in texts if t["y"] < OWN_LAYOUT_HEIGHT]
    problems = []
    for text in sorted(wanted, key=len, reverse=True):
        plain_text = text.replace(" ", "").replace("\u221e", "")  # The infinity sign is a shape, not a letter
        line = next((i for i, line in enumerate(lines) if plain_text in line), None)
        if line is None:
            problems.append(f'the text "{text}" is missing')
        else:
            lines[line] = lines[line].replace(plain_text, "\0", 1)
    left = [part for line in lines for part in line.split("\0") if part]
    return problems + [f'the text "{part}" is not in the design' for part in left]


def touch_areas(printed):
    return [line for line in printed.splitlines() if line.startswith("touch ")]


def check_own_touch(hits, printed):
    """In our own layout an area may have another place, but not a smaller size"""
    found = [tuple(map(float, line.split()[1:])) for line in touch_areas(printed)]
    found = [f for f in found if f[1] < OWN_LAYOUT_HEIGHT - 10]
    problems = []
    for hit in (h for h in hits if h["y"] < OWN_LAYOUT_HEIGHT - 10):
        fits = [f for f in found if f[2] > hit["w"] - TOUCH_LIMIT and f[3] > hit["h"] - TOUCH_LIMIT]
        if fits:
            found.remove(min(fits, key=lambda f: abs(f[0] + f[2] / 2 - hit["x"] - hit["w"] / 2) + abs(f[1] - hit["y"])))
        else:
            problems.append(f'touch area "{hit.get("name", "")}" is missing or smaller')
    return problems + ["touch area that is not in the design: " + " ".join(f"{v:.1f}" for v in f) for f in found]


def check_approved(size, state, ours, printed, out):
    path = HERE / "approved" / size / f"{state}.png"
    if not path.exists():
        return ["no approved picture"]
    height = approved_height(size, state)
    approved, mine = load(path), ours[:height]
    problems = []
    different = (approved != mine).any(axis=2)
    if different.any():
        ys, xs = np.where(different)
        problems.append(f"{different.sum()} pixels differ from the approved picture, x {xs.min() / SIZES[size]:.0f} to "
                        f"{xs.max() / SIZES[size]:.0f}, y {ys.min() / SIZES[size]:.0f} to {ys.max() / SIZES[size]:.0f}")
        picture = np.vstack([mine, approved, np.where(different[..., None], [255, 0, 0], mine // 4)])
        Image.fromarray(picture.astype(np.uint8)).save(out / f"{state}_{size}_approved.png")
    if sorted(path.with_suffix(".txt").read_text().splitlines()) != sorted(touch_areas(printed)):
        problems.append("the touch areas differ from the approved ones")
    return problems


def approve(size, state, ours, printed):
    path = HERE / "approved" / size / f"{state}.png"
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(ours[:approved_height(size, state)].astype(np.uint8)).save(path, optimize=True)
    path.with_suffix(".txt").write_text("\n".join(touch_areas(printed)) + "\n", newline="\n")


def check(render, size, state, only, out, approving):
    scale = SIZES[size]
    reference = HERE / "reference" / size
    ours_path = out / f"{state}_{size}.png"
    run = subprocess.run([str(render), state, str(ours_path)], capture_output=True, text=True, timeout=60)
    if run.returncode:
        return [f"render failed with code {run.returncode}: {(run.stdout + run.stderr).strip()[:300]}"]
    ours = load(ours_path)
    if approving:
        approve(size, state, ours, run.stdout)
        return []
    designed, log = design_of(reference, state)
    if log is None:
        return check_approved(size, state, ours, run.stdout, out)
    design = load(reference / f"{designed}.png")
    texts = log["texts"]
    counts = np.ones(ours.shape[:2], bool)
    if only:
        counts[:] = False
        for x, y, w, h in only:
            counts[round(y * scale):round((y + h) * scale), round(x * scale):round((x + w) * scale)] = True
    main_screen = is_main_screen(state)
    if main_screen:
        counts[:round(OWN_LAYOUT_HEIGHT * scale)] = False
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
    if not main_screen:
        problems += check_touch(log["hits"], run.stdout, only)
    else:
        below = [(0, OWN_LAYOUT_HEIGHT - 10, 1000, 200)]
        problems += check_touch(log["hits"], run.stdout, only or below)
        if not state.startswith(NOT_IN_DESIGN):
            problems += check_own_touch(log["hits"], run.stdout)
            problems += check_texts(texts, letters)
        problems += check_approved(size, state, ours, run.stdout, out)
    mask_cursor(log["hits"], words, ours, design, scale)
    mask_triangles(texts, words, ours, design, scale)
    difference = np.abs(ours - design).max(axis=2)
    different = difference > np.where(plain(design) & ~words, 0, EDGE_LIMIT)
    wrong = different & ~words & counts
    if wrong.sum() > 1 or difference[wrong].max(initial=0) > STRAY:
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
    parser.add_argument("--approve", action="store_true", help="save ours as approved instead of comparing")
    parser.add_argument("--only", action="append", type=lambda s: tuple(float(v) for v in s.split(",")))
    parser.add_argument("--size", choices=SIZES, action="append")
    parser.add_argument("--out", type=pathlib.Path, help="folder for the pictures: ours, design, difference")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf8")
    out = args.out or args.build / "pictures"
    out.mkdir(parents=True, exist_ok=True)
    def every_state(size):
        folders = (HERE / "reference" / size, HERE / "approved" / size)
        return sorted({p.stem for folder in folders for p in folder.glob("*.png")})
    jobs = [(size, state) for size in args.size or SIZES for state in args.states or every_state(size)
            if not args.approve or is_main_screen(state)]
    render = {size: args.build / f"render_{size}{'.exe' if sys.platform == 'win32' else ''}" for size in SIZES}
    with ThreadPoolExecutor(8) as pool:
        results = list(pool.map(lambda j: check(render[j[0]], *j, args.only, out, args.approve), jobs))
    for (size, state), problems in zip(jobs, results):
        print(f"{'DIFFERS' if problems else 'equal  '} {size:9} {state}")
        for problem in problems:
            print("          ", problem)
    return 1 if any(results) else 0


if __name__ == "__main__":
    sys.exit(main())
