"""App icons (128x128 PNG) drawn from plain shapes, no font and no outside picture: python make_icons.py"""
from pathlib import Path
from PIL import Image, ImageDraw

K = 8                                   # drawn 8 times larger, then scaled down
WHITE, DARK, ORANGE = "#F7F6F1", "#37424A", "#EE6C2B"


def canvas(bg):
    im = Image.new("RGB", (128 * K, 128 * K), bg)
    d = ImageDraw.Draw(im)
    r = lambda x0, y0, x1, y1, c, rad=0: d.rounded_rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K - 1], rad * K, fill=c)
    p = lambda pts, c: d.polygon([(x * K, y * K) for x, y in pts], fill=c)
    return im, r, p


def ga(r, p, x, y, s, c):
    """the syllable GA in a box of s x s at (x, y)"""
    t = s * 0.15
    r(x, y + s * .08, x + s * .52, y + s * .08 + t, c)                        # giyeok: bar, then the slanted leg
    p([(x + s * .52 - t, y + s * .08), (x + s * .52, y + s * .08), (x + s * .50, y + s * .42), (x + s * .12, y + s * .92),
       (x, y + s * .82), (x + s * .34, y + s * .40)], c)
    r(x + s * .68, y, x + s * .68 + t, y + s, c)                              # a: stem and tick
    r(x + s * .68, y + s * .42, x + s, y + s * .42 + t, c)


def arrow(r, p, cx, y, c, up=False):
    if up:
        p([(cx - 13, y + 14), (cx + 13, y + 14), (cx, y)], c); r(cx - 5, y + 13, cx + 5, y + 27, c)
    else:
        r(cx - 5, y, cx + 5, y + 14, c); p([(cx - 13, y + 13), (cx + 13, y + 13), (cx, y + 27)], c)


def installer():
    im, r, p = canvas("#2A7DC0")
    r(16, 14, 112, 84, WHITE, 9); ga(r, p, 40, 25, 48, DARK)
    r(16, 92, 112, 114, WHITE, 6); r(24, 100, 34, 106, DARK, 3)                # the console below
    r(44, 78, 84, 118, "#2A7DC0", 20); r(47, 81, 81, 115, ORANGE, 17)
    arrow(r, p, 64, 85, WHITE)
    return im


def backup():
    im, r, p = canvas("#5B6EA8")
    r(34, 16, 94, 112, WHITE, 8); p([(78, 14), (98, 14), (98, 34)], "#5B6EA8")  # SD card
    for i in range(4):
        r(42 + i * 10, 24, 48 + i * 10, 38, DARK, 1)
    r(44, 52, 84, 100, ORANGE, 8); arrow(r, p, 64, 62, WHITE)
    return im


def gamepad():
    im, r, p = canvas("#178F83")
    r(6, 30, 122, 98, WHITE, 18); r(32, 38, 96, 84, DARK, 3); ga(r, p, 48, 45, 32, WHITE)
    r(12, 42, 26, 56, DARK, 7); r(102, 42, 116, 56, DARK, 7)                   # sticks
    r(17, 64, 21, 80, DARK); r(11, 70, 27, 74, DARK)                           # + pad
    for x, y in ((109, 64), (109, 76), (103, 70), (115, 70)):
        r(x - 3, y - 3, x + 3, y + 3, ORANGE, 3)
    r(60, 88, 68, 93, DARK, 2)
    return im


if __name__ == "__main__":
    here = Path(__file__).resolve().parent
    for f in (installer, backup, gamepad):
        f().resize((128, 128), Image.LANCZOS).save(here / (f.__name__ + ".png"))
