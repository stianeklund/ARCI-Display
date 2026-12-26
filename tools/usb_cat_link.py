"""Connect a display built with sdkconfig.usb_cat to ARCI, or to a recording, over USB.

The display sends CAT and its log on one serial line. This program separates them.

  live    display <-> ARCI. Only reads pass, unless --control is given. Switch the radio on first.
  play    display <-> recording. Nothing reaches ARCI or the radio.

Examples:
  python tools/usb_cat_link.py live COM26 COM6 --log display.log --record radio.jsonl
  python tools/usb_cat_link.py play COM26 radio.jsonl --log display.log --seconds 60

Stop with Ctrl+C. The display's port is free for flashing afterwards.
"""

import argparse
import contextlib
import json
import re
import sys
import time

# Keep in step with LOG_START and LOG_END in main/log_over_cat.cpp
LOG_START = 0x1E
LOG_END = 0x1F

DISPLAY_BAUD = 115200
MAX_PENDING_BYTES = 4096
# Longer than MESSAGE_SIZE in main/log_over_cat.cpp, so the end marker was lost in a crash
MAX_LOG_BYTES = 400

# Live mode reads these itself. ARCI sends updates only to ports that ask with AI2;, and ARCI
# passes that setting on to the radio and to the console's own display.
FAST_READS = (0.2, b"IF;SM0;")
SLOW_READS = (1.0, b"FA;FB;FR;FT;MD;SH;SL;NB;NR;NT;GC;PC;RM;")

FRAME = re.compile(r"[A-Z]{2}[ -:<-~]{0,60};")
CAT_LINE = re.compile(rf"(?:{FRAME.pattern})+")

# Commands that only read. A bare command is not always a read: TX; keys the transmitter.
READ_COMMANDS = frozenset(
    f"{name};"
    for name in (
        "AC AI BP CG CN CT DA FA FB FL FR FS FT FW GC ID IF IS KS LK MC MD ML NB NL NR NT PA PC PL PR PS "
        "RA RG RL RM RT SD SH SL SP TO TP TS VX XO XT"
    ).split()
) | {"SM0;", "AG0;", "SQ0;"}
READ_WITH_NUMBER = re.compile(r"EX[0-9]{3}0000;|MR[01][0-9]{3};")
# The keys with their macros, and one macro. ARCI answers only the port that asked.
READ_MACROS = re.compile(r"MXA;|MXR(?:0[1-9]|[1-4][0-9]|50);")
UPDATE_SETTING = re.compile(r"AI[0-9];")


def is_read(frame):
    return bool(frame in READ_COMMANDS or READ_WITH_NUMBER.fullmatch(frame) or READ_MACROS.fullmatch(frame))


def may_forward(frame, control):
    """Decide whether a command from the display may go to ARCI."""
    if not FRAME.fullmatch(frame):
        return False
    # ARCI does not check which port UI commands come from: they would act on the console's own
    # display. AI and PS reach the radio, and PS; can wake it. LocalAnswers handles those two.
    if frame[:2] in ("UI", "AI", "PS"):
        return False
    return control or is_read(frame)


class LocalAnswers:
    """Answers the display's questions about updates and power, so they never reach ARCI."""

    def __init__(self):
        self._updates = "AI2;"

    def handles(self, frame):
        return frame in ("AI;", "PS;") or bool(UPDATE_SETTING.fullmatch(frame))

    def answer(self, frame):
        """Return the answer, or None for a setting."""
        if UPDATE_SETTING.fullmatch(frame):
            self._updates = frame
            return None
        return self._updates if frame == "AI;" else "PS1;"


class DisplayStream:
    """Splits what the display sends into log messages, CAT frames and other text."""

    def __init__(self):
        self._log = None
        self._line = bytearray()

    def feed(self, data):
        """Return a list of (kind, text), where kind is "log", "cat" or "other"."""
        out = []
        for byte in data:
            if byte == LOG_START:
                out.extend(self.finish())
                self._log = bytearray()
            elif self._log is not None:
                if byte == LOG_END:
                    out.append(("log", self._text(self._log)))
                    self._log = None
                else:
                    self._log.append(byte)
                    if len(self._log) > MAX_LOG_BYTES:
                        out.extend(self.finish())
            elif byte == 0x0A:
                out.extend(self._finish_line())
            elif len(self._line) < MAX_PENDING_BYTES:
                self._line.append(byte)
        return out

    def finish(self):
        """Return text that is still incomplete, such as a crash dump inside a log message."""
        out = self._finish_line()
        if self._log is not None:
            out.extend(("other", line) for line in self._text(self._log).splitlines() if line)
            self._log = None
        return out

    def _finish_line(self):
        text = self._text(self._line)
        self._line.clear()
        if not text:
            return []
        # Boot messages and crash dumps arrive without markers. Only a line that is nothing but
        # CAT frames may be treated as CAT.
        if CAT_LINE.fullmatch(text):
            return [("cat", frame) for frame in FRAME.findall(text)]
        return [("other", text)]

    @staticmethod
    def _text(data):
        return bytes(data).decode("utf-8", "replace").strip("\r\n")


class FrameStream:
    """Collects complete CAT frames from ARCI."""

    def __init__(self):
        self._pending = ""

    def feed(self, data):
        self._pending += data.decode("latin-1").replace("\r", "").replace("\n", "")
        *frames, self._pending = self._pending.split(";")
        self._pending = self._pending[-MAX_PENDING_BYTES:]
        return [frame + ";" for frame in frames if frame]


class Recording:
    """Radio data with times. Also answers the display's reads with the last value played."""

    def __init__(self, entries):
        if not entries:
            raise ValueError("the recording is empty")
        self._entries = entries
        self._next = 0
        self._loop_start = 0.0
        self._latest = {}
        self._local = LocalAnswers()
        for _, frame in reversed(entries):
            self._remember(frame)

    @classmethod
    def load(cls, path):
        with open(path, encoding="utf-8") as file:
            # The last line has no line end when the recording was cut off
            rows = [json.loads(line) for line in file if line.endswith("\n")]
        return cls([(row["t"], row["cat"]) for row in rows])

    def due(self, now):
        """Return the frames whose time has come. Starts again at the end."""
        out = []
        while now - self._loop_start >= self._entries[self._next][0]:
            frame = self._entries[self._next][1]
            self._remember(frame)
            out.append(frame)
            self._next += 1
            if self._next == len(self._entries):
                self._next = 0
                self._loop_start = now
                break
        return out

    def answer(self, frame):
        """Return the answer to a read, or None."""
        if self._local.handles(frame):
            return self._local.answer(frame)
        return self._latest.get(self._key(frame)) if is_read(frame) else None

    def _remember(self, frame):
        self._latest[self._key(frame)] = frame

    @staticmethod
    def _key(frame):
        # The answer to MXA; has all 12 places. With one place it is the answer to a change
        if frame.startswith("MXA"):
            return "MXA" if frame.count(",") in (0, 11) else frame
        # Number of the menu or the macro, and for memories the channel with its receive or transmit side
        return frame[: {"EX": 5, "MR": 6, "MX": 5}.get(frame[:2], 2)]


class Output:
    """Writes the display's log to the screen and to a file."""

    def __init__(self, path):
        self._start = time.monotonic()
        self._file = open(path, "w", encoding="utf-8") if path else None

    def write(self, kind, text):
        line = f"{time.monotonic() - self._start:9.3f} {kind:7} {text}"
        print(line.encode(sys.stdout.encoding or "utf-8", "replace").decode(sys.stdout.encoding or "utf-8"))
        if self._file:
            self._file.write(line + "\n")
            self._file.flush()

    def close(self):
        if self._file:
            self._file.close()


def open_port(name, baud, dtr=False):
    import serial

    port = serial.Serial()
    port.port = name
    port.baudrate = baud
    port.timeout = 0
    port.write_timeout = 1
    # On the display these lines drive reset and boot, so they must be off before the port opens
    port.dtr = dtr
    port.rts = False
    port.open()
    return port


def restart_display(display):
    display.rts = True
    time.sleep(0.1)
    display.rts = False


class Poller:
    """Tells which reads are due."""

    def __init__(self, *reads):
        self._reads = reads
        self._due = [0.0] * len(reads)

    def take(self, now):
        out = b""
        for index, (interval, frames) in enumerate(self._reads):
            if now >= self._due[index]:
                self._due[index] = now + interval
                out += frames
        return out


def run_live(args, display, output, end):
    record = open(args.record, "w", encoding="utf-8", buffering=1) if args.record else contextlib.nullcontext()
    with open_port(args.arci, 115200, dtr=True) as arci, record:
        restart_display(display)
        start = time.monotonic()
        from_display, from_arci = DisplayStream(), FrameStream()
        local, poller = LocalAnswers(), Poller(FAST_READS, SLOW_READS)
        while (now := time.monotonic()) < end:
            for kind, text in from_display.feed(display.read(4096)):
                if kind != "cat":
                    output.write(kind, text)
                elif local.handles(text):
                    display.write((local.answer(text) or "").encode("ascii"))
                elif may_forward(text, args.control):
                    arci.write(text.encode("ascii"))
                else:
                    output.write("blocked", text)
            arci.write(poller.take(now - start))
            for frame in from_arci.feed(arci.read(4096)):
                display.write(frame.encode("latin-1"))
                if args.record:
                    record.write(json.dumps({"t": round(now - start, 4), "cat": frame}) + "\n")
            time.sleep(0.002)
        for kind, text in from_display.finish():
            output.write(kind, text)


def run_play(args, display, output, end):
    recording = Recording.load(args.recording)
    restart_display(display)
    start = time.monotonic()
    from_display = DisplayStream()
    while time.monotonic() < end:
        for kind, text in from_display.feed(display.read(4096)):
            if kind != "cat":
                output.write(kind, text)
            elif answer := recording.answer(text):
                display.write(answer.encode("latin-1"))
        for frame in recording.due(time.monotonic() - start):
            display.write(frame.encode("latin-1"))
        time.sleep(0.002)
    for kind, text in from_display.finish():
        output.write(kind, text)


def parse_arguments():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    modes = parser.add_subparsers(dest="mode", required=True)
    live = modes.add_parser("live", help="connect the display to ARCI")
    live.add_argument("display", help="serial port of the display")
    live.add_argument("arci", help="serial port of ARCI")
    live.add_argument("--record", metavar="FILE", help="save the radio data for play")
    live.add_argument("--control", action="store_true", help="let touches on the display change the radio")
    play = modes.add_parser("play", help="connect the display to a recording")
    play.add_argument("display", help="serial port of the display")
    play.add_argument("recording")
    for mode in (live, play):
        mode.add_argument("--log", metavar="FILE", help="save the display's log")
        mode.add_argument("--seconds", type=float, help="stop after this time")
    return parser.parse_args()


def main():
    import serial

    args = parse_arguments()
    output = Output(args.log)
    display = open_port(args.display, DISPLAY_BAUD)
    end = time.monotonic() + args.seconds if args.seconds else float("inf")
    try:
        (run_live if args.mode == "live" else run_play)(args, display, output, end)
    except KeyboardInterrupt:
        pass
    except serial.SerialException as error:
        sys.exit(f"The connection was lost: {error}")
    finally:
        display.close()
        output.close()


if __name__ == "__main__":
    main()
