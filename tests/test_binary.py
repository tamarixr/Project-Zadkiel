import io
import struct
import unittest
from tools.compare_binary import MAGIC, GLOBAL, compare, parse, named

def rec(*words):
    return struct.pack(f"<{len(words)+1}Q", len(words), *words)

def boundary(e):
    return rec(5, e, 2) + rec(2, e, 7, 40, e, e+1)

def state(e, seq, *, rng=0, bounded=1, full=1, before=40, attempts=1):
    values = [0] * len(GLOBAL)
    values[GLOBAL.index("random_seed")] = rng
    values += [0, 0, 0, 0, 0]
    return rec(1, e, seq, 0, before, before+2, 0, bounded, full, attempts, e, *values)

def fixture(**kwargs):
    return MAGIC + boundary(1) + state(1, 1) + boundary(2) + state(2, 20, **kwargs)

class BinaryTests(unittest.TestCase):
    def test_equal_metadata(self):
        self.assertEqual(compare(io.BytesIO(fixture(attempts=10)), 1, 2, 1), 1)
    def test_rng_difference(self):
        with self.assertRaisesRegex(ValueError, "random_seed"):
            compare(io.BytesIO(fixture(rng=42)), 1, 2, 1)
    def test_truncation(self):
        with self.assertRaisesRegex(ValueError, "Truncated record payload"):
            parse(io.BytesIO(fixture()[:-1]))
    def test_header(self):
        with self.assertRaisesRegex(ValueError, "header"):
            parse(io.BytesIO(b"bad"))
    def test_bounds(self):
        with self.assertRaisesRegex(ValueError, "exceeded"):
            compare(io.BytesIO(fixture(bounded=0)), 1, 2, 1)
    def test_full(self):
        with self.assertRaisesRegex(ValueError, "Unverified"):
            compare(io.BytesIO(fixture(full=0)), 1, 2, 1)
    def test_command(self):
        with self.assertRaisesRegex(ValueError, "Command mismatch"):
            compare(io.BytesIO(fixture(before=42)), 1, 2, 1)
    def test_input(self):
        data = MAGIC + boundary(1) + rec(3, 1, 1, 1, 1, 0, 0, 1, 1, 0) + state(1,1) + boundary(2) + state(2,20)
        with self.assertRaisesRegex(ValueError, "Dispatched inputs"):
            compare(io.BytesIO(data), 1, 2, 1)
    def test_gap(self):
        data = MAGIC + boundary(1) + state(1,1) + state(1,3)
        with self.assertRaisesRegex(ValueError, "Missing observation"):
            parse(io.BytesIO(data))
    def test_length(self):
        with self.assertRaisesRegex(ValueError, "Invalid record length"):
            parse(io.BytesIO(MAGIC + struct.pack("<Q", 2049)))
    def test_incomplete_fields(self):
        with self.assertRaisesRegex(ValueError, "Incomplete state fields"):
            named((0,))

    def test_require_script(self):
        with self.assertRaisesRegex(ValueError, "scripted jump"):
            compare(io.BytesIO(fixture()), 1, 2, 1, True)

    def test_script(self):
        data = bytearray(MAGIC)
        for e, first in ((1, 1), (2, 30)):
            data.extend(boundary(e))
            for i in range(13):
                if i in (0, 12):
                    data.extend(rec(3, e, first+i, 1, int(i==0), 0, i, 1, 1, 0))
                data.extend(state(e, first+i, before=40+i*2))
        self.assertEqual(compare(io.BytesIO(data), 1, 2, 13, True), 13)
