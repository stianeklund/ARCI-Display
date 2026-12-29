"""Run with: python -m unittest discover -s tools (needs numpy, but no sound device)"""

import unittest

import numpy as np

from usb_audio_check import (
    AMPLITUDE,
    DEVICE_TONE_HZ,
    RATE,
    ToneAnalyzer,
    TonePlayer,
    device_faults,
    find_devices,
    parse_device_line,
    pc_faults,
)

AT = RATE + 1234  # where the faults are put, not on a block border


def tone(seconds, ppm=0.0, seed=1):
    n = np.arange(int(seconds * RATE))
    noise = np.random.default_rng(seed).integers(-1, 2, len(n))
    return np.round(AMPLITUDE * np.sin(2 * np.pi * DEVICE_TONE_HZ * (1 + ppm * 1e-6) * n / RATE)) + noise


def analyze(samples, piece=441):
    analyzer = ToneAnalyzer(DEVICE_TONE_HZ)
    for start in range(0, len(samples), piece):
        analyzer.feed(samples[start:start + piece])
    analyzer.finish()
    return analyzer


class ToneAnalyzerTest(unittest.TestCase):
    def assertClean(self, analyzer):
        self.assertEqual((analyzer.glitches, analyzer.dropouts, analyzer.slip_samples), (0, 0, 0.0))

    def test_a_minute_of_clean_tone(self):
        analyzer = analyze(tone(60))
        self.assertClean(analyzer)
        self.assertGreater(analyzer.armed_blocks, 59800)

    def test_a_clock_50_ppm_off_is_no_glitch(self):
        for ppm in (-50, 50):
            with self.subTest(ppm=ppm):
                self.assertClean(analyze(tone(10, ppm)))

    def test_one_sample_dropped(self):
        analyzer = analyze(np.delete(tone(3), AT))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (1, 0))
        self.assertAlmostEqual(analyzer.slip_samples, 1, delta=0.1)

    def test_one_sample_repeated(self):
        samples = tone(3)
        analyzer = analyze(np.insert(samples, AT, samples[AT]))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (1, 0))
        self.assertAlmostEqual(analyzer.slip_samples, -1, delta=0.1)

    def test_a_packet_dropped(self):
        analyzer = analyze(np.delete(tone(3), np.s_[AT:AT + 48]))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (1, 0))
        # Phase shows the loss only modulo one period of 38.9 samples
        self.assertAlmostEqual(analyzer.slip_samples, 48 - RATE / DEVICE_TONE_HZ, delta=0.2)

    def test_a_block_repeated(self):
        samples = tone(3)
        analyzer = analyze(np.insert(samples, AT, samples[AT - 96:AT]))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (1, 0))

    def test_2_ms_of_silence(self):
        samples = tone(3)
        samples[AT:AT + 96] = 0
        analyzer = analyze(samples)
        self.assertIn(analyzer.glitches, (1, 2))
        self.assertEqual(analyzer.dropouts, 0)

    def test_a_fault_in_the_last_milliseconds_counts(self):
        samples = tone(2)
        self.assertEqual(analyze(np.delete(samples, len(samples) - 200)).glitches, 1)

    def test_start_and_stop_of_the_tone_are_no_glitch(self):
        silence = np.zeros(RATE // 2)
        analyzer = analyze(np.concatenate((silence, tone(1), silence)))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (0, 1))

    def test_a_glitch_before_a_dropout_is_kept(self):
        samples = np.delete(tone(2), AT)
        analyzer = analyze(np.concatenate((samples[:AT + 480], np.zeros(RATE))))
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (1, 1))

    def test_silence_is_never_a_pass(self):
        analyzer = analyze(np.zeros(5 * RATE))
        self.assertTrue(pc_faults(analyzer, {}, 5))

    def test_verdict_of_a_clean_run(self):
        analyzer = analyze(tone(5))
        self.assertEqual(pc_faults(analyzer, {"input_overflow": 0}, 5), [])
        self.assertEqual(len(pc_faults(analyzer, {"input_overflow": 1}, 5)), 1)


class TonePlayerTest(unittest.TestCase):
    def test_phase_continues_over_pieces_and_the_table_end(self):
        player = TonePlayer(DEVICE_TONE_HZ)
        out = np.zeros(2 * RATE + 100, dtype=np.int16)
        for start in range(0, len(out), 1000):
            player.fill(out[start:start + 1000])
        analyzer = analyze(out)
        self.assertEqual((analyzer.glitches, analyzer.dropouts), (0, 0))


class DeviceLinesTest(unittest.TestCase):
    GOOD = ("I (12000) USB_TEST: t=12 mounted=1 speed=hs out_on=1 in_on=1 out_glitch=0 out_drop=0 out_under=3 "
            "out_over=0 out_level=8000 in_over=0")

    def lines(self, *changes):
        good = parse_device_line(self.GOOD)
        return [(5.0 + 10 * i, {**good, "t": 12 + 10 * i, **change}) for i, change in enumerate(changes)]

    def test_parses_only_test_lines(self):
        values = parse_device_line(self.GOOD)
        self.assertEqual((values["t"], values["speed"], values["out_under"]), (12, "hs", 3))
        self.assertIsNone(parse_device_line("I (5) wifi: t=3"))

    def test_counts_from_the_start_may_stay(self):
        self.assertEqual(device_faults(self.lines({}, {})), [])

    def test_faults(self):
        for change in ({"out_under": 4}, {"out_glitch": 1}, {"out_drop": 1}, {"out_over": 1}, {"in_over": 1},
                       {"mounted": 0}, {"out_level": 0}, {"t": 1}):
            with self.subTest(change=change):
                self.assertTrue(device_faults(self.lines({}, change)))

    def test_a_glitch_in_the_first_line_counts(self):
        self.assertTrue(device_faults(self.lines({"out_glitch": 1}, {"out_glitch": 1})))

    def test_no_lines_is_a_fault(self):
        self.assertTrue(device_faults([]))


class FindDevicesTest(unittest.TestCase):
    HOSTAPIS = [{"name": "MME"}, {"name": "Windows WASAPI"}]

    @staticmethod
    def device(name, hostapi, inputs, outputs):
        return {"name": name, "hostapi": hostapi, "max_input_channels": inputs, "max_output_channels": outputs}

    def test_takes_only_the_wasapi_devices_of_the_display(self):
        devices = [
            self.device("Speakers (ARCI Radio)", 0, 0, 1),
            self.device("Speakers (Other)", 1, 0, 2),
            self.device("Microphone (ARCI Radio)", 1, 1, 0),
            self.device("Speakers (ARCI Radio)", 1, 0, 1),
        ]
        self.assertEqual(find_devices(devices, self.HOSTAPIS), (2, 3))

    def test_never_falls_back(self):
        with self.assertRaises(LookupError):
            find_devices([self.device("Speakers (Other)", 1, 2, 2)], self.HOSTAPIS)


if __name__ == "__main__":
    unittest.main()
