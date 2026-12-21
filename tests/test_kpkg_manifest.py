"""Synthetic tests for the KOPATCH 1 manifest reader/writer (tools/kpkg_manifest.py).
Run: python -I -m unittest discover -s tests"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import kpkg_manifest as km  # noqa: E402
import kpkg_wrap as kw  # noqa: E402

A, B, C, D, E, F, G = ("a" * 40, "b" * 40, "c" * 40, "d" * 40, "e" * 40, "f" * 40, "0123456789" * 4)
P1 = "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs"
P2 = "sys/title/0005001b/10042400/content/CafeStd.ttf"
REF = "sys/title/0005001b/10042400/content/CafeKr.ttf"

VARIANT = f"""variant
orig-sha1 {A}
orig-size 123456
wrap yaz0 0
unpacked-orig-sha1 {B}
result-sha1 {C}
result-size 234567
diff diffs/0001.kdf
diff-sha1 {D}
end
"""


def doc(body: str, head: str = "KOPATCH 1\npackage p\nversion 1\n") -> str:
    return head + body


def sample() -> km.Manifest:
    v1 = km.Variant(A, 10, kw.Wrap("yaz0", 0x80), B, C, 20, "diffs/0001.kdf", D, packed_sha1=E,
                    prev_result_sha1=[F])
    v2 = km.Variant(B, 11, kw.Wrap("yaz0", 0), C, D, 21, "diffs/0002.kdf", E)
    v3 = km.Variant(G, 12, kw.Wrap("none"), G, A, 22, "diffs/0003.kdf", B, refs=[(REF, C)])
    return km.Manifest("korean-patch-wiiu", "2.4.0", "2026-01-01", ["2.3.0", "2.2.0"],
                       [km.FileEntry(P1, [v1, v2]), km.FileEntry(P2, [v3])])


class ManifestTest(unittest.TestCase):
    def test_roundtrip(self):
        m = sample()
        text = km.write(m)
        self.assertTrue(text.startswith("KOPATCH 1\ntotal 2 3\npackage korean-patch-wiiu\nversion 2.4.0\n"))
        self.assertTrue(text.endswith("\neof\n"))
        self.assertEqual(km.parse(text), m)
        self.assertEqual(km.parse(text.encode()), m)
        self.assertEqual(km.parse(text.replace("\n", "\r\n")), m)
        self.assertNotIn("#", text)

    def test_spec_example_with_comments(self):
        text = f"""# comment
KOPATCH 1
package korean-patch-wiiu
version 2.4.0
prev-version 2.3.0                 # 0개 이상, 정보용
created 2026-01-01

file {P1}
variant
orig-sha1 {A}            # 본체에 있는 원본
orig-size 123456
wrap yaz0 0                        # 감싸기 방식
unpacked-orig-sha1 {B}
result-sha1 {C}
result-size 234567
packed-sha1 {E}
diff diffs/0001.kdf
diff-sha1 {D}
ref {REF} {F}   # 추가 원천
prev-result-sha1 {G}
end
"""
        m = km.parse(text)
        v = m.files[0].variants[0]
        self.assertEqual((m.prev_versions, v.wrap.text(), v.refs, v.prev_result_sha1, v.packed_sha1),
                         (["2.3.0"], "yaz0 0", [(REF, F)], [G], E))

    def test_unknown_keys_ignored_and_tabs(self):
        m = km.parse(doc(f"future-key x y\nfile\t{P1}\n" + VARIANT.replace("end", "new-field 1 2 3\nend")))
        self.assertEqual(len(m.files[0].variants), 1)

    def test_uppercase_sha1_normalised(self):
        m = km.parse(doc(f"file {P1}\n" + VARIANT.replace(A, A.upper())))
        self.assertEqual(m.files[0].variants[0].orig_sha1, A)

    def test_errors(self):
        good = doc(f"file {P1}\n" + VARIANT)
        km.parse(good)
        cases = {
            "empty": "",
            "first line": good.replace("KOPATCH 1", "KOPATCH 3"),
            "first line extra": good.replace("KOPATCH 1", "KOPATCH 1 x"),
            "no version": good.replace("version 1\n", ""),
            "no package": good.replace("package p\n", ""),
            "dup version": good.replace("version 1\n", "version 1\nversion 2\n"),
            "variant before file": doc(VARIANT),
            "missing end": good.replace("end\n", ""),
            "file inside variant": good.replace("end\n", f"file {P2}\n"),
            "end outside": good + "end\n",
            "variant key outside": good + f"orig-sha1 {A}\n",
            "no variant": doc(f"file {P1}\n"),
            "no variant, next file": doc(f"file {P1}\nfile {P2}\n" + VARIANT),
            "dup file": good + f"file {P1}\n" + VARIANT,
            "dup orig": good.replace("end\n", "end\n" + VARIANT),
            "bad sha1": good.replace(A, "a" * 39),
            "bad sha1 char": good.replace(A, "g" * 40),
            "two values": good.replace(f"orig-sha1 {A}", f"orig-sha1 {A} {A}"),
            "dup key": good.replace("orig-size 123456", "orig-size 1\norig-size 2"),
            "missing key": good.replace(f"diff-sha1 {D}\n", ""),
            "bad size": good.replace("orig-size 123456", "orig-size -1"),
            "bad size hex": good.replace("orig-size 123456", "orig-size 0x10"),
            "result-size > u32": good.replace("result-size 234567", "result-size 4294967296"),
            "bad wrap": good.replace("wrap yaz0 0", "wrap lz77 0"),
            "dup wrap": good.replace("wrap yaz0 0", "wrap yaz0 0\nwrap none"),
            "ref one value": good.replace("end\n", f"ref {REF}\nend\n"),
            "end value": good.replace("end\n", "end x\n"),
            "variant value": good.replace("variant\n", "variant 1\n"),
            "not utf8": b"KOPATCH 1\npackage \xff\nversion 1\n",
        }
        for path in ["/sys/title/00050010/10047000/a", "sys/title/00050010/10047000/../a", "sys/title/00050010/10047000/./a",
                     "sys/title/00050010/10047000//a", "sys\\title\\00050010\\10047000\\a", "sys/title/0005001B/10042400/a",
                     "sys/title/00050010/10047000", "sys/title/0005001/10047000/a", "vol/title/00050010/10047000/a",
                     "storage_mlc:/sys/title/00050010/10047000/a", "sys/title/00050010/10047000/a/"]:
            cases[f"path {path}"] = good.replace(P1, path)
            cases[f"ref {path}"] = good.replace("end\n", f"ref {path} {A}\nend\n")
        for p in ["../x.kdf", "/x.kdf", "diffs\\1.kdf", "c:x.kdf"]:
            cases[f"diff {p}"] = good.replace("diffs/0001.kdf", p)
        for name, text in cases.items():
            with self.assertRaises(km.ManifestError, msg=name):
                km.parse(text)

    def test_path_check(self):
        self.assertIsNone(km.check_mlc_path(P1))
        self.assertIsNone(km.check_mlc_path("usr/title/00050000/10101c00/content/a.szs"))
        self.assertIsNotNone(km.check_mlc_path("sys/title/00050010/10047000/a b"))
        self.assertIsNotNone(km.check_mlc_path("sys/title/00050010/10047000/가"))
        self.assertIsNotNone(km.check_mlc_path("sys/title/00050010/10047000/a.szs.kptmp"))
        self.assertIsNotNone(km.check_mlc_path("sys/title/00050010/10047000/a.szs.kpold"))
        self.assertIsNone(km.check_mlc_path("sys/title/00050010/10047000/a.kptmp.szs"))

    def test_writer_refuses(self):
        m = sample()
        m.files[0].path = "sys/title/../x/y/z"
        with self.assertRaises(km.ManifestError):
            km.write(m)
        m = sample()
        m.files[0].variants[1].orig_sha1 = A
        with self.assertRaises(km.ManifestError):
            km.write(m)
        m = sample()
        m.version = "2 4"
        with self.assertRaises(km.ManifestError):
            km.write(m)
        m = sample()
        m.files.append(km.FileEntry(P1, sample().files[0].variants))
        with self.assertRaises(km.ManifestError):
            km.write(m)


if __name__ == "__main__":
    unittest.main()
