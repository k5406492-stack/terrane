"""The animals' skins (src/skins.h): 16 x 16 maps laid over the boxes they are built of, drawn
here by hand or from seeded noise. Original art, in the blocky style of the block textures.

  py -3.13 art\\make_skins.py     writes src/skins.c, src/skins.h and art/skins-6x.png

A map's numbers pick a colour: 0 the box's own, 1 the same a little darker, 2 a little
lighter, 3 to 7 the skin's (COLOURS). One number is a sixteenth of a block; what is over a map's
edge starts again, so a coat goes round a box of any size. Faces fit the box they are for.
"""
import random
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
S = 16


def noise(seed, across=1, down=1):
    rnd = random.Random(seed)
    raw = [[rnd.random() for _ in range(S)] for _ in range(S)]
    return [[sum(raw[(y + j) % S][(x + i) % S] for j in range(down) for i in range(across)) / (across * down)
             + rnd.random() * .12 for x in range(S)] for y in range(S)]


def shares(f, parts):
    """The lowest texels of f take the first number, and so on, each its share."""
    order = sorted((f[y][x], y, x) for y in range(S) for x in range(S))
    out, at = [[0] * S for _ in range(S)], 0
    for n, share in parts:
        for _, y, x in order[at:at + round(256 * share)]:
            out[y][x] = n
        at += round(256 * share)
    return out


def fur(seed, across=2, down=1):
    return shares(noise(seed, across, down), [(1, .3), (0, .46), (2, .24)])


def hide():
    """A dark coat with big pale patches, greyer round their edges."""
    px, f = fur(301), noise(302, 5, 4)
    big = shares(f, [(3, .22), (4, .08), (0, .7)])
    return [[big[y][x] or px[y][x] for x in range(S)] for y in range(S)]


def shell():
    """Plates: a dark line round each, a lit edge inside it."""
    px = fur(303, 2, 2)
    for y in range(S):
        for x in range(S):
            j = y % 8
            i = (x + (4 if y >= 8 else 0)) % 8
            if j == 0 and 1 <= i <= 6 or i == 0 and 1 <= j <= 7:
                px[y][x] = 3
            elif (j == 1 or i == 1) and px[y][x] != 1:
                px[y][x] = 4
    return px


def art(text, under=None):
    rows = text.split()
    assert len({len(r) for r in rows}) == 1 and len(rows) <= S, rows
    w = len(rows[0])
    px = [[int(rows[min(y, len(rows) - 1)][x % w]) for x in range(S)] for y in range(S)]
    return px, (w, len(rows))


WHITE, BLACK = (236, 236, 234), (22, 20, 24)
# name, its map (and how much of it is used), its own colours 3 .. 7, how far off (blocks) it
# starts to fade into one colour: small marks would only shimmer there
SKINS = [
    ("FUR", (fur(300), (16, 16)), [], 7),
    ("HIDE", (hide(), (16, 16)), [(214, 210, 206), (176, 172, 168)], 16),
    ("WOOL", (shares(noise(304, 3, 2), [(1, .28), (0, .4), (2, .32)]), (16, 16)), [], 7),
    ("SHELL", (shell(), (16, 16)), [(34, 76, 34), (98, 164, 72)], 10),
    ("CLOTH", (shares(noise(305, 1, 5), [(1, .3), (0, .5), (2, .2)]), (16, 16)), [], 7),
    ("COW_LEG", art("0100 1002 0010 2001 0100 0013 1033 0333 3343 4343 5555 6555"),
     [(206, 202, 198), (170, 166, 162), (74, 70, 68), (52, 48, 48)], 12),
    ("PIG_LEG", art("0010 1002 0100 0020 3343 4434"), [(196, 116, 116), (166, 92, 96)], 12),
    ("SHEEP_LEG", art("0010 1002 0100 0021 3343 4434"), [(120, 92, 74), (92, 70, 58)], 12),
    ("COW_FACE", art("33000033 03300330 45033054 45033054 00033000 06666660 07766770 06666660"),
     [(214, 210, 206), (236, 236, 236), BLACK, (190, 164, 154), (96, 74, 70)], 12),
    ("PIG_FACE", art("00200000 02000010 00000000 54000045 54000045 00000000 01000020 00100100"),
     [(200, 120, 124), WHITE, BLACK], 12),
    ("SNOUT", art("0000 3003 1001"), [(128, 60, 66)], 12),
    ("SHEEP_FACE", art("333333 300003 540045 540045 006600 017710"),
     [(236, 236, 232), WHITE, BLACK, (222, 150, 146), (186, 112, 112)], 12),
    ("HEN_FACE", art("0020 5005 0000 0000 0000 0100"), [(200, 200, 200), WHITE, BLACK], 12),
    ("HARE_FACE", art("00200 50005 50405 03630 03330"),
     [(222, 200, 172), (150, 116, 84), BLACK, (222, 128, 130)], 12),
    ("EAR", art("00 03 30 03 30 01"), [(214, 150, 142)], 12),
    ("TURTLE_FACE", art("000200 200000 540045 001100 333333"), [(206, 200, 146), WHITE, BLACK], 12),
    ("MITE_FACE", art("000 505 010"), [(0, 0, 0), (0, 0, 0), (150, 255, 232)], 12),
    ("FOLK_FACE", art("00000200 02000000 00000010 00000000 03333330 04500540 00000000 01000010 00000000 00111100"),
     [(84, 56, 40), WHITE, (46, 104, 62)], 12),
    # you, seen from outside (src/you.c): these fit their side whatever its size (WHOLE)
    ("YOU_FACE", art("33733337 33333333 30000003 00000000 04500540 00011000 00600600 00066000"),
     [(74, 48, 34), WHITE, (40, 86, 98), (168, 108, 86), (98, 66, 46)], 12),
    ("YOU_SIDE", art("33733333 33333373 73333300 33333000 33331000 33331000 33300000 33000000"),
     [(74, 48, 34), WHITE, BLACK, BLACK, (98, 66, 46)], 12),
    ("YOU_FRONT", art("04333340 04033040 04000040 04001040 04000040 04100040 04000140 04000040 40010004 00000000"),
     [(206, 152, 116), (132, 92, 56)], 12),
]
WHOLE = {"YOU_FACE", "YOU_SIDE", "YOU_FRONT"}


def main():
    c = ["/* Generated by art/make_skins.py: don't edit by hand. */", '#include "skins.h"', "",
         "const Skin SKIN[SKINS] = {", "    /* NONE: a box of one colour */ {{0}, {{0}}, {0}, 0, 0, 0},"]
    sheet = Image.new("RGB", (len(SKINS) * 17, 16), (60, 66, 90))
    for n, (name, (px, (w, h)), own, far) in enumerate(SKINS):
        used = [px[y][x] for y in range(h) for x in range(w)]
        mean = [used.count(k) * 256 // len(used) for k in range(8)]
        mean[0] += 256 - sum(mean)
        own = own + [(0, 0, 0)] * (5 - len(own))
        c.append(f"    /* {name} */ {{\n        {{" + ",\n         ".join(", ".join(map(str, r)) for r in px) + "},")
        c.append("        {" + ", ".join("{%d, %d, %d}" % q for q in own) + "}, {" + ", ".join(map(str, mean))
                 + "}, %d, %d, %d}," % (far, *((w, h) if name in WHOLE else (0, 0))))
        base = [(150, 124, 100), (129, 107, 86), (165, 136, 110)] + own
        for y in range(h):
            for x in range(w):
                sheet.putpixel((n * 17 + x, y), base[px[y][x]])
    c += ["};", ""]
    (ROOT / "src" / "skins.c").write_text("\n".join(c), encoding="utf-8", newline="\n")
    names = ", ".join(["SK_NONE"] + ["SK_" + s[0] for s in SKINS])
    (ROOT / "src" / "skins.h").write_text(f"""/* Generated by art/make_skins.py: don't edit by hand.
 * What the animals' boxes are covered in (render.h: RBox.skin, RBox.front). */
#ifndef TERRANE_SKINS_H
#define TERRANE_SKINS_H

#include <stdint.h>

enum {{ {names}, SKINS }};

typedef struct {{
    uint8_t px[256];             /* 0 the box's colour, 1 darker, 2 lighter, 3 .. 7 own[0 .. 4] */
    uint8_t own[5][3];
    uint16_t mean[8];            /* how much of it each is, in 256ths */
    uint8_t far;                 /* blocks off, where it starts to fade into one colour */
    uint8_t w, h;                /* this much of the map covers a side whole; 0: a texel is
                                  * always a sixteenth of a block */
}} Skin;
extern const Skin SKIN[SKINS];
/* two more, made as they are needed: the side and the top of the block in your hand (you.c) */
enum {{ SK_HELD = SKINS, SK_HELD_TOP, SKINS_ALL }};
extern Skin skin_held[2];
static inline const Skin *skin_of(int i) {{ return i < SKINS ? &SKIN[i] : &skin_held[i - SKINS]; }}

#endif
""", encoding="utf-8", newline="\n")
    sheet.resize((sheet.width * 6, 96), Image.NEAREST).save(ROOT / "art" / "skins-6x.png")
    print(f"wrote src/skins.c, src/skins.h ({len(SKINS)} skins) and art/skins-6x.png")


if __name__ == "__main__":
    main()
