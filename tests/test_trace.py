import unittest
from tools.check_trace import analyze

START = ("[Zadkiel] both trace hooks registered; runtime check pending\n"
         "[Zadkiel] hook self-check passed; tracing only\n")
FRAME = "[Zadkiel] frame=1 dt=0.016666667\n"
CMD = ("[Zadkiel] cmd=1 frame=1 dt=0.004166667 half=0 last=0 "
       "index=0 step=0 warp=1.000000\n")


class TraceTests(unittest.TestCase):
    def test_valid(self):
        result = analyze(START + FRAME + CMD)
        self.assertEqual(result["samples"], 1)
        self.assertEqual(result["calls_per_logged_frame"], {1: 1})

    def test_half_and_full_commands(self):
        second = CMD.replace("cmd=1", "cmd=2").replace("half=0", "half=1").replace("index=0", "index=1")
        result = analyze(START + FRAME + CMD + second)
        self.assertEqual(result["calls_per_logged_frame"], {2: 1})
        self.assertEqual(result["half_flag_and_next_index_delta"], {(0, 1): 1})

    def test_zero_command_frame(self):
        second = FRAME.replace("frame=1", "frame=2")
        result = analyze(START + FRAME + second + CMD.replace("frame=1", "frame=2"))
        self.assertEqual(result["calls_per_logged_frame"], {0: 1, 1: 1})

    def test_before_frame(self):
        result = analyze(START + CMD.replace("frame=1", "frame=0"))
        self.assertEqual(result["commands_before_first_frame"], 1)

    def test_missing_self_check(self):
        with self.assertRaises(ValueError):
            analyze(FRAME + CMD)

    def test_disabled(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD + "[Zadkiel] disabled: missing hook\n")

    def test_truncated_sequence(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD.replace("cmd=1", "cmd=2"))

    def test_invalid_frame(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD.replace("frame=1", "frame=3"))

    def test_malformed_record(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD.replace("warp=1.000000", "warp=NaN"))

    def test_overflow(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD.replace("warp=1.000000", "warp=1e999"))

    def test_multiple_sessions(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD + START)

    def test_empty(self):
        with self.assertRaises(ValueError):
            analyze(START + FRAME)

    def test_input_samples(self):
        q = "[Zadkiel] queued=1 frame=1 cmd=1 button=1 down=1 p2=0 native_step=0 timestamp=1.5\n"
        d = "[Zadkiel] dispatch=1 frame=1 cmd=1 button=1 down=1 p2=0 native_step=0 observed_ns=1000\n"
        result = analyze(START + FRAME + CMD + q + d)
        self.assertEqual(result["queued_input_samples"], 1)
        self.assertEqual(result["dispatch_samples"], 1)

    def test_invalid_input_sequence(self):
        q = "[Zadkiel] queued=2 frame=1 cmd=1 button=1 down=1 p2=0 native_step=0 timestamp=1.5\n"
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD + q)

    def test_dispatch_clock(self):
        d = "[Zadkiel] dispatch=1 frame=1 cmd=1 button=1 down=1 p2=0 native_step=0 observed_ns=1000\n"
        with self.assertRaises(ValueError):
            analyze(START + FRAME + CMD + d + d.replace("dispatch=1", "dispatch=2").replace("1000", "999"))


if __name__ == "__main__":
    unittest.main()
