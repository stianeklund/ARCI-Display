"""Run with: python -m unittest discover -s tools"""

import json
import pathlib
import tempfile
import unittest

from usb_cat_link import (
    FAST_READS,
    READ_COMMANDS,
    SLOW_READS,
    DisplayStream,
    FrameStream,
    LocalAnswers,
    Poller,
    Recording,
    is_read,
    may_forward,
)

SPEC = pathlib.Path(__file__).parent.parent / "spec" / "ts590sg_cat_commands_v3.json"


class DisplayStreamTest(unittest.TestCase):
    def test_separates_log_and_cat(self):
        stream = DisplayStream()
        self.assertEqual(
            stream.feed(b"FA;\r\n\x1eI (12) UI: a;b\n\x1fIF;\r\n"),
            [("cat", "FA;"), ("log", "I (12) UI: a;b"), ("cat", "IF;")],
        )

    def test_data_may_arrive_one_byte_at_a_time(self):
        stream = DisplayStream()
        out = [item for byte in b"\x1elog\x1fNT;\r\n" for item in stream.feed(bytes([byte]))]
        self.assertEqual(out, [("log", "log"), ("cat", "NT;")])

    def test_all_questions_about_macros_on_one_line(self):
        frames = ["MXA;"] + [f"MXR{number:02d};" for number in range(1, 51)]
        self.assertEqual(DisplayStream().feed("".join(frames).encode("ascii") + b"\r\n"), [("cat", frame) for frame in frames])

    def test_a_line_cut_off_before_a_log_message_does_not_spoil_the_next_command(self):
        self.assertEqual(
            DisplayStream().feed(b"I (900) UART: Initia\x1elog\x1fGC;\r\n"),
            [("other", "I (900) UART: Initia"), ("log", "log"), ("cat", "GC;")],
        )

    def test_two_frames_on_one_line(self):
        self.assertEqual(DisplayStream().feed(b"SH;SL;\r\n"), [("cat", "SH;"), ("cat", "SL;")])

    def test_boot_messages_and_crash_dumps_are_never_cat(self):
        for line in (b"rst:0x1 (POWERON)", b"Guru Meditation Error: TX;", b"I (5) x: FA;", b"TX", b"\xff\xfeTX;"):
            with self.subTest(line=line):
                self.assertEqual([kind for kind, _ in DisplayStream().feed(line + b"\r\n")], ["other"])

    def test_a_crash_inside_a_log_message_recovers(self):
        stream = DisplayStream()
        self.assertEqual(stream.feed(b"\x1ehalf a mess\r\nGuru Meditation Error\r\nTX;\r\n"), [])
        self.assertEqual(
            stream.feed(b"\x1ewhole\x1fFB;\r\n"),
            [
                ("other", "half a mess"),
                ("other", "Guru Meditation Error"),
                ("other", "TX;"),
                ("log", "whole"),
                ("cat", "FB;"),
            ],
        )

    def test_a_long_crash_dump_inside_a_log_message_appears_at_once(self):
        out = DisplayStream().feed(b"\x1ehalf" + b"\r\nregisters" * 50)
        self.assertIn(("other", "registers"), out)

    def test_finish_returns_what_is_left(self):
        stream = DisplayStream()
        stream.feed(b"\x1ehalf")
        self.assertEqual(stream.finish(), [("other", "half")])
        self.assertEqual(stream.finish(), [])


class MayForwardTest(unittest.TestCase):
    def test_reads_pass(self):
        for frame in ("FA;", "SM0;", "EX0280000;", "MR0012;"):
            with self.subTest(frame=frame):
                self.assertTrue(may_forward(frame, control=False))

    def test_questions_about_macros_pass(self):
        for frame in ("MXA;", *(f"MXR{number:02d};" for number in range(1, 51))):
            with self.subTest(frame=frame):
                self.assertTrue(may_forward(frame, control=False))

    def test_macros_are_not_changed_or_started_without_control(self):
        frames = ("MXW01,CQ,KY CQ;", "MXA1,05;", "MXA12,00;", "MXD01;", "MXE1;", "MXR;", "MXR00;", "MXR51;", "MXR1;", "MXR001;",
                  "MXR01,CQ,TX;", "MXA0;", "MX;")
        for frame in frames:
            with self.subTest(frame=frame):
                self.assertFalse(may_forward(frame, control=False))

    def test_changes_are_stopped_without_control(self):
        for frame in ("TX;", "TX1;", "RX;", "VV;", "QI;", "SV;", "UP;", "FA00014000000;", "PC100;", "EX05600001;", "PS0;"):
            with self.subTest(frame=frame):
                self.assertFalse(may_forward(frame, control=False))

    def test_control_lets_changes_through(self):
        self.assertTrue(may_forward("FA00014000000;", control=True))

    def test_screen_commands_never_pass(self):
        for frame in ("UIDE0;", "UIPS1;", "UICG;", "UIXD1;"):
            for control in (False, True):
                with self.subTest(frame=frame, control=control):
                    self.assertFalse(may_forward(frame, control))

    def test_updates_and_power_never_pass(self):
        for frame in ("AI;", "AI0;", "AI2;", "PS;", "PS0;", "PS1;"):
            for control in (False, True):
                with self.subTest(frame=frame, control=control):
                    self.assertFalse(may_forward(frame, control))

    def test_malformed_frames_never_pass(self):
        for frame in ("", ";", "fa;", "FA", "F1;", "FA;TX;", "FA0\ufffd0;", "MR0\u0661\u0662\u0663;"):
            with self.subTest(frame=frame):
                self.assertFalse(may_forward(frame, control=True))

    def test_read_list_matches_the_cat_specification(self):
        spec = json.loads(SPEC.read_text(encoding="utf-8"))
        # The spec shows AG and SQ with a parameter or without it. The TS-590SG reads take P1 = 0.
        for frame in READ_COMMANDS - {"AG0;", "SQ0;"}:
            with self.subTest(frame=frame):
                formats = spec[frame[:2]]["formats"]
                self.assertEqual(formats.get("read"), frame)
                self.assertNotEqual(formats.get("set"), frame)


class LiveReadsTest(unittest.TestCase):
    def test_the_program_itself_only_sends_reads_that_may_pass(self):
        for _, frames in (FAST_READS, SLOW_READS):
            for frame in FrameStream().feed(frames):
                with self.subTest(frame=frame):
                    self.assertTrue(is_read(frame) and may_forward(frame, control=False))

    def test_reads_are_repeated_at_their_interval(self):
        poller = Poller((0.2, b"IF;"), (1.0, b"FA;"))
        self.assertEqual([poller.take(t) for t in (0.0, 0.1, 0.25, 1.0)], [b"IF;FA;", b"", b"IF;", b"IF;FA;"])

    def test_updates_and_power_are_answered_locally(self):
        local = LocalAnswers()
        self.assertEqual((local.answer("AI;"), local.answer("PS;")), ("AI2;", "PS1;"))
        self.assertIsNone(local.answer("AI4;"))
        self.assertEqual(local.answer("AI;"), "AI4;")
        self.assertFalse(local.handles("PS0;") or local.handles("FA;"))


class FrameStreamTest(unittest.TestCase):
    def test_joins_split_frames(self):
        stream = FrameStream()
        self.assertEqual(stream.feed(b"FA000140"), [])
        self.assertEqual(stream.feed(b"00000;SM0"), ["FA00014000000;"])
        self.assertEqual(stream.feed(b"0012;"), ["SM00012;"])

    def test_the_longest_macro_arrives_whole(self):
        # ARCI: a name of at most 31 characters and commands of at most 63
        commands = "KY CQ, CQ DE TEST|FA00014074000|MD2|DA1".ljust(63, "7")
        frame = f"MXR50,{'20M, FT8 | a long name'.ljust(31, 'x')},{commands};"
        self.assertEqual(len(frame), 102)
        self.assertEqual(FrameStream().feed(frame.encode("ascii")), [frame])
        stream = FrameStream()
        self.assertEqual([whole for byte in frame.encode("ascii") for whole in stream.feed(bytes([byte]))], [frame])

    def test_all_macros_at_once(self):
        frames = ["MXA01,02,03,04,05,00,07,08,09,10,11,12;"]
        frames += [f"MXR{number:02d},{'n' * 31},{'c' * 63};" for number in range(1, 51)]
        self.assertEqual(FrameStream().feed("".join(frames).encode("ascii")), frames)


class RecordingTest(unittest.TestCase):
    def setUp(self):
        self.recording = Recording([(0.0, "FA00014000000;"), (1.0, "EX02800001;"), (2.0, "FA00014000010;")])

    def test_plays_in_time_and_starts_again(self):
        self.assertEqual(self.recording.due(0.5), ["FA00014000000;"])
        self.assertEqual(self.recording.due(0.9), [])
        self.assertEqual(self.recording.due(2.0), ["EX02800001;", "FA00014000010;"])
        self.assertEqual(self.recording.due(2.5), ["FA00014000000;"])

    def test_answers_reads_with_the_latest_value(self):
        self.assertEqual(self.recording.answer("FA;"), "FA00014000000;")
        self.recording.due(2.0)
        self.assertEqual(self.recording.answer("FA;"), "FA00014000010;")
        self.assertEqual(self.recording.answer("EX0280000;"), "EX02800001;")

    def test_does_not_answer_changes_or_unknown_reads(self):
        self.assertIsNone(self.recording.answer("FA00007000000;"))
        self.assertIsNone(self.recording.answer("NT;"))

    def test_a_memory_channel_is_never_answered_with_another_one(self):
        recording = Recording([(0.0, "MR00100014074000;"), (0.0, "MR00200007074000;")])
        self.assertEqual(recording.answer("MR0002;"), None)
        self.assertEqual(recording.answer("MR0010;"), "MR00100014074000;")

    def test_a_macro_is_never_answered_with_another_one(self):
        places = "MXA01,02,03,04,05,00,07,08,09,10,11,12;"
        recording = Recording([(0.0, places), (0.0, "MXR01,CQ,KY CQ;"), (0.0, "MXR02,,;"), (1.0, "MXA1,05;")])
        recording.due(1.0)
        self.assertEqual(recording.answer("MXA;"), places)
        self.assertEqual(recording.answer("MXR01;"), "MXR01,CQ,KY CQ;")
        self.assertEqual(recording.answer("MXR02;"), "MXR02,,;")
        self.assertIsNone(recording.answer("MXR03;"))

    def test_loads_a_recording_that_was_cut_off(self):
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / "radio.jsonl"
            path.write_text('{"t": 0, "cat": "FA00014000000;"}\n{"t": 1, "ca', encoding="utf-8")
            self.assertEqual(Recording.load(path).answer("FA;"), "FA00014000000;")

    def test_remembers_the_update_setting(self):
        self.assertIsNone(self.recording.answer("AI2;"))
        self.assertEqual(self.recording.answer("AI;"), "AI2;")


if __name__ == "__main__":
    unittest.main()
