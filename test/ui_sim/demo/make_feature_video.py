"""Makes the video of the features: runs feature_demo for each scene, draws the knob and the captions around its
pictures, then joins the scenes.

    python test/ui_sim/demo/make_feature_video.py <build>/feature_demo.exe <sound folder> <out folder>

The sound folder has ssb.wav, ft8_40m.wav, cw.wav and placeholder_mic.wav, 48 kHz mono 16 bit. They are
only drawn, in the waterfall and the meters: the video has no sound. The out folder gets arci-display-features.mp4 and
stills/.
Needs pillow, numpy and imageio-ffmpeg (which brings its own ffmpeg).
"""
import calendar
import json
import subprocess
import sys
import wave
from collections import namedtuple
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from pathlib import Path

import imageio_ffmpeg
import numpy as np
from PIL import Image, ImageDraw, ImageFont

# sound: what the radio receives. start: where the scene begins in that file, in s. clock: s on the screen's clock
# behind the first scene
Scene = namedtuple("Scene", "name sound start clock")
SCENES = [
    Scene("knob", "ssb.wav", 18, 0),
    Scene("settings", "ssb.wav", 30, 31),
    Scene("beside", "ssb.wav", 20, 58),  # Sends the microphone
    Scene("ft8", "ft8_40m.wav", 40, 82),
    Scene("cw", "cw.wav", 20, 98),
    Scene("transmit", "ssb.wav", 30, 112),  # Sends the microphone
]
MICROPHONE = "placeholder_mic.wav"
END_TITLE = "ARCI-Display"
END_LINES = ["Rendered on a PC with the display's own code.", "Waterfall: ESP32-P4 with the client of a radio unit."]
END_S = 3

FPS = 60
RATE = 48000
SCREEN = (1280, 720)
CANVAS = (1920, 1080)
AT = (56, 110)                    # The display on the canvas
PANEL = (1392, 110, 472, 720)     # The knob: x, y, width, height
CAPTION_Y = 874
BACK, BEZEL, PANEL_BACK = (15, 17, 20), (44, 48, 54), (24, 27, 31)
WHITE, GRAY, AMBER = (240, 242, 245), (150, 157, 166), (255, 176, 32)
OUTER, INNER = 172, 104           # Radii of the two halves
PICTURE_FADE = 15                 # Pictures
CLOCK = calendar.timegm((2027, 1, 1, 18, 40, 0))  # The screen shows UTC: its clock at the start, the same on every PC
FFMPEG = imageio_ffmpeg.get_ffmpeg_exe()

_v = np.arange(65536, dtype=np.uint32)
_r, _g, _b = _v >> 11, (_v >> 5) & 63, _v & 31
RGB = np.stack([_r << 3 | _r >> 2, _g << 2 | _g >> 4, _b << 3 | _b >> 2], axis=1).astype(np.uint8)


@lru_cache(None)
def font(size, bold=False):
    return ImageFont.truetype("seguisb.ttf" if bold else "segoeui.ttf", size)


def encoder(out):
    """ffmpeg that takes the pictures of the video on its input"""
    return subprocess.Popen(
        [FFMPEG, "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{CANVAS[0]}x{CANVAS[1]}",
         "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-threads", "2",
         "-vf", "scale=out_color_matrix=bt709", "-colorspace", "bt709", "-color_primaries", "bt709",
         "-color_trc", "bt709", "-pix_fmt", "yuv420p", str(out)], stdin=subprocess.PIPE)


def faded(image, count, pictures):
    share = min(1.0, (count + 1) / PICTURE_FADE, (pictures - count) / PICTURE_FADE)
    return image if share >= 1 else Image.blend(Image.new("RGB", CANVAS, BACK), image, share)


@lru_cache(8)
def background(title, text, voice, note, tag):
    for line, size, bold in ((title, 54, True), (text, 38, False)):
        if font(size, bold).getlength(line) > CANVAS[0] - 2 * AT[0]:
            raise SystemExit(f"too long for the picture: {line}")
    image = Image.new("RGB", CANVAS, BACK)
    draw = ImageDraw.Draw(image)
    draw.text((AT[0], 36), "ARCI-Display", font=font(34, True), fill=WHITE)
    if voice:
        draw.text((AT[0] + 250, 40), "made-up microphone sound", font=font(28), fill=GRAY)
    if note:
        draw.text((CANVAS[0] - AT[0], 40), "ESP32-P4 with the radio unit client", font=font(28), fill=GRAY, anchor="ra")
    if tag:
        middle = AT[0] + SCREEN[0] // 2
        half = int(font(40, True).getlength(tag)) // 2 + 32
        draw.rounded_rectangle((middle - half, 26, middle + half, 86), 30, fill=AMBER)
        draw.text((middle, 55), tag, font=font(40, True), fill=BACK, anchor="mm")
    x, y = AT
    draw.rounded_rectangle((x - 12, y - 12, x + SCREEN[0] + 11, y + SCREEN[1] + 11), 16, fill=BEZEL)
    draw.text((AT[0], CAPTION_Y), title, font=font(54, True), fill=AMBER)
    draw.text((AT[0], CAPTION_Y + 78), text, font=font(38), fill=WHITE)
    return image


def dial(draw, center, radius, angle, fill, edge, mark, ridges):
    x, y = center
    draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=fill, outline=edge, width=6)
    for i in range(ridges):
        a = np.radians(angle + i * 360 / ridges)
        s, c = np.sin(a), -np.cos(a)
        draw.line((x + s * (radius - 22), y + c * (radius - 22), x + s * (radius - 8), y + c * (radius - 8)), fill=edge, width=4)
    a = np.radians(angle)
    s, c = np.sin(a), -np.cos(a)
    draw.line((x + s * (radius - 56), y + c * (radius - 56), x + s * (radius - 12), y + c * (radius - 12)), fill=mark, width=14)


@lru_cache(64)
def panel(outer_angle, inner_angle, outer, inner, down, held, left, whole):
    w, h = PANEL[2], PANEL[3]
    image = Image.new("RGB", (w * 2, h * 2), PANEL_BACK)  # Twice as large, for smooth edges
    draw = ImageDraw.Draw(image)
    center = (w, 620)
    dial(draw, center, OUTER * 2, outer_angle, (52, 57, 64), AMBER if outer else (92, 99, 108), AMBER if outer else WHITE, 40)
    radius = (INNER - 6 if down else INNER) * 2
    dial(draw, center, radius, inner_angle, AMBER if down else (78, 85, 94), AMBER if inner else (124, 132, 142),
         BACK if down else AMBER if inner else WHITE, 24)
    image = image.resize((w, h), Image.LANCZOS)
    draw = ImageDraw.Draw(image)

    def label(y, text, size, color, bold=True):
        draw.text((w // 2, y), text, font=font(size, bold), fill=color, anchor="mm")

    label(48, "FILTER / MULTI", 40, WHITE)
    label(104, "WIDTH, outer ring", 30, AMBER if outer else GRAY)
    label(522, "SHIFT, inner knob", 30, AMBER if inner else GRAY)
    label(570, "HELD" if held else "PUSHED" if down else "push or hold", 30, AMBER if down else GRAY)
    if left > 0:
        label(636, f"closes in {left / 1000:.1f} s", 34, WHITE)
        x0, x1, y = 56, w - 56, 672
        draw.rounded_rectangle((x0, y, x1, y + 14), 7, fill=(52, 57, 64))
        end = x0 + (x1 - x0) * left / whole
        if end - x0 >= 14:
            draw.rounded_rectangle((x0, y, end, y + 14), 7, fill=AMBER)
    return image


def compose(state, screen):
    image = background(state["title"], state["text"], bool(state["voice"]), bool(state["waterfall"]), state["tag"]).copy()
    if state["finger"]:
        screen = screen.copy()
        mask = Image.new("L", SCREEN, 0)
        x, y = state["x"], state["y"]
        ImageDraw.Draw(mask).ellipse((x - 38, y - 38, x + 38, y + 38), fill=130)
        screen.paste(WHITE, (0, 0), mask)
    image.paste(screen, AT)
    left = (state["left"] + 99) // 100 * 100  # As fine as its text, so that few panels are drawn
    image.paste(panel(round(state["outer"], 1), round(state["inner"], 1), state["outer_lit"], state["inner_lit"],
                      state["down"], state["held"], left, state["whole"]), PANEL[:2])
    return image


def read_wave(path):
    with wave.open(str(path), "rb") as file:
        if (file.getnchannels(), file.getsampwidth(), file.getframerate()) != (1, 2, RATE):
            raise SystemExit(f"{path}: 48 kHz mono 16 bit is wanted")
        return np.frombuffer(file.readframes(file.getnframes()), "<i2")


def render(job):
    """One scene: <out>/work/<name>.mp4, and the stills."""
    program, sounds, out, index = job
    scene = SCENES[index]
    work = out / "work"
    radio, microphone = work / f"{scene.name}.radio.s16", work / f"{scene.name}.mic.s16"
    radio.write_bytes(read_wave(sounds / scene.sound).tobytes())
    microphone.write_bytes(read_wave(sounds / MICROPHONE).tobytes())
    with (work / f"{scene.name}.log").open("w") as log:
        demo = subprocess.Popen([program, scene.name, radio, microphone, str(scene.start),
                                 str(int(CLOCK) + scene.clock)], stdout=subprocess.PIPE, stderr=log)
        video = encoder(work / f"{scene.name}.mp4")
        states, size, screen, last, picture = [], SCREEN[0] * SCREEN[1] * 2, None, None, None
        pending = None  # The picture before this one, held back until it is known whether it is the last but 15
        held = []
        while line := demo.stdout.readline():
            state = json.loads(line)
            if state["new"]:
                data = demo.stdout.read(size)
                if len(data) != size:
                    raise SystemExit(f"{scene.name}: the last picture is cut off")
                screen = Image.fromarray(RGB[np.frombuffer(data, np.uint16)].reshape(SCREEN[1], SCREEN[0], 3))
            drawn = {key: value for key, value in state.items() if key not in ("new", "still", "jump")}
            if state["new"] or drawn != last:
                last, picture = drawn, compose(state, screen)
            count = len(states)
            states.append(state)
            if state["still"]:
                number = sum(s["still"] for s in states)
                picture.save(out / "stills" / f"{index + 1}_{scene.name}_{number}.png")
            held.append((count, picture))  # The last 15 wait: only at the end is it known where they are
            if len(held) > PICTURE_FADE:
                at, pending = held.pop(0)
                video.stdin.write(faded(pending, at, sys.maxsize).tobytes())
        if demo.wait() != 0:
            raise SystemExit(f"{scene.name}: feature_demo failed, see {log.name}")
    pictures = len(states)
    for at, pending in held:
        video.stdin.write(faded(pending, at, pictures).tobytes())
    video.stdin.close()
    if video.wait() != 0:
        raise SystemExit(f"{scene.name}: ffmpeg failed")

    for file in (radio, microphone):
        file.unlink()

    # Where each caption begins and where time jumps, in pictures of this scene
    captions = [(i, s["title"]) for i, s in enumerate(states) if i == 0 or s["title"] != states[i - 1]["title"]]
    jumps = [i for i, s in enumerate(states) if s["jump"]]
    return scene.name, pictures, captions, jumps


def end_card(out):
    image = Image.new("RGB", CANVAS, BACK)
    draw = ImageDraw.Draw(image)
    draw.text((CANVAS[0] // 2, 430), END_TITLE, font=font(110, True), fill=AMBER, anchor="mm")
    for i, line in enumerate(END_LINES):
        draw.text((CANVAS[0] // 2, 590 + 70 * i), line, font=font(44), fill=WHITE, anchor="mm")
    image.save(out / "stills" / f"{len(SCENES) + 1}_end.png")
    video = encoder(out / "work" / "end.mp4")
    for count in range(END_S * FPS):
        video.stdin.write(faded(image, count, END_S * FPS).tobytes())
    video.stdin.close()
    if video.wait() != 0:
        raise SystemExit("end card: ffmpeg failed")


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    program, sounds, out = (Path(arg).resolve() for arg in sys.argv[1:])
    work = out / "work"
    work.mkdir(parents=True, exist_ok=True)
    (out / "stills").mkdir(parents=True, exist_ok=True)
    for old in (out / "stills").glob("*.png"):
        old.unlink()
    with ProcessPoolExecutor(4) as pool:
        reports = list(pool.map(render, [(program, sounds, out, i) for i in range(len(SCENES))]))
    end_card(out)

    total = 0
    for name, pictures, captions, jumps in reports:
        print(f"{total / FPS:6.2f} s  {name}: {pictures} pictures")
        for at, title in captions:
            print(f"    {(total + at) / FPS:6.2f} s  {title}")
        if jumps:
            print("    cuts at " + ", ".join(f"{(total + at) / FPS:.2f}" for at in jumps) + " s")
        total += pictures
    print(f"{total / FPS:6.2f} s  end")

    names = [scene.name for scene in SCENES] + ["end"]
    (work / "list.txt").write_text("".join(f"file '{name}.mp4'\n" for name in names))
    video = out / "arci-display-features.mp4"
    subprocess.run([FFMPEG, "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", str(work / "list.txt"),
                    "-c", "copy", "-movflags", "+faststart", str(video)], check=True)
    print(f"{video}: {(total + END_S * FPS) / FPS:.1f} s")


if __name__ == "__main__":
    main()
