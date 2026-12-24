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


def slime():
    """Jelly: a lit rim, and something darker inside."""
    px = shares(noise(320, 3, 3), [(1, .16), (0, .68), (2, .16)])
    for y in range(S):
        for x in range(S):
            d = (x - 7) ** 2 + (y - 6) ** 2
            px[y][x] = 2 if x == 0 or y == 0 else 1 if x == 13 or y == 11 or d < 12 else px[y][x]
    return px


def wraps():
    """Strips of linen wound round, a shadow under each."""
    px = fur(316, 4, 1)
    for y in range(S):
        for x in range(S):
            k = (y + x // 5) % 4
            px[y][x] = 3 if k == 0 else 2 if k == 1 and px[y][x] != 1 else px[y][x]
    return px


def plates():
    """Ridged plates across a back: a dark line behind each, its edge lit."""
    px = fur(314, 3, 1)
    for y in range(S):
        for x in range(S):
            px[y][x] = 3 if y % 5 == 0 or x == 7 else 2 if y % 5 == 1 else px[y][x]
    return px


def wing():
    """A moth's wing: darker veins, and an eye in the middle to frighten with."""
    px = fur(315, 1, 3)
    for y in range(S):
        for x in range(S):
            d = (x - 7.5) ** 2 + (y - 7.5) ** 2
            if d < 4:
                px[y][x] = 5
            elif d < 11:
                px[y][x] = 4
            elif d < 19:
                px[y][x] = 3
            elif x in (0, 15) or y in (0, 15):
                px[y][x] = 6 if (x + y) % 3 else 3
            elif (x + 2 * y) % 7 == 0:
                px[y][x] = 3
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
    # the monsters (src/foes.c)
    ("ZOMBIE_FACE", art("00100000 10000010 03300330 34300343 03300330 00011000 05655650 00555500"),
     [(48, 66, 40), (232, 230, 196), (56, 28, 26), (206, 200, 168)], 12),
    ("RAGS", art("00000000 01000010 00010000 00003300 00034330 10033300 00003000 00100000 03000010 34000100 33300003 "
                 "03403043"), [(104, 138, 84), (70, 96, 58)], 12),
    ("RAG_ARM", art("3343 3433 3333 4343 3403 0310 1000 0100 0002 0010 1001 0100"), [(132, 78, 56), (100, 58, 42)], 12),
    ("RAG_LEG", art("0100 0010 1000 0002 0100 0010 1000 0010 0303 3033 3343 4334"), [(104, 138, 84), (74, 100, 62)], 12),
    ("BONE", (shares(noise(318, 2, 3), [(3, .05), (1, .27), (0, .4), (2, .28)]), (16, 16)), [(120, 114, 104)], 7),
    ("RIBS", art("00000000 33300333 02000020 33300333 00000000 33300333 10000001"), [(38, 36, 42)], 14),
    ("SKULL", art("02000020 00000000 00000000 33300333 34300343 03033030 00033000 05353530"),
     [(38, 34, 40), (176, 60, 48), (236, 232, 218)], 14),
    ("SPIDER", ([[3 if (abs(x - 5) + y) % 6 == 0 and abs(x - 5) < 4 else v for x, v in enumerate(row)]
                 for y, row in enumerate(fur(319))], (16, 16)), [(176, 142, 104)], 12),
    ("SPIDER_FACE", art("00000000 03000030 00300300 30000003 00033000 10000001 04444440"),
     [(196, 40, 34), (30, 22, 24)], 12),
    ("SLIME", (slime(), (16, 16)), [], 12),
    ("SLIME_FACE", art("22222222222222 20000000000000 20000000000001 20333000033301 20343000034301 20333000033301 "
                       "20000000000001 20000000000001 20003333330001 20000333300001 20000000000001 11111111111111"),
     [(32, 66, 30), (240, 252, 222)], 16),
    ("MAGMA", (shares(noise(317, 3, 3), [(3, .1), (4, .1), (1, .28), (0, .32), (2, .2)]), (16, 16)),
     [(255, 156, 48), (196, 70, 24)], 12),
    ("MAGMA_FACE", art("01004000001000 00014000200000 20000000000410 04400000004400 00440000044001 00000000000000 "
                       "01000000000200 00000100000000 00433333333400 00343434343300 02004444440010 00100000000000"),
     [(255, 156, 48), (196, 70, 24)], 16),
    ("WRAPS", (wraps(), (16, 16)), [(132, 112, 78)], 12),
    ("MUMMY_FACE", art("22222222 01000010 33333333 44444444 44444444 00000333 33320000 01002222"),
     [(132, 112, 78), (44, 34, 30)], 12),
    ("WITCH_FACE", art("00000000 33000033 00300300 04500540 10000001 00100100 06000060 00676700"),
     [(120, 116, 112), (236, 234, 220), (132, 56, 168), (70, 38, 40), (214, 200, 150)], 12),
    ("WRAITH_FACE", art("0000000000 0022222200 0233333310 0233333310 0233333310 0233333310 0233333310 0213333110 "
                        "0011111100 0000000000"), [(18, 18, 28)], 14),
    ("ROCK", (shares(noise(312, 3, 3), [(3, .09), (1, .28), (0, .36), (2, .27)]), (16, 16)), [(58, 54, 56)], 9),
    ("CAP", (shares(noise(313, 4, 4), [(1, .3), (0, .4), (2, .12), (3, .18)]), (16, 16)), [(244, 222, 168)], 14),
    ("CAP_FACE", art("111111111 000000000 040000040 004000400 044000440 034000430 000000000 000000000 044444440 "
                     "045454540 004444400 000000000"), [(206, 92, 214), (44, 32, 52), (236, 226, 200)], 12),
    ("WING", (wing(), (16, 16)), [(66, 50, 78), (236, 176, 84), (40, 28, 48), (206, 190, 212)], 14),
    ("MOTH_FACE", art("001100 330033 343343 330033 000000 001100"), [(30, 22, 36), (255, 214, 120)], 12),
    ("PLATES", (plates(), (16, 16)), [(30, 26, 40)], 8),
    ("EYE", art("0003000000300 0300000000030 0000444440000 0004455544000 0044556554400 0044567655440 "
                "0044566654400 0004455544000 0000444440000 0300000000300 0003000030000 0000000000000"),
     [(206, 120, 140), (120, 66, 186), (176, 104, 246), (26, 14, 44), (250, 240, 255)], 16),
    ("GRIM_FACE", art("0110000110 3333333333 0333333330 0344334430 0333333330 0000330000 0303030303 0333333330"),
     [(46, 42, 54), (150, 255, 238)], 14),
    # 2.0
    ("WOLF_FACE", art("100001 000000 003300 450054 000000 022220"), [(96, 92, 92), (34, 30, 30), (226, 178, 84)], 12),
    ("CAT_FACE", art("30303 03030 45054 00600 27072"), [(156, 92, 40), (40, 60, 30), (150, 208, 96), (222, 128, 130), (60, 36, 30)], 12),
    ("TABBY", ([[3 if y % 5 == 1 and x % 7 else v for x, v in enumerate(row)] for y, row in enumerate(fur(330))], (16, 16)),
     [(166, 98, 42)], 10),
    ("GOAT_FACE", art("00200 02000 45054 00000 00000 01610 01110"), [(0, 0, 0), (44, 34, 28), (222, 178, 96), (92, 70, 66)], 12),
    ("SQUID_FACE", art("000000000 010000100 000000000 000000000 344000443 344000443 000000000 000555000 000000010"),
     [(22, 34, 48), (232, 238, 236), (30, 40, 56)], 12),
    ("BAT_FACE", art("1001 4004 0330 0550"), [(30, 22, 24), (236, 206, 120), (240, 236, 226)], 12),
    ("GUARD_FACE", art("00000000 33333333 34433443 33333333 00033000 00033000 10033001 11111111"), [(58, 52, 50), (255, 204, 106)], 14),
    ("CINDER_FACE", art("222222222 222222222 233222332 234222432 222222222 222222222 223333322 222333222 222222222"),
     [(108, 34, 16), (255, 246, 196)], 14),
    ("DRIFT_FACE", art("20000000000002 00000000000000 00010000000100 00000000000000 03330000033300 00333000333000 00000000000000 "
                       "00040000004000 00040000004000 00000000000000 00000333300000 00003555530000 00003333330000 01000000000010"),
     [(92, 84, 92), (176, 160, 168), (196, 74, 60)], 24),
    ("TUSK_FACE", art("0010000100 1000000001 0333003330 0453003540 0000000000 0001111000 0016666100 0011111100"),
     [(146, 82, 70), (240, 236, 222), (32, 26, 28), (178, 98, 88)], 12),
    ("RAIDER_FACE", art("33333333 30000003 04500540 00000000 66666666 66766766 66666666 36666663"),
     [(58, 50, 48), (228, 226, 214), (40, 34, 30), (142, 44, 38), (108, 32, 30)], 12),
    # you, seen from outside (src/you.c): these fit their side whatever its size (WHOLE)
    ("YOU_FACE", art("33733337 33333333 30000003 00000000 04500540 00011000 00600600 00066000"),
     [(74, 48, 34), WHITE, (40, 86, 98), (168, 108, 86), (98, 66, 46)], 12),
    ("YOU_SIDE", art("33733333 33333373 73333300 33333000 33331000 33331000 33300000 33000000"),
     [(74, 48, 34), WHITE, BLACK, BLACK, (98, 66, 46)], 12),
    ("YOU_FRONT", art("04333340 04033040 04000040 04001040 04000040 04100040 04000140 04000040 40010004 00000000"),
     [(206, 152, 116), (132, 92, 56)], 12),
]
WHOLE = {"WING", "DRIFT_FACE", "YOU_FACE", "YOU_SIDE", "YOU_FRONT"}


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
