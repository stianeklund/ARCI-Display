#!/usr/bin/env python3
"""Makes PNG files of the pictures that a build with screen_dump.cpp writes to the log.

    python tools/screen_dump/screen_dump.py COM28 screen.png      reads the board until a whole picture has come
    python tools/screen_dump/screen_dump.py serial.log screen.png  reads a recorded log

More than one picture in a log: screen.png, screen-2.png and so on. Missing rows are reported and shown in magenta.
A port needs pyserial, which the Python of ESP-IDF has. The board is not restarted, unless --restart is given.
"""
import argparse
import base64
import binascii
import re
import struct
import sys
import time
import zlib
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*m")
BEGIN = re.compile(r"SCREENDUMP BEGIN width=(\d+) height=(\d+)")
END = re.compile(r"SCREENDUMP END")
DATA = re.compile(r"SCREENDUMP (\d+) ([A-Za-z0-9+/]+={0,2})\s*$")
MAGENTA = b"\xff\x00\xff"


def port_lines(name, seconds, restart):
    import serial

    port = serial.Serial()
    port.port, port.baudrate, port.timeout = name, 115200, 0.5
    port.dtr = port.rts = False  # Otherwise opening it restarts the board
    port.open()
    if restart:
        port.rts = True
        time.sleep(0.1)
        port.rts = False
    end = time.monotonic() + seconds
    rest = b""
    with port:
        while time.monotonic() < end:
            *lines, rest = (rest + port.read(4096)).split(b"\n")
            for line in lines:
                yield line.decode("utf-8", errors="replace")


def read_pictures(lines):
    """Yields width, height, the rows' bytes and whether the end was seen, for each picture."""
    size, rows = None, {}
    for line in lines:
        line = ANSI.sub("", line).rstrip("\r\n")
        if begin := BEGIN.search(line):
            if size is not None:
                yield *size, rows, False
            size, rows = (int(begin[1]), int(begin[2])), {}
        elif size is None:
            continue
        elif END.search(line):
            yield *size, rows, True
            size = None
        elif data := DATA.search(line):
            try:
                rows.setdefault(int(data[1]), bytearray()).extend(base64.b64decode(data[2], validate=True))
            except binascii.Error:
                pass  # A damaged line leaves its row short
    if size is not None:
        yield *size, rows, False


def make_png(width, height, rows):
    """Returns the file and the number of rows that are missing or not whole."""
    colours = [bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)) for v in range(65536)]
    picture, missing = bytearray(), 0
    for y in range(height):
        row = rows.get(y, b"")
        picture.append(0)  # PNG: this row is not filtered
        if len(row) == 2 * width:
            picture += b"".join(colours[v] for v in struct.unpack(f"<{width}H", row))
        else:
            picture += MAGENTA * width
            missing += 1

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    png = chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(picture))) + chunk(b"IEND", b"")
    return b"\x89PNG\r\n\x1a\n" + png, missing


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", help="a serial port or a log file")
    parser.add_argument("png", type=Path)
    parser.add_argument("--pictures", type=int, default=1, help="how many to wait for on a port (1)")
    parser.add_argument("--seconds", type=float, default=600, help="how long to wait on a port (600)")
    parser.add_argument("--restart", action="store_true", help="restart the board first")
    args = parser.parse_args()

    from_file = Path(args.source).is_file()
    if from_file:
        lines = Path(args.source).read_text(encoding="utf-8", errors="replace").split("\n")
    else:
        lines = port_lines(args.source, args.seconds, args.restart)

    count, whole = 0, True
    for width, height, rows, ended in read_pictures(lines):
        count += 1
        png, missing = make_png(width, height, rows)
        name = args.png if count == 1 else args.png.with_stem(f"{args.png.stem}-{count}")
        name.write_bytes(png)
        print(f"{name}: {width}x{height}" + (f", {missing} rows missing" if missing else ""), flush=True)
        whole = whole and ended and not missing
        if not from_file and count == args.pictures:
            break
    if count == 0:
        sys.exit("No picture came")
    return 0 if whole else 1


if __name__ == "__main__":
    sys.exit(main())
