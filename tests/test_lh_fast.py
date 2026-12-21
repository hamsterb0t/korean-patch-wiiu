"""LH decoder table path and encoder output stability (tools/lh.py) — synthetic data only, no oead.
Run: python -I -m unittest discover -s tests"""
import hashlib
import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import lh  # noqa: E402


def sample(seed: int = 11) -> bytes:
    rnd = random.Random(seed)
    words = [b"SARC", b"FLYT", b"pan1", b"txt1", b"\x00\x00\x00\x01", b"N_Root", b"T_Text"]
    return b"".join(rnd.choice(words) + bytes([rnd.randrange(256)]) for _ in range(6000))


# sha256 of lh.compress(sample()) from the encoder before the speed-up: the faster encoder must write
# the same bytes, so rebuilt TVii archives keep their hashes
SAMPLE_SHA256 = "601365c38f9589043ef4d34d97832bca92de690f1818d443d67d64018d1193fa"


class LHFastTest(unittest.TestCase):
    def test_encoder_output_unchanged(self):
        self.assertEqual(hashlib.sha256(lh.compress(sample())).hexdigest(), SAMPLE_SHA256)

    def test_slow_path_for_long_codes(self):
        """codes longer than the table width go bit by bit; force that with a tiny table"""
        rnd = random.Random(3)
        data = sample() + bytes(rnd.randrange(256) for _ in range(5000)) + bytes(3000)
        c = lh.compress(data)
        keep = lh.FAST_BITS
        try:
            for k in (1, 3, 6):
                lh.FAST_BITS = k
                self.assertEqual(lh.decompress(c), data, k)
        finally:
            lh.FAST_BITS = keep
        self.assertEqual(lh.decompress(c), data)

    def test_truncated_stream_is_lherror(self):
        c = lh.compress(sample())
        for cut in (len(c) // 2, len(c) - 40, 60):
            with self.assertRaises(lh.LHError):
                lh.decompress(c[:cut])

    def test_flipped_bits_never_crash_differently(self):
        """damaged data must raise LHError (or decode to something), never IndexError and the like"""
        rnd = random.Random(7)
        c = bytearray(lh.compress(sample()[:4000]))
        for _ in range(60):
            bad = bytearray(c)
            for _ in range(3):
                bad[rnd.randrange(8, len(bad))] ^= 1 << rnd.randrange(8)
            try:
                lh.decompress(bytes(bad))
            except lh.LHError:
                pass

    def test_lz_chain_matches_scan_order(self):
        """the prebuilt prev chain gives the same tokens as checking a few by hand"""
        toks = lh._lz(b"abcXabcYabcabc", 100)
        self.assertEqual(toks[:4], [97, 98, 99, 88])
        self.assertIn((3, 3), toks)     # "abc" copied from 4 back (distance - 1 = 3)


if __name__ == "__main__":
    unittest.main()
