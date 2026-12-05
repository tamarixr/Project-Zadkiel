import unittest
from tools.compare_native import compare, parse


def sample(epoch, seq, step=42, bounded=1, words="0000000000000001"):
    return f"[Zadkiel] audit_state epoch={epoch} seq={seq} step={step} command=4 half=0 bounded={bounded} words={words}\n"


def restore(epoch, ident=7):
    return f"[Zadkiel] audit_restore epoch={epoch} id={ident} checkpoint_command=3 attempts_before=1 attempts_after=1\n"


class NativeTests(unittest.TestCase):
    def fixture(self):
        return restore(1) + sample(1, 10) + restore(2) + sample(2, 20)

    def test_equal(self):
        self.assertEqual(compare(self.fixture(), 1, 2, 1), 1)

    def test_mismatch(self):
        with self.assertRaisesRegex(ValueError, "State differs"):
            compare(self.fixture().replace(sample(2, 20), sample(2, 20, words="0000000000000002")), 1, 2, 1)

    def test_bounds(self):
        with self.assertRaisesRegex(ValueError, "exceeded"):
            compare(self.fixture().replace(sample(2, 20), sample(2, 20, bounded=0)), 1, 2, 1)

    def test_different_checkpoint(self):
        with self.assertRaisesRegex(ValueError, "same checkpoint"):
            compare(self.fixture().replace(restore(2), restore(2, ident=8)), 1, 2, 1)

    def test_missing(self):
        with self.assertRaisesRegex(ValueError, "Need"):
            compare(self.fixture(), 1, 2, 2)

    def test_gap(self):
        with self.assertRaisesRegex(ValueError, "Missing command"):
            parse(restore(1) + sample(1, 10) + sample(1, 12))

    def test_input_mismatch(self):
        d = "[Zadkiel] dispatch=1 frame=1 cmd=10 button=1 down=1 p2=0 native_step=42 observed_ns=10\n"
        with self.assertRaisesRegex(ValueError, "Dispatched inputs"):
            compare(restore(1) + d + sample(1, 10) + restore(2) + sample(2, 20), 1, 2, 1)

    def test_step_mismatch(self):
        with self.assertRaisesRegex(ValueError, "Step or command"):
            compare(self.fixture().replace(sample(2, 20), sample(2, 20, step=43)), 1, 2, 1)
