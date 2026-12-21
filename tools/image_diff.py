"""Make / check the capture-type picture differences used by build_images.py ("xor" op).

A redrawn screen capture (Korean System Settings shot in Cemu, see docs) cannot be described as a few
text boxes, and the finished Korean picture must not be stored (it is mostly Nintendo pixels). What is
stored is the byte-wise XOR of the RGBA pixels of the finished picture with the decoded original
texture, zlib-compressed: useless without the user's own original, and it gives back exactly the
finished picture when applied to that original.

  python -I tools/image_diff.py make <archive file> <member> ... --png <finished.png> --out <diff.xor.z>
      [--keep-alpha]   take the alpha channel from the original (finished PNG without transparency)
  python -I tools/image_diff.py apply <archive file> <member> ... --diff <diff.xor.z> --out <result.png>

Prints the sha1 of the finished RGBA pixels (recipe field "sha1" of the xor op).
"""
from __future__ import annotations

import argparse
import hashlib
import sys
import zlib
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import container  # noqa: E402
import texture  # noqa: E402


def xor_bytes(a: bytes, b: bytes) -> bytes:
    return (int.from_bytes(a, "big") ^ int.from_bytes(b, "big")).to_bytes(len(a), "big")


def make(orig: Image.Image, fin: Image.Image, keep_alpha: bool) -> tuple[bytes, str]:
    orig = orig.convert("RGBA")
    if fin.size != orig.size:
        raise ValueError(f"finished picture {fin.size} != original {orig.size}")
    fin = fin.convert("RGBA")
    if keep_alpha:
        fin.putalpha(orig.getchannel("A"))
    data = fin.tobytes()
    return zlib.compress(xor_bytes(orig.tobytes(), data), 9), hashlib.sha1(data).hexdigest()


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["make", "apply"])
    ap.add_argument("file", type=Path)
    ap.add_argument("chain", nargs="*")
    ap.add_argument("--png", type=Path)
    ap.add_argument("--diff", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--keep-alpha", action="store_true")
    a = ap.parse_args()
    orig = texture.decode_any(container.get(a.file.read_bytes(), a.chain)).convert("RGBA")
    if a.cmd == "make":
        diff, sha = make(orig, Image.open(a.png), a.keep_alpha)
        a.out.write_bytes(diff)
        print(f"{a.out.name}: {len(diff)} bytes, sha1 {sha}")
    else:
        out = xor_bytes(orig.tobytes(), zlib.decompress(a.diff.read_bytes()))
        Image.frombytes("RGBA", orig.size, out).save(a.out)
        print(f"sha1 {hashlib.sha1(out).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
