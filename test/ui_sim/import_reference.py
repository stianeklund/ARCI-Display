"""Copies pictures of the mockup to the reference folder, in the colours a 16-bit screen can show.

    python import_reference.py IMAGES_DIR [state...]     IMAGES_DIR has the folders 800x480 and 1280x720
"""
import json
import pathlib
import sys

import numpy as np
from PIL import Image

from compare import HERE, SIZES, load, screen_colors

source, states = pathlib.Path(sys.argv[1]), sys.argv[2:]
for size in SIZES:
    target = HERE / "reference" / size
    target.mkdir(parents=True, exist_ok=True)
    for picture in sorted((source / size).glob("*.png")):
        # The settings are no longer those of the mockup: their pictures are our own renders
        if picture.stem.startswith("Settings_") or states and picture.stem not in states:
            continue
        Image.fromarray(screen_colors(load(picture)).astype(np.uint8)).save(target / picture.name, optimize=True)
        log = json.loads(picture.with_suffix(".json").read_text(encoding="utf8"))
        lines = lambda items: "[\n" + ",\n".join(json.dumps(i, ensure_ascii=False) for i in items) + "\n]"
        (target / f"{picture.stem}.json").write_text(
            f'{{"W": {log["W"]}, "texts": {lines(log["texts"])}, "hits": {lines(log["hits"])}}}\n', encoding="utf8", newline="\n")
