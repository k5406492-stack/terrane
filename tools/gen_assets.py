"""Turn Terrane's art into C: the 16x16 texture atlas (RGB565) and our 5x7 pixel font.

  py -3.13 tools\\gen_assets.py      writes src/assets.h (generated: don't edit by hand)

The atlas comes from art/atlas.png (made by art/make_art.py), in that file's texture order.
"""
import re
import sys
from pathlib import Path

from PySide6.QtGui import QGuiApplication, QImage

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "art"))

# Our own font, 5 dots wide at most and 7 high (tails an eighth): '#' is ink. A letter is as wide as its ink.
FONT = {
    "A": ".###.|#...#|#...#|#####|#...#|#...#|#...#",
    "B": "####.|#...#|#...#|####.|#...#|#...#|####.",
    "C": ".###.|#...#|#....|#....|#....|#...#|.###.",
    "D": "####.|#...#|#...#|#...#|#...#|#...#|####.",
    "E": "#####|#....|#....|####.|#....|#....|#####",
    "F": "#####|#....|#....|####.|#....|#....|#....",
    "G": ".###.|#...#|#....|#.###|#...#|#...#|.####",
    "H": "#...#|#...#|#...#|#####|#...#|#...#|#...#",
    "I": ".###.|..#..|..#..|..#..|..#..|..#..|.###.",
    "J": "..###|...#.|...#.|...#.|...#.|#..#.|.##..",
    "K": "#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#",
    "L": "#....|#....|#....|#....|#....|#....|#####",
    "M": "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#",
    "N": "#...#|#...#|##..#|#.#.#|#..##|#...#|#...#",
    "O": ".###.|#...#|#...#|#...#|#...#|#...#|.###.",
    "P": "####.|#...#|#...#|####.|#....|#....|#....",
    "Q": ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#",
    "R": "####.|#...#|#...#|####.|#.#..|#..#.|#...#",
    "S": ".####|#....|#....|.###.|....#|....#|####.",
    "T": "#####|..#..|..#..|..#..|..#..|..#..|..#..",
    "U": "#...#|#...#|#...#|#...#|#...#|#...#|.###.",
    "V": "#...#|#...#|#...#|#...#|#...#|.#.#.|..#..",
    "W": "#...#|#...#|#...#|#.#.#|#.#.#|#.#.#|.#.#.",
    "X": "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#",
    "Y": "#...#|#...#|.#.#.|..#..|..#..|..#..|..#..",
    "Z": "#####|....#|...#.|..#..|.#...|#....|#####",
    "0": ".###.|#...#|#..##|#.#.#|##..#|#...#|.###.",
    "1": "..#..|.##..|..#..|..#..|..#..|..#..|.###.",
    "2": ".###.|#...#|....#|...#.|..#..|.#...|#####",
    "3": "####.|....#|....#|.###.|....#|....#|####.",
    "4": "...#.|..##.|.#.#.|#..#.|#####|...#.|...#.",
    "5": "#####|#....|####.|....#|....#|#...#|.###.",
    "6": ".###.|#....|#....|####.|#...#|#...#|.###.",
    "7": "#####|....#|...#.|..#..|.#...|.#...|.#...",
    "8": ".###.|#...#|#...#|.###.|#...#|#...#|.###.",
    "9": ".###.|#...#|#...#|.####|....#|....#|.###.",
    "-": ".....|.....|.....|#####|.....|.....|.....",
    ".": ".....|.....|.....|.....|.....|.##..|.##..",
    "'": "..#..|..#..|.#...|.....|.....|.....|.....",
    "_": ".....|.....|.....|.....|.....|.....|#####",
    ",": ".....|.....|.....|.....|.....|..#..|.#...",
    ":": ".....|.##..|.##..|.....|.##..|.##..|.....",
    "/": "....#|....#|...#.|..#..|.#...|#....|#....",
    "+": ".....|..#..|..#..|#####|..#..|..#..|.....",
    "(": "...#.|..#..|.#...|.#...|.#...|..#..|...#.",
    ")": ".#...|..#..|...#.|...#.|...#.|..#..|.#...",
    "!": "..#..|..#..|..#..|..#..|..#..|.....|..#..",
    "?": ".###.|#...#|....#|...#.|..#..|.....|..#..",
    "*": ".....|#...#|.#.#.|..#..|.#.#.|#...#|.....",   # the calculator's times key
    "%": ".....|..#..|.....|#####|.....|..#..|.....",   # and its divide key
    " ": ".....|.....|.....|.....|.....|.....|.....",
    # the small letters: five rows high, a row of tails below the line
    "a": ".....|.....|.###.|....#|.####|#...#|.####",
    "b": "#....|#....|####.|#...#|#...#|#...#|####.",
    "c": ".....|.....|.###.|#...#|#....|#...#|.###.",
    "d": "....#|....#|.####|#...#|#...#|#...#|.####",
    "e": ".....|.....|.###.|#...#|#####|#....|.####",
    "f": "..##|.#..|####|.#..|.#..|.#..|.#..|....",
    "g": ".....|.....|.####|#...#|#...#|.####|....#|####.",
    "h": "#....|#....|####.|#...#|#...#|#...#|#...#",
    "i": "#|.|#|#|#|#|#|.",
    "j": "...#|....|...#|...#|...#|#..#|#..#|.##.",
    "k": "#...|#...|#..#|#.#.|##..|#.#.|#..#|....",
    "l": "#.|#.|#.|#.|#.|#.|.#|..",
    "m": ".....|.....|##.#.|#.#.#|#.#.#|#.#.#|#.#.#|.....",
    "n": ".....|.....|####.|#...#|#...#|#...#|#...#",
    "o": ".....|.....|.###.|#...#|#...#|#...#|.###.",
    "p": ".....|.....|####.|#...#|#...#|####.|#....|#....",
    "q": ".....|.....|.####|#...#|#...#|.####|....#|....#",
    "r": ".....|.....|#.##.|##..#|#....|#....|#....",
    "s": ".....|.....|.####|#....|.###.|....#|####.",
    "t": ".#.|.#.|###|.#.|.#.|.#.|..#|...",
    "u": ".....|.....|#...#|#...#|#...#|#...#|.####",
    "v": ".....|.....|#...#|#...#|.#.#.|.#.#.|..#..|.....",
    "w": ".....|.....|#...#|#.#.#|#.#.#|#.#.#|.#.#.|.....",
    "x": ".....|.....|#...#|.#.#.|..#..|.#.#.|#...#",
    "y": ".....|.....|#...#|#...#|#...#|.####|....#|####.",
    "z": ".....|.....|#####|...#.|..#..|.#...|#####",
    "<": "...#|..#.|.#..|#...|.#..|..#.|...#|....",
    ">": "#...|.#..|..#.|...#|..#.|.#..|#...|....",
    "=": "....|....|####|....|####|....|....|....",
    '"': "#.#|#.#|...|...|...|...|...|...",
}


def texture_names():
    src = (ROOT / "art" / "make_art.py").read_text(encoding="utf-8")
    body = src[src.index("TEX = {"):src.index("ORDER = list(TEX)")]
    return re.findall(r'"(\w+)":', body)


def main():
    QGuiApplication(sys.argv)
    img = QImage(str(ROOT / "art" / "atlas.png"))
    names = texture_names()
    assert img.height() == 16 and img.width() == 16 * len(names), (img.size(), names)
    out = ["/* Generated by tools/gen_assets.py from art/atlas.png: don't edit by hand. */",
           "#pragma once", "#include <stdint.h>", "",
           f"#define TEX_SIZE 16", f"#define TEX_COUNT {len(names)}", "",
           "enum {"]
    out += [f"    TEX_{n.upper()} = {i}," for i, n in enumerate(names)]
    out += ["};", "", "#ifndef ASSETS_DEFINE",
            "extern const char *const TEX_NAMES[TEX_COUNT];",
            "extern uint16_t TEX_PIXELS[TEX_COUNT][TEX_SIZE * TEX_SIZE];",
            "/* the letters from ' ' to 'z' in order: how wide each is, and its rows, bit 4 its leftmost dot */",
            "typedef struct { uint8_t w, rows[8]; } Glyph;",
            "#define FONT_FIRST ' '", "#define FONT_COUNT ('z' - ' ' + 1)",
            "extern const Glyph FONT[FONT_COUNT];",
            "extern const int32_t SIN_TABLE[4096];",
            "#else  /* the data itself: only src/assets.c defines ASSETS_DEFINE */", "",
            "const char *const TEX_NAMES[TEX_COUNT] = {"]
    out += [f'    "{n.upper().replace("_", " ")}",' for n in names]
    out += ["};", "", "/* RGB565, one 16x16 texture after another, rows top to bottom */",
            "uint16_t TEX_PIXELS[TEX_COUNT][TEX_SIZE * TEX_SIZE] = {"]
    for i in range(len(names)):
        px = []
        for y in range(16):
            for x in range(16):
                c = img.pixelColor(i * 16 + x, y)
                px.append((c.red() >> 3) << 11 | (c.green() >> 2) << 5 | (c.blue() >> 3))
        rows = [", ".join(f"0x{v:04X}" for v in px[r:r + 16]) for r in range(0, 256, 16)]
        out.append("    {\n        " + ",\n        ".join(rows) + "\n    },")
    out += ["};", "",
            "typedef struct { uint8_t w, rows[8]; } Glyph;",
            "#define FONT_COUNT ('z' - ' ' + 1)",
            "const Glyph FONT[FONT_COUNT] = {"]
    for code in range(32, ord("z") + 1):
        rows = FONT.get(chr(code), FONT[" "]).split("|")
        rows += ["." * len(rows[0])] * (8 - len(rows))
        assert len(rows) == 8 and all(len(r) == len(rows[0]) <= 5 for r in rows), chr(code)
        ink = [x for x in range(len(rows[0])) if any(r[x] == "#" for r in rows)]
        lo, hi = (ink[0], ink[-1]) if ink else (0, 2)        # (a space: three dots)
        bits = [int(r[lo:hi + 1].replace("#", "1").replace(".", "0").ljust(5, "0"), 2) for r in rows]
        out.append(f"    /* {chr(code) if chr(code) not in '*/' else 'a sign'} */ {{{hi - lo + 1}, {{{', '.join(f'0x{b:02X}' for b in bits)}}}}},")
    out += ["};", ""]
    # sine in 16.16 fixed point, 4096 steps per full turn (so no floating point at run time)
    import math
    sines = [round(math.sin(2 * math.pi * i / 4096) * 65536) for i in range(4096)]
    out += ["/* sin(2*pi*i/4096) in 16.16 fixed point */",
            "const int32_t SIN_TABLE[4096] = {"]
    out += ["    " + ", ".join(str(v) for v in sines[i:i + 12]) + "," for i in range(0, 4096, 12)]
    out += ["};", "#endif", ""]
    dest = ROOT / "src" / "assets.h"
    dest.parent.mkdir(exist_ok=True)
    dest.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"wrote {dest} ({len(names)} textures, {len(FONT)} glyphs)")


if __name__ == "__main__":
    main()
