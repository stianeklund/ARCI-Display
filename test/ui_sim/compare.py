"""Draws states of the UI with the real firmware code and compares them with the design and with our approved pictures.

    python compare.py BUILD_DIR                         every state that has a reference picture
    python compare.py BUILD_DIR SSB_receive             some states
    python compare.py BUILD_DIR SSB_receive --only 16,380,340,60    one part of the screen, in logical units
    python compare.py BUILD_DIR --approve [state...]    save the pictures of the main screen as approved, after looking at them

The settings, and the main screen below the frequencies, must be as in reference/, the design. Everything outside the
words must be equal. A word may differ a little, because the browser places letters on parts of a pixel, but its ink
must start and end at the same place. Every touch area of the design must exist with the same size, and no others but
STILL_ANSWERS.

The top panel and the frequencies are no longer drawn as in the design. There the design only decides the texts and the
touch areas: all of them must be there, and no others. How it looks is in approved/, pictures and touch areas of our
own firmware, which must be the same to the last pixel. Needs: pip install pillow numpy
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
OLD_UNLIT, UNLIT = (0x272B31, 0x363B43)     # The design, and the lighter one we use
OWN_LAYOUT_HEIGHT = 368  # Above this the main screen has its own layout
# Beside one large meter the filter keeps its title and width while the place that is turned in it is a text
FILTER_STAYS = {"Large_Choose_AGC_turn_low_cut", "Large_Turn_low_cut_as_text", "Large_Turn_notch_as_text"}
FILTER_TEXTS = ["FILTER A", "2.6k"]
# AUTO is not available in CW, but a touch on it says why
STILL_ANSWERS = {("800x480", "Set_notch_in_CW"): [(87.0, 371.0, 74.0, 55.0)], ("1280x720", "Set_notch_in_CW"): [(87.3, 371.3, 74.0, 54.0)]}
# What FM does not have is dim but says why, as plan.md has it. The design has an AGC in FM, and a NOTCH without touch
REFUSED_IN_FM = {"FM_receive", "Memory_channel"}
# The choices of the user before the name of a state, see states/main_screen.cpp
CHOICES = ("Large_", "Antenna_key_", "Names_off_", "Names_held_", "Functions_shown_")
# With names of the held F-keys the design has a lock without its word, in a place that our clock needs
ALSO_SHOWN = {"Names_held_Locked": ["LOCK"], "Names_held_Everything_on": ["LOCK"]}
# After the longest name the triangle stands a third of a pixel to the right: the parts of a pixel add up. Its x and width
AFTER_LONG_NAME = {("1280x720", "Antenna_key_Names_held_Long_names"): (795, 16)}
TYPED_IN = ("NAME", "CAT COMMANDS")     # Touch areas of the fields with a cursor. It stands after a word
CURSOR_Y, CURSOR_H = 29, 26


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


def without_choices(state):
    for choice in CHOICES:
        state = state.removeprefix(choice)
    return state


def is_main_screen(state):
    return not state.startswith(("Settings", "Edit", "New", "Confirm"))


def with_our_unlit(design):
    old, new = (screen_colors(np.array([[[c >> 16, c >> 8 & 255, c & 255]]]))[0, 0] for c in (OLD_UNLIT, UNLIT))
    design[(design == old).all(axis=2)] = new
    return design


def word_box(text, scale, shape):
    """Pixels around a word, with room for commas, wider letters and overshoot"""
    pad = 3 + min(3, text["w"] * 0.02)  # Less than there is to a triangle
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
    found = [f for f in found if all(any(abs(p - q) > 0.1 for p, q in zip(f, area)) for area in own)]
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


def check_texts(state, texts, letters):
    """Every text of the design in our own layout, and no other. The place does not matter"""
    lines = []  # Letters on one line, from left to right
    for code, x, y in sorted(letters, key=lambda letter: letter[2]):
        if y >= OWN_LAYOUT_HEIGHT:
            continue
        if not lines or y - lines[-1][-1][0] > 0.5:
            lines.append([])
        lines[-1].append((y, x, chr(int(code))))
    lines = ["".join(letter for _, _, letter in sorted(line, key=lambda i: i[1])) for line in lines]
    wanted = [t["str"] for t in texts if t["y"] < OWN_LAYOUT_HEIGHT] + (FILTER_TEXTS if state in FILTER_STAYS else [])
    wanted += ALSO_SHOWN.get(state, [])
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
    height = round(OWN_LAYOUT_HEIGHT * SIZES[size])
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
    Image.fromarray(ours[:round(OWN_LAYOUT_HEIGHT * SIZES[size])].astype(np.uint8)).save(path, optimize=True)
    path.with_suffix(".txt").write_text("\n".join(touch_areas(printed)) + "\n", newline="\n")


def check(render, size, state, only, out, approving):
    scale = SIZES[size]
    reference = HERE / "reference" / size
    ours_path = out / f"{state}_{size}.png"
    run = subprocess.run([str(render), state, str(ours_path)], capture_output=True, text=True, timeout=60)
    if run.returncode:
        return [f"render failed with code {run.returncode}: {(run.stdout + run.stderr).strip()[:300]}"]
    ours, design = load(ours_path), load(reference / f"{state}.png")
    if approving:
        approve(size, state, ours, run.stdout)
        return []
    log = json.loads((reference / f"{state}.json").read_text(encoding="utf8"))
    texts = log["texts"]
    counts = np.ones(ours.shape[:2], bool)
    if only:
        counts[:] = False
        for x, y, w, h in only:
            counts[round(y * scale):round((y + h) * scale), round(x * scale):round((x + w) * scale)] = True
    main_screen = is_main_screen(state)
    own_hits = []
    if main_screen:
        design = with_our_unlit(design)
        counts[:round(OWN_LAYOUT_HEIGHT * scale)] = False
    if without_choices(state) in REFUSED_IN_FM:
        agc = next(h for h in log["hits"] if h["name"] == "AGC")
        counts[:, round(agc["x"] * scale):round((agc["x"] + agc["w"]) * scale)] = False
        usual = json.loads((reference / "SSB_receive.json").read_text(encoding="utf8"))
        if "Functions_shown_" not in state:
            own_hits += [h for h in usual["hits"] if h["name"] == "NOTCH"]
    if state in FILTER_STAYS and "_as_text" in state:
        usual = json.loads((reference / "Large_SSB_receive.json").read_text(encoding="utf8"))
        own_hits += [h for h in usual["hits"] if h["name"] == "filter"]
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
    own = STILL_ANSWERS.get((size, state), [])
    if not main_screen:
        problems += check_touch(log["hits"], run.stdout, only, own)
    else:
        below = [(0, OWN_LAYOUT_HEIGHT - 10, 1000, 200)]
        problems += check_touch(log["hits"], run.stdout, only or below, own)
        problems += check_own_touch(log["hits"] + own_hits, run.stdout)
        problems += check_texts(state, texts, letters)
        problems += check_approved(size, state, ours, run.stdout, out)
    if (size, state) in AFTER_LONG_NAME:
        x, w = AFTER_LONG_NAME[size, state]
        counts[:, round(x * scale):round((x + w) * scale)] = False
    mask_cursor(log["hits"], words, ours, design, scale)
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
    jobs = [(size, state) for size in args.size or SIZES
            for state in args.states or sorted(p.stem for p in (HERE / "reference" / size).glob("*.png"))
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
