"""Check that the display's USB sound card loses, repeats or slips no sound in either direction.

Plays 1367 Hz to "ARCI Radio", records the 1234 Hz it sends, and judges both directions.
Needs numpy, sounddevice and pyserial. Only the WASAPI devices named "ARCI Radio" are used.

Examples:
  python tools/usb_audio_check.py --list
  python tools/usb_audio_check.py --minutes 60 --log COM28 --csv windows.csv

PASS gives exit code 0, everything else 1.
"""

import argparse
import csv
import queue
import sys
import time

import numpy as np

RATE = 48000
PC_TONE_HZ = 1367  # played to the device
DEVICE_TONE_HZ = 1234  # recorded from the device
AMPLITUDE = 8000
DEVICE_NAME = "ARCI Radio"
HOST_API = "Windows WASAPI"

BLOCK = 48  # 1 ms, also the hold-off between two disturbed stretches
RESIDUAL_LIMIT = 200  # a clean tone stays below 5, one lost sample gives about 1000
LEVEL_LIMIT = 500
ARM_BLOCKS = 100  # 100 ms of steady tone before anything counts
ABSENT_BLOCKS = 10  # 10 ms of low level: the tone is gone
WINDOW_BLOCKS = 10  # 10 ms for one phase measurement
PHASE_NOISE_RAD = 0.025  # also above the drift of 250 ppm in one window
PHASE_JUMP_SAMPLES = 0.5

REPORT_SECONDS = 10
START_GRACE_SECONDS = 2
LAST_LINE_WAIT_SECONDS = 12
NO_DATA_SECONDS = 2
LOG_PREFIX = "USB_TEST:"
LOG_BAUD = 115200
# True: startup may raise it, so the first line after the grace time is the base. False: must stay 0.
DEVICE_COUNTERS = {"out_glitch": False, "out_drop": False, "out_under": True, "out_over": True, "in_over": True}
FLAG_NAMES = ("input_underflow", "input_overflow", "output_underflow", "output_overflow")


class ToneAnalyzer:
    """Finds glitches, dropouts and phase slips in a recorded sine, fed in pieces of any size."""

    def __init__(self, frequency, rows=None):
        self.glitches = 0
        self.dropouts = 0
        self.slip_samples = 0.0  # positive: samples lost. Known only modulo one tone period
        self.armed_blocks = 0
        self.first_armed_block = None
        self._step = 2 * np.pi * frequency / RATE
        self._rows = rows  # called with (time, peak, residual, phase) for each window
        self._rest = np.zeros(0)
        self._history = np.zeros(2)
        self._block = 0
        self._steady = 0
        self._quiet = 0
        self._armed = False
        self._pending = []  # blocks where a glitch began, not yet told apart from the tone stopping
        self._last_disturbed = -2
        self._window = []
        self._window_residual = 0.0
        self._hann = np.hanning(BLOCK * WINDOW_BLOCKS)
        self._phase = None
        self._jump = 0.0

    def feed(self, samples):
        data = np.concatenate((self._rest, np.asarray(samples, dtype=np.float64)))
        count = len(data) // BLOCK
        self._rest = data[count * BLOCK:]
        if not count:
            return
        data = data[:count * BLOCK]
        joined = np.concatenate((self._history, data))
        self._history = joined[-2:]
        residual = np.abs(joined[2:] - 2 * np.cos(self._step) * joined[1:-1] + joined[:-2])
        blocks = data.reshape(count, BLOCK)
        peaks = np.abs(blocks).max(axis=1)
        for block, peak, worst in zip(blocks, peaks, residual.reshape(count, BLOCK).max(axis=1)):
            self._add_block(block, peak, worst)

    def finish(self):
        """Count what is still undecided."""
        self.glitches += len(self._pending)
        self._pending.clear()
        self._end_jump()

    def _add_block(self, block, peak, residual):
        number = self._block
        self._block += 1
        self._quiet = self._quiet + 1 if peak < LEVEL_LIMIT else 0
        disturbed = residual > RESIDUAL_LIMIT
        if self._armed:
            if disturbed:
                if number - self._last_disturbed > 1:
                    self._pending.append(number)
                self._last_disturbed = number
            if self._quiet >= ABSENT_BLOCKS:
                self._disarm(number - self._quiet)
            else:
                self.armed_blocks += 1
                while self._pending and number - self._pending[0] > ABSENT_BLOCKS + 1:
                    self._pending.pop(0)
                    self.glitches += 1
        else:
            self._steady = 0 if disturbed or peak < LEVEL_LIMIT else self._steady + 1
            if self._steady >= ARM_BLOCKS:
                self._armed = True
                if self.first_armed_block is None:
                    self.first_armed_block = number
        self._add_to_window(block, residual)

    def _disarm(self, first_quiet_block):
        # What was disturbed right where the tone stopped is the stop itself
        self.glitches += sum(1 for began in self._pending if began < first_quiet_block - 1)
        self._pending.clear()
        self.dropouts += 1
        self._armed = False
        self._steady = 0
        self._phase = None
        self._jump = 0.0

    def _add_to_window(self, block, residual):
        self._window.append(block)
        self._window_residual = max(self._window_residual, residual)
        if len(self._window) < WINDOW_BLOCKS:
            return
        data = np.concatenate(self._window)
        start = self._block * BLOCK - len(data)
        phase = float(np.angle(np.sum(data * self._hann * np.exp(-1j * self._step * (start + np.arange(len(data)))))))
        if self._rows:
            self._rows((start / RATE, int(np.abs(data).max()), round(float(self._window_residual)), round(phase, 5)))
        self._window.clear()
        self._window_residual = 0.0
        if not self._armed or self._quiet:
            self._phase = None
            return
        if self._phase is not None:
            change = (phase - self._phase + np.pi) % (2 * np.pi) - np.pi
            if abs(change) > PHASE_NOISE_RAD:
                self._jump += change  # a jump inside a window shows up in two steps
            else:
                self._end_jump()
        self._phase = phase

    def _end_jump(self):
        samples = ((self._jump + np.pi) % (2 * np.pi) - np.pi) / self._step
        if abs(samples) >= PHASE_JUMP_SAMPLES:
            self.slip_samples += samples
        self._jump = 0.0


class TonePlayer:
    """Phase-continuous tone, copied out of a table of one second (a whole number of periods)."""

    def __init__(self, frequency):
        angle = 2 * np.pi * frequency * np.arange(RATE) / RATE
        self._table = np.round(AMPLITUDE * np.sin(angle)).astype(np.int16)
        self._position = 0

    def fill(self, out):
        done = 0
        while done < len(out):
            count = min(len(out) - done, RATE - self._position)
            out[done:done + count] = self._table[self._position:self._position + count]
            done += count
            self._position = (self._position + count) % RATE


class RateMeter:
    """Samples per second of a stream against the PC's clock."""

    def __init__(self):
        self._first = None
        self._last = None
        self._frames = 0

    def add(self, frames, now):
        if self._first is None:
            self._first = now
        else:
            self._frames += frames
        self._last = now

    def ppm(self):
        if self._first is None or self._last - self._first < 1:
            return 0.0
        return (self._frames / (self._last - self._first) / RATE - 1) * 1e6


def parse_device_line(line):
    """Return the values of a USB_TEST line, or None for any other line."""
    _, found, text = line.partition(LOG_PREFIX)
    if not found:
        return None
    values = {}
    for item in text.split():
        key, equals, value = item.partition("=")
        if not equals:
            continue
        try:
            values[key] = int(value)
        except ValueError:
            values[key] = value
    return values if "t" in values else None


def device_faults(lines):
    """Judge (seconds since the streams started, values) pairs collected from the device."""
    checked = [values for seconds, values in lines if seconds >= START_GRACE_SECONDS]
    if not checked:
        return [f"no device line after the first {START_GRACE_SECONDS} s"]
    faults = []
    times = [values["t"] for _, values in lines]
    if any(later < earlier for earlier, later in zip(times, times[1:])):
        faults.append("the device restarted")
    for key, from_first_line in DEVICE_COUNTERS.items():
        if any(key not in values for values in checked):
            faults.append(f"{key} is missing")
            continue
        base = checked[0][key] if from_first_line else 0
        if any(values[key] != base for values in checked):
            faults.append(f"{key} went from {base} to {max(values[key] for values in checked)}")
    for key in ("mounted", "out_on", "in_on"):
        if any(values.get(key) != 1 for values in checked):
            faults.append(f"{key} was not 1 all the time")
    if any(not isinstance(values.get("out_level"), int) or values["out_level"] < LEVEL_LIMIT for values in checked):
        faults.append("the device did not receive the tone")
    return faults


def pc_faults(analyzer, flags, seconds):
    faults = []
    if analyzer.first_armed_block is None:
        faults.append("the tone of the device was never heard")
    elif analyzer.armed_blocks * BLOCK / RATE < seconds - START_GRACE_SECONDS:
        faults.append(f"the tone was followed for only {analyzer.armed_blocks * BLOCK / RATE:.1f} of {seconds:.1f} s")
    if analyzer.glitches:
        faults.append(f"{analyzer.glitches} glitches")
    if analyzer.dropouts:
        faults.append(f"{analyzer.dropouts} dropouts")
    if abs(analyzer.slip_samples) >= PHASE_JUMP_SAMPLES:
        faults.append(f"phase slipped by {analyzer.slip_samples:+.1f} samples")
    faults += [f"PortAudio {name} {count} times" for name, count in flags.items() if count]
    return faults


def find_devices(devices, hostapis):
    """Return the indices (recording, playback) of the WASAPI devices of the display."""
    found = []
    for direction in ("max_input_channels", "max_output_channels"):
        matches = [
            index for index, device in enumerate(devices)
            if hostapis[device["hostapi"]]["name"] == HOST_API and DEVICE_NAME in device["name"] and device[direction] > 0
        ]
        if len(matches) != 1:
            kind = "recording" if direction == "max_input_channels" else "playback"
            raise LookupError(f'{len(matches)} WASAPI {kind} devices named "{DEVICE_NAME}", need exactly 1')
        found.append(matches[0])
    return tuple(found)


class DeviceLog:
    """Collects the USB_TEST lines from the serial port without resetting the board."""

    def __init__(self, port_name):
        import serial

        self._port = serial.Serial()
        self._port.port = port_name
        self._port.baudrate = LOG_BAUD
        self._port.timeout = 0
        # Before open(), or the board resets
        self._port.dtr = False
        self._port.rts = False
        self._port.open()
        self._port.reset_input_buffer()
        self._pending = b""
        self.lines = []

    def read(self, seconds):
        *complete, self._pending = (self._pending + self._port.read(self._port.in_waiting)).split(b"\n")
        for raw in complete:
            text = raw.decode("ascii", "replace").strip()
            values = parse_device_line(text)
            if values:
                print(text)
                self.lines.append((seconds, values))

    def close(self):
        self._port.close()


def run(args, sd):
    recording, playback = find_devices(sd.query_devices(), sd.query_hostapis())
    wasapi = sd.WasapiSettings(exclusive=args.exclusive)
    log = DeviceLog(args.log) if args.log else None
    csv_file = open(args.csv, "w", newline="", encoding="ascii") if args.csv else None
    rows = None
    if csv_file:
        writer = csv.writer(csv_file)
        writer.writerow(("seconds", "peak", "max_residual", "phase_rad"))
        rows = writer.writerow

    analyzer = ToneAnalyzer(DEVICE_TONE_HZ, rows)
    player = TonePlayer(PC_TONE_HZ)
    recorded = queue.SimpleQueue()
    flags = dict.fromkeys(FLAG_NAMES, 0)
    record_rate, play_rate = RateMeter(), RateMeter()

    def count_flags(status):
        for name in FLAG_NAMES:
            if getattr(status, name):
                flags[name] += 1

    def on_record(indata, frames, _time, status):
        count_flags(status)
        record_rate.add(frames, time.perf_counter())
        recorded.put(indata[:, 0].copy())

    def on_play(outdata, frames, _time, status):
        count_flags(status)
        play_rate.add(frames, time.perf_counter())
        player.fill(outdata[:, 0])

    def report(seconds):
        print(
            f"PC: t={seconds:.0f} glitch={analyzer.glitches} drop={analyzer.dropouts} "
            f"slip={analyzer.slip_samples:+.1f} flags={sum(flags.values())} "
            f"rec_ppm={record_rate.ppm():+.0f} play_ppm={play_rate.ppm():+.0f}",
            flush=True,
        )

    common = {"samplerate": RATE, "channels": 1, "dtype": "int16", "latency": "high", "extra_settings": wasapi}
    duration = args.minutes * 60
    stopped_early = None
    seconds = 0.0
    samples = 0
    try:
        with sd.OutputStream(device=playback, callback=on_play, **common):
            with sd.InputStream(device=recording, callback=on_record, **common):
                started = last_data = time.perf_counter()
                next_report = REPORT_SECONDS
                lines_at_end = None
                while True:
                    try:
                        chunk = recorded.get(timeout=0.2)
                        analyzer.feed(chunk)
                        samples += len(chunk)
                        last_data = time.perf_counter()
                    except queue.Empty:
                        if time.perf_counter() - last_data > NO_DATA_SECONDS:
                            stopped_early = "the recording stopped delivering sound"
                            break
                    seconds = time.perf_counter() - started
                    if log:
                        log.read(seconds)
                    if seconds >= next_report:
                        report(seconds)
                        next_report += REPORT_SECONDS
                    if seconds < duration:
                        continue
                    if not log:
                        break
                    # Keep both streams open until the device has reported on the last part
                    if lines_at_end is None:
                        lines_at_end = len(log.lines)
                    if len(log.lines) > lines_at_end:
                        break
                    if seconds > duration + LAST_LINE_WAIT_SECONDS:
                        stopped_early = "the device sent no line at the end"
                        break
        while not recorded.empty():
            chunk = recorded.get()
            analyzer.feed(chunk)
            samples += len(chunk)
    except KeyboardInterrupt:
        stopped_early = "stopped by Ctrl+C"
    finally:
        if log:
            log.close()
        if csv_file:
            csv_file.close()

    analyzer.finish()
    report(seconds)
    if analyzer.first_armed_block is not None:
        print(f"start delay: {analyzer.first_armed_block * BLOCK / RATE:.3f} s of recording until the tone was steady")
    faults = [stopped_early] if stopped_early else []
    faults += pc_faults(analyzer, flags, samples / RATE)
    if log:
        faults += device_faults(log.lines)
    else:
        print("The device's direction was NOT checked: use --log")
    for fault in faults:
        print(f"  {fault}")
    print("FAIL" if faults else "PASS" if log else "PASS (recording only)")
    return 1 if faults else 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--minutes", type=float, default=1, help="length of the test (default 1)")
    parser.add_argument("--list", action="store_true", help="list the WASAPI devices and exit")
    parser.add_argument("--log", metavar="COMx", help="also collect and judge the device's USB_TEST lines")
    parser.add_argument("--exclusive", action="store_true", help="WASAPI exclusive mode instead of shared")
    parser.add_argument("--csv", metavar="FILE", help="write level, residual and phase of every 10 ms")
    args = parser.parse_args(argv)

    import sounddevice as sd

    if args.list:
        hostapis = sd.query_hostapis()
        for index, device in enumerate(sd.query_devices()):
            if hostapis[device["hostapi"]]["name"] == HOST_API:
                print(f"{index:3} in={device['max_input_channels']} out={device['max_output_channels']} {device['name']}")
        return 0
    try:
        return run(args, sd)
    except (LookupError, OSError, sd.PortAudioError) as error:
        print(f"FAIL: {error}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
