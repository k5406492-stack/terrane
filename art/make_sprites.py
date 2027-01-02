"""Pictures for the blocks that aren't cubes (src/shapes.h): 16 x 16 with see-through dots,
drawn here by our own hand and rules. They stay out of the atlas (its textures are kept lit
in twelve distances): the few in view are lit as they are drawn.

  py -3.13 art\\make_sprites.py     writes src/sprites.c, src/sprites.h and art/sprites-6x.png
"""
import math
import random
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
KEY = 0xF81F
WOOD = [(96, 70, 36), (124, 92, 50), (152, 116, 66), (178, 140, 84)]


def blank():
    return [[None] * 16 for _ in range(16)]


def torch():
    px = blank()
    for y in range(6, 16):
        for x in (7, 8):
            px[y][x] = WOOD[2 if x == 7 else 1] if y > 8 else (72, 52, 30)
    px[6] = [None] * 7 + [(255, 246, 190), (255, 224, 120)] + [None] * 7
    px[7] = [None] * 7 + [(255, 212, 96), (250, 172, 52)] + [None] * 7
    px[12][7] = px[10][8] = WOOD[0]
    return px


def flame():
    px = blank()
    rows = {2: "......r.........", 3: ".....rro........", 4: "......oor.......", 5: "......oyyr......",
            6: ".....oyywo......", 7: ".....oywwo......", 8: "......oyo......."}
    pal = {"r": (226, 92, 28), "o": (248, 148, 44), "y": (255, 208, 92), "w": (255, 246, 196)}
    for y, r in rows.items():
        for x, c in enumerate(r):
            px[y][x] = pal.get(c)
    return px


def orb():
    """Experience: a small green light."""
    px = blank()
    rows = ["..gggg..", ".gyyyyg.", "gyywwyyg", "gywwwwyg", "gywwwyyg", "gyywyygd", ".gyygdd.", "..gddd.."]
    pal = {"g": (110, 200, 40), "y": (180, 250, 80), "w": (240, 255, 190), "d": (70, 150, 30)}
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            px[4 + y][4 + x] = pal.get(c)
    return px


def ladder():
    px = blank()
    for y in range(16):
        for x in (2, 3, 12, 13):
            px[y][x] = WOOD[3 if x in (2, 12) else 1]
    for y in (1, 5, 9, 13):
        for x in range(1, 15):
            px[y][x], px[y + 1][x] = WOOD[3 if (x * 5 + y) % 7 else 2], WOOD[0]
    return px


BLANKET = [(26, 92, 112), (34, 110, 130), (44, 128, 148), (62, 150, 168)]
LINEN = [(206, 198, 184), (222, 216, 204), (236, 232, 222), (246, 244, 238)]


def weave(pal, seed):
    rnd = random.Random(seed)
    return [[pal[min(3, max(0, 1 + (y % 4 == 3) * -1 + (x + y) % 2 + (rnd.random() < .2)))] for x in range(16)]
            for y in range(16)]


def bed_top(head):
    px = weave(BLANKET, 3)
    if head:
        linen = weave(LINEN, 4)
        for y in range(9):
            px[y] = linen[y]
        for y in range(2, 8):                       # the pillow: a lit top edge, a shaded foot
            for x in range(2, 14):
                px[y][x] = LINEN[3 if y < 4 else 2]
        for x in range(2, 14):
            px[8][x] = (180, 172, 158)
        for y in range(2, 9):
            px[y][1] = px[y][14] = (190, 182, 168)
        for x in range(16):
            px[9][x], px[10][x] = (224, 196, 120), BLANKET[0]
    else:
        for x in range(16):
            px[13][x], px[14][x] = (224, 196, 120), BLANKET[0]
    for y in range(16):
        px[y][0] = px[y][15] = tuple(int(c * .82) for c in px[y][0])
    return px


def bed_side(head):
    px = weave(LINEN if head else BLANKET, 5)
    for y in range(9, 16):
        for x in range(16):
            px[y][x] = WOOD[1 + (x * 3 + y * 5) % 7 // 5]
    for x in range(16):
        px[9][x], px[12][x] = WOOD[0], WOOD[0]
    return px


def wheat(stage):
    """Blades in clumps; ripe, a bearded ear on each."""
    px, rnd = blank(), random.Random(40 + stage)
    greens = [(38, 104, 20), (54, 134, 28), (76, 164, 40), (112, 190, 60)]
    if stage == 2:
        greens = [(76, 116, 28), (112, 142, 40), (146, 166, 54), (178, 186, 76)]
    if stage == 3:
        greens = [(128, 112, 36), (170, 138, 46), (206, 168, 62), (236, 206, 104)]
    tall = [5, 10, 13, 15][stage]
    for n, x in enumerate((1, 3, 4, 6, 8, 9, 11, 13, 14)):
        if stage == 0 and n % 4 == 2:
            continue
        h = tall - rnd.randrange(0, 3 + stage)
        for k in range(h):
            px[15 - k][x] = greens[min(3, k * 4 // tall)]
        for side, at in ((-1, h - 2), (1, h - 3 - rnd.randrange(2))):
            if 0 <= x + side < 16 and at > 0 and rnd.random() < .7:
                px[15 - at][x + side] = greens[2 if side > 0 else 3]
        if stage > 1:
            for k in range(1 if stage == 3 else 3, 7):
                if x + (k & 1) < 16:
                    px[15 - h + k][x + (k & 1)] = greens[1 + k % 3]
    return px


SAPLING = {   # its leaves (dark to light), its stem, its outline: how far out on each row from the top
    "BROAD": ([(34, 74, 20), (52, 100, 30), (74, 130, 42), (100, 158, 60)], (104, 78, 44), [0, 2, 3, 4, 4, 3, 4, 3, 1]),
    "PINE": ([(20, 46, 30), (32, 66, 42), (48, 88, 56), (68, 112, 74)], (84, 62, 38), [0, 1, 1, 2, 1, 3, 2, 4, 3, 4]),
    "PALE": ([(66, 100, 44), (92, 130, 62), (116, 158, 80), (144, 184, 104)], (214, 214, 206), [1, 2, 2, 3, 2, 3, 2, 2, 1]),
    "SAVANNA": ([(72, 86, 26), (96, 112, 36), (122, 138, 48), (150, 164, 68)], (116, 106, 94), [3, 5, 5, 2]),
    "BLOSSOM": ([(200, 110, 150), (226, 144, 178), (242, 174, 202), (254, 210, 228)], (74, 52, 40), [0, 2, 4, 4, 5, 4, 3, 1]),
    "DARK": ([(18, 42, 12), (30, 64, 20), (44, 86, 28), (62, 108, 40)], (60, 42, 24), [2, 4, 5, 5, 4, 5, 3]),
    "RAIN": ([(16, 52, 16), (26, 80, 24), (38, 108, 32), (56, 138, 46)], (90, 70, 36), [0, 1, 3, 2, 4, 2, 4, 5, 3, 1]),
}


def sapling(kind):
    leaf, stem, rows = SAPLING[kind]
    px, rnd = blank(), random.Random(kind)
    for y in range(4, 16):
        px[y][7] = stem
        if y > 11:
            px[y][8] = tuple(int(c * .75) for c in stem)
    for k, wide in enumerate(rows):
        for x in range(8 - wide - 1, 8 + wide):
            if abs(x - 7) == wide and wide > 1 and rnd.random() < .35:
                continue
            if wide > 2 and rnd.random() < .17:
                continue                            # the sky shows through
            light = 2 - (k * 2 // len(rows)) + (x < 7) + rnd.choice((-1, 0, 0, 1))
            px[2 + k][x] = leaf[min(3, max(0, light))]
    return px


def flower(petal, heart, seed):
    px, rnd = blank(), random.Random(seed)
    for y in range(9, 16):
        px[y][8 if y == 12 else 7] = (52, 108, 34) if y % 3 else (74, 138, 46)
    for x, y in ((5, 12), (6, 13), (9, 11), (10, 10), (6, 14)):
        px[y][x] = (74, 138, 46)
    for y, r in enumerate([".ppp..", "pppppp", "pphhpp", ".phhp.", "..pp.."]):
        for x, c in enumerate(r):
            if c != ".":
                px[4 + y][5 + x] = heart if c == "h" else petal[(y > 1) ^ (rnd.random() < .25)]
    return px


def tuft(dry):
    px, rnd = blank(), random.Random(77 + dry)
    pal = [(92, 64, 30), (124, 88, 44), (156, 116, 62)] if dry else [(52, 88, 32), (74, 116, 44), (100, 146, 62)]
    if dry:                                         # twigs: from where, which way, how long
        for x, y, dx, n, c in ((7, 15, 0, 5, 0), (8, 15, 0, 3, 1), (7, 11, -1, 4, 0), (7, 11, 1, 6, 1), (8, 12, 1, 4, 0), (4, 8, 0, 4, 1), (4, 9, -1, 3, 2),
                               (7, 10, 0, 6, 1), (7, 7, -1, 3, 2), (11, 9, 1, 3, 2), (12, 6, 0, 3, 2), (10, 8, 0, 3, 1), (6, 13, -1, 4, 1)):
            for k in range(n):
                if 0 <= x < 16:
                    px[y - k][x] = pal[min(2, c + (k * 2 > n))]
                x += dx
        return px
    for x in range(1, 15):
        if rnd.random() < .16:
            continue
        h, lean = rnd.randrange(6, 15), rnd.choice((-1, 0, 0, 1))
        for k in range(h):
            px[15 - k][max(0, min(15, x + lean * (k // 5)))] = pal[min(2, k * 3 // h)]
    return px


def toadstool(cap):
    px = blank()
    for y in range(10, 16):
        px[y][7], px[y][8] = (222, 214, 198), (190, 180, 162)
    for y, (a, b) in enumerate([(6, 10), (5, 11), (4, 12), (4, 12), (5, 11)]):
        for x in range(a, b):
            px[6 + y][x] = cap[0 if y < 1 or x == a else 2 if y > 3 or x == b - 1 else 1]
    if cap[0][0] > cap[0][1] * 2:
        for x, y in ((6, 8), (9, 7), (10, 9), (7, 9)):
            px[y][x] = (240, 232, 218)
    return px


def swirl():
    """The way to the ember world: a curtain of turning light with holes in it."""
    import math
    px, pal = blank(), [(74, 20, 130), (104, 34, 176), (142, 58, 220), (196, 120, 252)]
    for y in range(16):
        for x in range(16):
            a = math.sin((x + 2 * math.sin(y * math.pi / 8)) * math.pi / 4) + math.cos((y * 1.0 + x * .5) * math.pi / 4)
            px[y][x] = None if (x * 7 + y * 13) % 9 == 0 else pal[min(3, max(0, int((a + 2) * 1.05)))]
    return px


def spark_torch(on):
    px = torch()
    a, b = ((255, 170, 140), (240, 44, 28)) if on else ((112, 30, 24), (74, 18, 14))
    px[6][7], px[6][8], px[7][7], px[7][8] = a, b, b, b
    return px


def reeds():
    """Three canes with a joint every few dots and a leaf or two."""
    px = blank()
    pal = [(92, 134, 60), (124, 170, 84), (152, 196, 108), (182, 218, 138)]
    for x, first, wide in ((2, 0, 2), (7, 0, 3), (12, 0, 2)):
        for y in range(first, 16):
            for k in range(wide):
                px[y][x + k] = pal[(3 if k == 0 else 2 if k == 1 and wide == 3 else 1)]
            if (y + x * 3) % 6 == 2:
                for k in range(wide):
                    px[y][x + k] = pal[0]
                    if y:
                        px[y - 1][x + k] = pal[3 if k < 2 else 2]
    for x, y, dx, n in ((4, 4, 1, 3), (6, 9, -1, 3), (10, 6, 1, 2), (11, 12, -1, 2), (1, 11, -1, 2), (14, 3, 1, 2)):
        for k in range(n):
            if 0 <= x < 16 and 0 <= y < 16:
                px[y][x] = pal[1 if k == n - 1 else 2]
            x, y = x + dx, y - (k > 0)
    return px


def berry_bush():
    """A low round bush full of berries, sky between its leaves."""
    px, rnd = blank(), random.Random(150)
    pal = [(30, 66, 24), (44, 90, 32), (62, 116, 42), (86, 144, 58)]
    for y in range(2, 16):
        half = [3, 5, 6, 7, 7, 8, 8, 8, 8, 8, 7, 7, 6, 5][y - 2]
        for x in range(8 - half, 8 + half):
            if rnd.random() < (.36 if abs(x - 7.5) > half - 2.2 else .16):
                continue
            px[y][x] = pal[min(3, max(0, 2 - (y - 2) // 6 + (x < 7) * (y < 9) + rnd.choice((-1, 0, 0, 1))))]
    for y in range(12, 16):
        for x in (5, 8, 10):
            px[y][x] = (84, 60, 36)
    for x, y in ((4, 6), (9, 4), (12, 8), (7, 9), (3, 11), (11, 12)):
        px[y][x], px[y][x + 1], px[y + 1][x], px[y + 1][x + 1] = (232, 84, 84), (196, 32, 44), (196, 32, 44), (140, 18, 32)
    return px


def glass():
    """Clear, with a pale frame and two glints."""
    px = blank()
    frame, light, glint = (196, 220, 228), (226, 242, 246), (238, 250, 252)
    for i in range(16):
        px[0][i] = px[i][0] = light
        px[15][i] = px[i][15] = frame
    px[0][0] = px[15][15] = px[0][15] = px[15][0] = (172, 200, 210)
    for x, y in ((3, 5), (4, 4), (5, 3), (3, 6), (4, 5), (5, 4), (6, 3), (9, 12), (10, 11), (11, 10), (12, 9)):
        px[y][x] = glint
    return px


IRON = [(48, 52, 62), (66, 72, 84), (90, 96, 110), (124, 130, 144)]
GLOW = [(214, 118, 34), (246, 168, 62), (255, 208, 112), (255, 240, 186)]


def lantern(item=False):
    """Its sides: the light in an iron cage (rows 9 to 15), the cap (7, 8), the chain over it."""
    px = blank()
    for y in range(7):
        for x in (7, 8):
            px[y][x] = IRON[2 if (y % 4 < 2) == (x == 7) else 0] if y % 4 < 3 or x == 7 else None
    for y in (7, 8):
        for x in range(6, 10):
            px[y][x] = IRON[2 if y == 7 else 1]
    for y in range(9, 16):
        for x in range(5, 11):
            edge = y in (9, 15) or x in (5, 10)
            px[y][x] = IRON[3 if y == 9 else 1 if y == 15 else 2 if x == 5 else 1] if edge else GLOW[max(0, 3 - abs(y - 12) - (x in (6, 9)))]
    if item:
        big = blank()
        for y in range(16):
            for x in range(16):
                big[y][x] = px[min(15, 5 + (y * 11) // 16)][3 + (x * 10) // 16]
        return big
    return px


def lantern_top():
    px = [[IRON[1]] * 16 for _ in range(16)]
    for i in range(5, 11):
        px[5][i] = px[i][5] = IRON[3]
        px[10][i] = px[i][10] = IRON[0]
    for y in range(7, 9):
        for x in range(7, 9):
            px[y][x] = IRON[2]
    return px


def bell_item():
    px, gold = blank(), [(150, 96, 20), (206, 146, 34), (244, 196, 62), (255, 236, 140)]
    for y in range(1, 3):
        for x in range(3, 13):
            px[y][x] = WOOD[2 if y == 1 else 0]
    for y in range(3, 15):
        half = 3 if y < 6 else 4 if y < 11 else 5 if y < 13 else 2
        if y < 13:
            for x in range(8 - half, 8 + half):
                px[y][x] = gold[3 if x == 9 - half and y > 3 else 0 if x == 7 + half or y == 12 else 2 if x < 9 else 1]
    for y in (13, 14):
        px[y][7], px[y][8] = gold[1], gold[0]
    return px


def fern():
    px, rnd = blank(), random.Random(91)
    pal = [(40, 78, 30), (58, 104, 42), (80, 134, 58)]
    for bx, tip, lean in ((7, 1, 0), (6, 4, -1), (9, 4, 1), (5, 8, -2), (10, 8, 2)):
        for k in range(15 - tip + 1):
            y, x = 15 - k, bx + lean * k // 7
            if not 0 <= x < 16:
                continue
            px[y][x] = pal[0]
            wide = max(0, (15 - tip - k) // 3) if k > 2 else 0
            if k % 2:
                for d in range(1, min(3, wide) + 1):
                    for q in (x - d, x + d):
                        if 0 <= q < 16:
                            px[y][q] = pal[2 if d == wide else 1]
    return px


def tall_grass(top):
    """One plant two cells high: the lower half full, the blades thinning out above."""
    px, rnd = blank(), random.Random(120)
    pal = [(46, 80, 28), (62, 102, 38), (84, 130, 52), (110, 156, 70)]
    for x in range(1, 15):
        high, lean = rnd.randrange(17, 31) if x % 3 else rnd.randrange(10, 18), rnd.choice((-1, 0, 0, 1))
        for k in range(high):
            y = 31 - k - (0 if top else 16)
            if 0 <= y < 16:
                px[y][max(0, min(15, x + lean * (k // 9)))] = pal[min(3, k * 4 // high)]
    if top:
        return px
    for x in range(16):
        if px[15][x] is None and x % 5:
            px[15][x] = px[14][x] = pal[0]
    return px


def daisy(petal, heart, seed, tall):
    px = blank()
    for y in range(tall + 2, 16):
        px[y][7] = (52, 108, 34) if y % 3 else (74, 138, 46)
    for x, y in ((6, 13), (5, 12), (8, 11), (9, 10), (6, 14)):
        px[y][x] = (74, 138, 46)
    for y, r in enumerate(heart):
        for x, c in enumerate(r):
            if c != ".":
                px[tall - 2 + y][4 + x] = petal[int(c)]
    return px


# --- 2.5: under the ground ---
DRIP = [(98, 74, 60), (120, 94, 78), (140, 112, 94), (166, 138, 116)]


def drip(tip, down):
    """Pointed dripstone: the wider part, and the last of it with its point."""
    px, rnd = blank(), random.Random(31 + tip)
    for y in range(16):
        k = y if down else 15 - y                   # from where it grows out
        half = (4.2 - k * .27) if tip else 5.6 - k * .09
        if tip and k > 13:
            half = .6 if k == 14 else 0
        lo, hi = round(7.5 - half + .5), round(7.5 + half)
        for x in range(lo, hi + 1):
            t = 3 if x == lo else 0 if x == hi else 2 if x < 7 else 1
            px[y][x] = DRIP[max(0, min(3, t - (rnd.random() < .22) + (rnd.random() < .12)))]
        if k % 5 == 3 and half > 1.5:
            for x in range(lo, hi + 1):
                px[y][x] = DRIP[0 if x > 7 else 1]
    return px


def vine(lit):
    px, rnd = blank(), random.Random(41)
    pal = [(48, 72, 26), (68, 98, 34), (92, 126, 46), (118, 152, 60)]
    for x0, sway in ((4, 0), (8, 2), (11, 1)):
        for y in range(16):
            x = x0 + ((y + sway) // 3) % 2
            px[y][x] = pal[1 if y % 3 else 0]
            if (y + x0) % 4 < 2:
                for q in ((x - 1, x - 2) if (y // 4 + x0) % 2 else (x + 1, x + 2)):
                    if 0 <= q < 16 and rnd.random() < .85:
                        px[y][q] = pal[2 if q % 2 else 3]
    if lit:
        for x, y in ((3, 5), (9, 2), (11, 9), (6, 11)):
            for j, r in enumerate(["ab", "bc"]):
                for i, c in enumerate(r):
                    px[y + j][x + i] = {"a": (255, 238, 150), "b": (250, 182, 62), "c": (206, 120, 30)}[c]
            px[y - 1][x] = pal[0]
    return px


def cobweb():
    px = blank()
    a, b = (236, 238, 240), (196, 200, 206)
    for k in range(16):
        px[k][k] = px[k][15 - k] = a
        px[k][7 if k < 8 else 8] = px[7 if k < 8 else 8][k] = b
    for r in (3, 6):
        for t in range(-r, r + 1):
            bend = r - (abs(t) * (r - abs(t))) // (r + 1) // 2
            for x, y in ((7 + t, 7 - bend), (8 + t, 8 + bend), (7 - bend, 7 + t), (8 + bend, 8 + t)):
                if 0 <= x < 16 and 0 <= y < 16:
                    px[y][x] = b if (x + y) % 3 else a
    return px


def rail():
    px = blank()
    for y in (1, 5, 9, 13):
        for x in range(1, 15):
            px[y][x], px[y + 1][x] = WOOD[2 if (x * 3 + y) % 5 else 1], WOOD[0]
    for y in range(16):
        for x, c in ((2, (214, 214, 218)), (3, (142, 142, 148)), (12, (214, 214, 218)), (13, (142, 142, 148))):
            px[y][x] = c
    return px


def rail_bend():
    """The rail round a corner: from the left edge to the top one."""
    px = blank()
    for y in range(16):
        for x in range(16):
            r, a = math.hypot(x + .5, y + .5), math.degrees(math.atan2(y + .5, x + .5))
            off = min((a - t for t in (11, 34, 56, 79)), key=abs) * r * math.pi / 180
            if abs(off) < 1.1 and 1 < r < 15.2:
                px[y][x] = WOOD[2 if (x * 3 + y) % 5 else 1] if off < 0 else WOOD[0]
            for at in (2, 12):
                if at <= r < at + 2:
                    px[y][x] = (214, 214, 218) if r < at + 1 else (142, 142, 148)
    return px


def power_rail(on):
    """Rails of gold, and between them a strip that glows while a spark runs in it."""
    px = rail()
    for y in range(16):
        for x, c in ((2, (252, 214, 92)), (3, (190, 132, 34)), (12, (252, 214, 92)), (13, (190, 132, 34))):
            px[y][x] = c
        px[y][7], px[y][8] = ((255, 92, 58), (214, 34, 24)) if on else ((104, 26, 20), (72, 16, 14))
    if on:
        for y in (3, 7, 11, 15):
            px[y][7] = (255, 190, 150)
    return px


def broadleaf():
    """From above: one wide leaf, notched where its stem comes in."""
    px, pal = blank(), [(60, 92, 34), (82, 122, 44), (104, 148, 54), (132, 176, 72)]
    for y in range(16):
        for x in range(16):
            dx, dy = x - 7.5, y - 7.5
            if abs(dx) + abs(dy) > 12.5 or max(abs(dx), abs(dy)) > 7.6 or (y > 11 and abs(dx) < (y - 10) * .5):
                continue
            edge = abs(dx) + abs(dy) > 11 or max(abs(dx), abs(dy)) > 7
            rib = abs(dx) < 1 or (abs(abs(dx) - (12 - y) * .9) < .6 and y < 12)
            px[y][x] = pal[0 if edge else 3 if rib else 2 if (x * 5 + y * 3) % 7 < 4 else 1]
    return px


def lichen():
    px, rnd = blank(), random.Random(57)
    pal = [(78, 96, 88), (112, 134, 120), (146, 172, 150), (188, 210, 184)]
    for x0, y0, r in ((3, 3, 3), (10, 4, 4), (6, 10, 4), (13, 12, 3), (1, 13, 2)):
        for y in range(16):
            for x in range(16):
                d = abs(x - x0) + abs(y - y0) + rnd.random() * 1.6
                if d < r + 1 and rnd.random() < .86:
                    px[y][x] = pal[3 if d < 1.3 else 2 if d < r - .6 else rnd.choice([0, 1])]
    return px


def roots():
    px, rnd = blank(), random.Random(61)
    pal = [(104, 70, 48), (138, 96, 66), (170, 126, 90)]
    for x0 in (2, 5, 7, 10, 13):
        x = x0
        for y in range(rnd.randrange(8, 16)):
            px[y][x] = pal[2 if y < 2 else rnd.choice([0, 1, 1])]
            if y % 3 == 2:
                x = max(0, min(15, x + rnd.choice([-1, 0, 1])))
                px[y][x] = pal[1]
    for x in range(1, 15):
        if x % 4:
            px[0][x] = pal[1]
    return px


def cluster():
    """Crystals grown out of the rock, for the slot and the hand."""
    px = blank()
    pal = {"d": (84, 56, 142), "m": (128, 94, 194), "l": (168, 132, 228), "w": (226, 206, 255)}
    rows = ["................", "................", ".......w........", "......wlm.......", "......wlm...w...", "...w..wlm..wlm..",
            "..wlm.wlm..wlm..", "..wlm.wlmd.wlmd.", "..wlmdwlmd.wlmd.", "...wlmwlmdwlmd..", ".w.wlmwlmdwlmd.w", "wlm.wlwlmdlmd.wm",
            "wlmmwlwlmdlmdwlm", ".wlmdwwlmdlmdlmd", "..dmddmlmddmdmd.", "...dddddddddd..."]
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            px[y][x] = pal.get(c)
    return px


SPRITES = {
    "ORB": orb(), "TORCH": torch(), "FLAME": flame(), "LADDER": ladder(), "BED_HEAD": bed_top(True), "BED_FOOT": bed_top(False),
    "BED_SIDE_HEAD": bed_side(True), "BED_SIDE": bed_side(False),
    "WHEAT_0": wheat(0), "WHEAT_1": wheat(1), "WHEAT_2": wheat(2),
    **{f"SAPLING_{k}": sapling(k) for k in ("BROAD", "PINE", "PALE", "SAVANNA", "RAIN", "BLOSSOM", "DARK")},
    "FLOWER_RED": flower([(222, 40, 34), (190, 26, 26)], (60, 30, 24), 1),
    "FLOWER_YELLOW": flower([(252, 220, 60), (236, 190, 36)], (208, 140, 26), 2),
    "TUFT": tuft(0), "TOAD_BROWN": toadstool([(176, 134, 96), (150, 110, 76), (118, 84, 56)]),
    "TOAD_RED": toadstool([(226, 60, 48), (196, 38, 32), (150, 24, 22)]), "DEAD_BUSH": tuft(1),
    "FERN": fern(),
    "FLOWER_BLUE": daisy([(58, 84, 200), (92, 124, 232), (134, 162, 248), (38, 48, 130)],
                         [".1.2.1.", "0121210", ".11321.", "0213120", ".0.1.0."], 3, 5),
    "FLOWER_WHITE": daisy([(196, 200, 206), (228, 230, 234), (250, 250, 250), (246, 202, 56)],
                          ["..121..", ".12221.", "1233321", ".02331.", "..010.."], 4, 5),
    "TALL": tall_grass(False), "TALL_TOP": tall_grass(True),
    "WHEAT_RIPE": wheat(3), "REEDS": reeds(), "BERRY_BUSH": berry_bush(), "GLASS": glass(), "LANTERN": lantern(),
    "LANTERN_TOP": lantern_top(), "LANTERN_ITEM": lantern(True), "BELL_ITEM": bell_item(),
    "PORTAL": swirl(), "SPARK_TORCH": spark_torch(1), "SPARK_TORCH_OFF": spark_torch(0),
    "DRIP_TIP": drip(1, 0), "DRIP": drip(0, 0), "DRIP_TIP_DOWN": drip(1, 1), "DRIP_DOWN": drip(0, 1), "VINE": vine(0), "VINE_LIT": vine(1),
    "WEB": cobweb(), "RAIL": rail(), "BROADLEAF": broadleaf(), "LICHEN": lichen(), "ROOTS": roots(), "CLUSTER": cluster(),
    "RAIL_BEND": rail_bend(), "RAIL_POWER": power_rail(0), "RAIL_POWER_ON": power_rail(1),
}


def frame_top():
    """The gate's frame from above: pale stone, a green rim, and the hollow an eye goes into."""
    import make_art
    stone = make_art.TEX["pale_stone"]
    px = blank()
    rim = [(38, 92, 80), (62, 132, 110), (96, 170, 138)]
    rng = random.Random(71)
    for y in range(16):
        for x in range(16):
            d = min(x, y, 15 - x, 15 - y)
            px[y][x] = stone[y][x] if d in (0, 3) else rim[rng.choice((0, 1, 1, 2)) if d == 1 else rng.choice((0, 0, 1))] if d < 3 else \
                (22, 38, 36) if d > 4 else (44, 66, 58)
    for x, y in ((1, 1), (14, 1), (1, 14), (14, 14)):
        px[y][x] = stone[y][x]
    return px


def frame_side():
    import make_art
    stone = make_art.TEX["pale_stone"]
    px = [[stone[y][x] for x in range(16)] for y in range(16)]
    for x in range(16):                      # (its top 13 rows from the bottom show)
        px[3][x] = [(62, 132, 110), (96, 170, 138), (38, 92, 80)][(x * 7 // 3) % 3]
        px[4][x] = [(38, 92, 80), (62, 132, 110)][(x // 2) % 2]
        if x % 5 in (1, 2):
            px[5][x] = (38, 92, 80)
        if x % 5 == 1:
            px[6][x] = (54, 112, 92)
    return px


def frame_eye():
    px = blank()
    for y in range(16):
        for x in range(16):
            d = abs(x - 7.5) + abs(y - 7.5)
            px[y][x] = (18, 44, 34) if abs(x - 7.5) < 1 and abs(y - 7.5) < 3 else (206, 232, 120) if d < 3.5 else (92, 178, 106) if d < 5.5 else (34, 100, 78)
    return px


def gate():
    """The open gate: night, with far lights in it."""
    px = blank()
    rng = random.Random(9)
    for y in range(16):
        for x in range(16):
            px[y][x] = (6 + rng.randrange(6), 12 + rng.randrange(10), 24 + rng.randrange(14))
    for _ in range(22):
        px[rng.randrange(16)][rng.randrange(16)] = rng.choice([(72, 150, 148), (120, 96, 190), (50, 110, 150), (186, 226, 214), (60, 70, 140)])
    return px


def egg():
    px = blank()
    rng = random.Random(27)
    for y in range(16):
        for x in range(16):
            px[y][x] = rng.choice([(14, 8, 20), (20, 12, 28), (10, 6, 14), (26, 14, 36)])
    for _ in range(16):
        x, y = rng.randrange(16), rng.randrange(16)
        px[y][x] = (92, 32, 126)
        px[y][(x + 1) % 16] = (52, 22, 74)
    return px


SPRITES.update({"FRAME_TOP": frame_top(), "FRAME_SIDE": frame_side(), "FRAME_EYE": frame_eye(), "GATE": gate(), "EGG": egg()})


def wart(stage):
    """Ember wart: clumps on short stalks, higher and fuller with each stage."""
    px = blank()
    rng = random.Random(80 + stage)
    red = [(120, 16, 26), (168, 28, 34), (206, 52, 48), (236, 96, 80)]
    tall = (4, 7, 11)[stage]
    for x0, off in ((1, 0), (5, 2), (9, 1), (13, 0)) if stage else ((3, 0), (11, 1)):
        top = 15 - tall + off
        for y in range(top + 1, 16):                      # its stalk
            px[y][x0 + 1] = (86, 22, 24) if y % 2 else (112, 34, 30)
        for cy in range(top, 15, 4):                      # and the clumps on it
            for dy in range(3 if stage else 2):
                for dx in range(3):
                    x, y = x0 + dx + (cy // 4 % 2 if stage == 2 else 0), cy + dy
                    if x < 16 and y < 16 and not (stage == 2 and dx in (0, 2) and dy == 2 and rng.random() < .5):
                        px[y][x] = red[3 if (dx, dy) == (0, 0) else 0 if dx == 2 and dy else rng.choice((1, 2, 2))]
    return px


def brewer(bottles):
    """The stand: a glowing rod in the middle, arms out to both sides, and bottles on them."""
    px = blank()
    rod = [(255, 236, 140), (238, 160, 44)]
    for y in range(2, 16):
        for x in (7, 8):
            px[y][x] = tuple(v * (16 - (y % 5 == 3) * 3) // 16 for v in rod[x - 7])
    px[2][7], px[2][8] = (255, 250, 206), (255, 220, 110)
    for x in list(range(2, 7)) + list(range(9, 14)):
        px[4][x] = (92, 92, 96) if x % 2 else (118, 118, 122)
    for x in (2, 13):
        px[5][x] = (92, 92, 96)
    if bottles:
        glass, light, red, dark = (118, 140, 152), (232, 244, 248), (222, 74, 78), (160, 40, 52)
        for x0 in (1, 11):
            for y, row in enumerate(("gg", "gg", "gwrg", "grrg", "grdg", "grdg", "gg")):
                for k, c in enumerate(row.center(4)):
                    if c != " ":
                        px[5 + y][x0 + k] = {"g": glass, "w": light, "r": red, "d": dark}[c]
    return px


SPRITES.update({**{f"WART_{k}": wart(k) for k in range(3)}, "BREWER": brewer(0), "BREWER_FULL": brewer(1)})


def trapdoor():
    """Boards in a frame with four square holes, and iron at its hinges."""
    px, rnd = blank(), random.Random(300)
    pal = [(96, 72, 38), (124, 94, 52), (148, 114, 66), (174, 138, 84)]
    for y in range(16):
        for x in range(16):
            edge = x in (0, 15) or y in (0, 15)
            hole = x in (3, 4, 5, 10, 11, 12) and y in (3, 4, 5, 10, 11, 12)
            if not hole:
                px[y][x] = pal[0 if edge and (x == 15 or y == 15) else 3 if edge else rnd.choice((1, 2, 2))]
    for x in (2, 13):
        px[1][x], px[14][x] = (150, 150, 156), (104, 104, 110)
    return px


def sign_board():
    """Pale boards with a few strokes on them, as writing looks from afar (rows 4 to 11 show on a wall)."""
    px, rnd = blank(), random.Random(301)
    pal = [(116, 90, 50), (146, 114, 66), (166, 132, 80), (186, 152, 96)]
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[0 if y in (0, 7, 15) or x == 15 else 3 if x == 0 or y in (1, 8) else rnd.choice((1, 2, 2))]
    return px


def anvil_top(worn):
    px, rnd = blank(), random.Random(302)
    pal = [(52, 52, 56), (68, 68, 72), (82, 82, 87), (104, 104, 110)]
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[3 if x == 3 or y == 0 else 0 if x == 12 or y == 15 else rnd.choice((1, 2, 2))]
    for k in range(worn * 9):
        x, y = rnd.randrange(4, 12), rnd.randrange(1, 15)
        px[y][x] = (34, 34, 38)
        if k % 2:
            px[y][min(12, x + 1)] = (44, 44, 48)
    return px


def root_crop(kind, stage):
    """Leaves in four tufts, taller each time; ripe: the roots push up out of the soil."""
    px, rnd = blank(), random.Random(310 + kind * 8 + stage)
    pal = [(34, 96, 26), (52, 128, 36), (78, 160, 50), (116, 192, 74)] if kind == 0 else [(40, 88, 34), (58, 116, 46), (80, 142, 58), (112, 172, 82)]
    tall = (3, 5, 8, 10)[stage]
    for n, x0 in enumerate((1, 5, 9, 13)):
        top = 15 - tall + (n * 3 + stage) % 3
        for y in range(top, 16):
            far = 15 - y
            px[y][x0 + 1] = pal[1 if far % 3 else 0]
            if kind == 0:
                for d in (-1, 1):
                    if (y + n + d) % 2 and y < 14 and 0 <= x0 + 1 + d < 16:
                        px[y][x0 + 1 + d] = pal[3 if y < top + 2 else rnd.choice((1, 2))]
            elif y < 14:
                for d in (-1, 1):
                    if rnd.random() < .75 and 0 <= x0 + 1 + d < 16:
                        px[y][x0 + 1 + d] = pal[3 if d < 0 and y < top + 3 else rnd.choice((0, 1, 2))]
    if stage == 3:
        root = [(196, 84, 16), (240, 128, 32), (255, 170, 76)] if kind == 0 else [(150, 108, 50), (196, 150, 78), (224, 184, 112)]
        for x0 in (1, 5, 9, 13):
            px[14][x0], px[14][x0 + 1], px[15][x0], px[15][x0 + 1] = root[2], root[1], root[1], root[0]
    return px


def stem(stage):
    px = blank()
    pal = [(70, 118, 34), (98, 146, 44), (132, 170, 58)]
    top = (12, 9, 6, 3)[stage]
    for y in range(top, 16):
        x = 7 + (y // 3 % 2)
        px[y][x], px[y][x + 1] = pal[1 if y % 3 else 2], pal[0]
        if y % 4 == 1 and stage:
            for d in (-2, -1, 2, 3):
                px[y][x + d] = pal[2 if d in (-2, 3) else 1]
    return px


def stem_bent(east):
    """A ripe stem lying over to its fruit."""
    px = blank()
    pal = [(116, 98, 34), (150, 128, 48), (182, 158, 70)]
    for x in range(8):
        y = 9 - (1 if 1 < x < 5 else 0) + (x // 7)
        for k in range(2):
            px[y + k][8 + x if east else 7 - x] = pal[2 - k if x % 3 else 1]
    for y in range(10, 16):
        px[y][7], px[y][8] = pal[1 if y % 3 else 2], pal[0]
    return px


def stony(seed, pal=((92, 92, 94), (112, 112, 114), (128, 128, 130), (146, 146, 148))):
    px, rnd = blank(), random.Random(seed)
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[3 if x == 0 or y == 0 else 0 if x == 15 or y == 15 else rnd.choice((1, 2, 2))]
    return px


def watcher(which):
    """The observer: a face that looks, and a back with a point of light, dull or lit."""
    px = stony(330)
    if which == 0:
        for x0 in (2, 10):
            for y in range(4, 8):
                for x in range(x0, x0 + 4):
                    px[y][x] = (30, 30, 34) if (x - x0) in (1, 2) and y in (5, 6) else (70, 70, 74)
        for x in range(4, 12):
            px[11][x], px[12][x] = (52, 52, 56), (160, 160, 162)
    else:
        a, b = ((255, 150, 120), (238, 40, 26)) if which == 2 else ((104, 26, 20), (70, 16, 12))
        for y in range(5, 11):
            for x in range(5, 11):
                px[y][x] = (48, 48, 52) if x in (5, 10) or y in (5, 10) else a if x < 8 and y < 8 else b
    return px


def spout(drops):
    """A dispenser's round mouth; a dropper's is a plain slit."""
    px = stony(331)
    for y in range(16):
        for x in range(16):
            if drops:
                if 4 <= x < 12 and 6 <= y < 11:
                    px[y][x] = (62, 62, 66) if y == 6 or x == 4 else (24, 24, 27)
            else:
                d = (x - 7.5) ** 2 + (y - 7.5) ** 2
                if d < 21:
                    px[y][x] = (20, 20, 23) if d < 10 else (70, 70, 74) if x + y < 15 else (158, 158, 160)
    return px


def seaweed(kind):
    """0 short seagrass, 1 and 2 the tall one and its top, 3 kelp, 4 the tip of it."""
    px, rnd = blank(), random.Random(340 + kind)
    if kind < 3:
        pal = [(24, 84, 32), (38, 112, 40), (56, 140, 50), (88, 172, 70)]
        for n in range(6):
            x, top = 1 + n * 5 // 2, 0 if kind == 1 else rnd.randrange(3, 9)
            for y in range(15, top - 1, -1):
                if y % 4 == n % 4 and 0 < x < 14:
                    x += rnd.choice((-1, 1))
                px[y][x] = pal[3 if y < top + 2 and kind != 1 else 1 + (y + n) % 2]
                if y > top + 1 and x < 15:
                    px[y][x + 1] = pal[0]
    else:
        pal = [(62, 82, 24), (86, 112, 34), (116, 144, 48), (150, 176, 72)]
        first = 4 if kind == 4 else 0
        for y in range(first, 16):
            px[y][7], px[y][8] = pal[2], pal[0]
        for n, y0 in enumerate(range(first, 16, 4)):
            for side in (0, 1):
                y = y0 + 2 * side
                for k in range(5):
                    x = 9 + k if (n + side) % 2 else 6 - k
                    for dy in range(2 if k < 4 else 1):
                        if 0 <= y - k // 2 + dy < 16:
                            px[y - k // 2 + dy][x] = pal[3 if dy == 0 and k > 1 else 2 - dy]
    return px


def coral_fan(kind):
    px, rnd = blank(), random.Random(350 + kind)
    pal = (((28, 52, 150), (48, 84, 206), (92, 134, 240)), ((160, 48, 110), (214, 86, 158), (246, 142, 198)), ((104, 24, 112), (154, 44, 162), (204, 92, 210)),
           ((130, 18, 28), (188, 34, 44), (232, 84, 84)), ((168, 134, 20), (220, 188, 40), (250, 230, 98)))[kind]
    def branch(x, y, dx, n):
        for k in range(n):
            if 0 <= int(x) < 15 and 0 <= y < 16:
                px[y][int(x)], px[y][int(x) + 1] = pal[2 if k > n - 3 else 1], pal[0 if k < n - 2 else 1]
            if n > 5 and k in (3, 6):
                branch(x, y, dx + (.9 if k == 3 else -.9), n - k - 1)
            x, y = x + dx, y - 1
    for x, dx, n in ((7, 0, 13), (6, -.55, 10), (8, .55, 10)):
        branch(x, 15, dx + rnd.uniform(-.12, .12), n - rnd.randrange(2))
    return px


SPRITES.update({"TRAPDOOR": trapdoor(), "SIGN": sign_board(), **{f"ANVIL_TOP_{k}" if k else "ANVIL_TOP": anvil_top(k) for k in range(3)},
                **{f"CARROT_{k}": root_crop(0, k) for k in range(4)}, **{f"POTATO_{k}": root_crop(1, k) for k in range(4)},
                **{f"STEM_{k}": stem(k) for k in range(4)}, "STEM_WEST": stem_bent(False), "STEM_EAST": stem_bent(True),
                "OBSERVER_FACE": watcher(0), "OBSERVER_BACK": watcher(1), "OBSERVER_ON": watcher(2), "DISPENSER": spout(False), "DROPPER": spout(True),
                "SEAGRASS": seaweed(0), "SEA_TALL": seaweed(1), "SEA_TALL_TOP": seaweed(2), "KELP": seaweed(3), "KELP_TOP": seaweed(4),
                **{f"CORAL_{k}": coral_fan(k) for k in range(5)}})


# ---- 3.0's five parts: to work at, to live with, and from the World's End and the Deeps ----
def boards(seed, pal, seam=4):
    """Planks across, each run a little different, a dark line under it."""
    px, rnd = blank(), random.Random(seed)
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[0 if y % seam == seam - 1 or x == (5 * (y // seam) + 3) % 16 else 3 if y % seam == 0 and rnd.random() < .5 else rnd.choice((1, 2, 2))]
    return px


OAK = [(96, 74, 40), (142, 112, 64), (162, 130, 78), (184, 150, 94)]
DARK = [(38, 24, 12), (58, 38, 20), (70, 47, 25), (86, 60, 34)]
PALE = [(150, 134, 92), (184, 168, 118), (198, 182, 132), (212, 198, 150)]
STEEL = [(38, 40, 46), (56, 59, 66), (70, 73, 81), (98, 102, 112)]


def put(px, rows, x0, y0, pal):
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c != ".":
                px[y0 + y][x0 + x] = pal[c]
    return px


def framed(px, dark, light):
    for k in range(16):
        px[0][k], px[k][0] = light, light
        px[15][k], px[k][15] = dark, dark
    return px


def composter(top):
    px, rnd = blank(), random.Random(401)
    pal = [(74, 46, 20), (108, 70, 32), (130, 86, 42), (156, 108, 58)]
    for y in range(16):
        for x in range(16):
            slat = x % 4
            px[y][x] = pal[0 if slat == 3 else 3 if slat == 0 else rnd.choice((1, 2))]
    if not top:
        for x in range(16):
            px[2][x], px[3][x], px[12][x], px[13][x] = pal[3], pal[1], pal[3], pal[1]
            px[4][x] = px[14][x] = pal[0]
    return px


def compost(ready):
    px, rnd = blank(), random.Random(402)
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((62, 44, 24), (78, 56, 30), (92, 68, 36), (58, 82, 30), (74, 100, 38)))
            if ready and rnd.random() < .2:
                px[y][x] = rnd.choice(((236, 236, 224), (206, 206, 196)))
    return px


def lectern():
    px = boards(403, OAK, 5)
    page = {"p": (238, 230, 206), "s": (206, 194, 162), "t": (120, 106, 84), "l": (120, 62, 34)}
    return put(px, ["llllllllllll", "lppppsspppll", "lpttpssttppl", "lppppsspppll", "lptttssttppl", "lppppsspppll", "llllllllllll"], 2, 5, page)


def smithing(top):
    px = boards(404, DARK) if not top else blank()
    if top:
        rnd = random.Random(405)
        for y in range(16):
            for x in range(16):
                px[y][x] = STEEL[rnd.choice((1, 2, 2))]
        framed(px, STEEL[0], STEEL[3])
        put(px, ["hhhh....", "hhhhw...", "....www.", "......ww"], 3, 3, {"h": (150, 154, 164), "w": (140, 104, 58)})
        put(px, ["....aa", "aaaaaa", ".aaa..", ".aaa.."], 7, 9, {"a": STEEL[0]})
        return px
    for x in range(16):
        for y in range(4):
            px[y][x] = STEEL[3 if y == 0 else 0 if y == 3 else 2]
    return put(px, ["nn......", "nn..ssss", "...ss..s", "........"], 4, 6, {"n": (150, 154, 164), "s": (112, 116, 126)})


def mapping(top):
    px = boards(406, DARK)
    if top:
        put(px, ["pppppppppp", "pgggpbbbbp", "pggggpbbbp", "pgggppbbgp", "pbgpppbggp", "pbbbprrpgp", "pbbppprpgp", "pppppppppp"], 3, 4,
            {"p": (226, 214, 176), "g": (126, 160, 84), "b": (96, 140, 186), "r": (196, 60, 48)})
        return framed(px, DARK[0], DARK[3])
    for x in range(16):
        px[0][x], px[1][x] = OAK[3], OAK[2]
    return put(px, ["pppppp", "pbbggp", "pbbggp", "pprrpp", "pppppp"], 5, 5, {"p": (226, 214, 176), "g": (126, 160, 84), "b": (96, 140, 186), "r": (196, 60, 48)})


def fletching(top):
    px = boards(407, PALE)
    if top:
        framed(px, PALE[0], PALE[3])
        return put(px, ["ww......", ".ws.....", "..s.....", "...s....", "....s...", ".....sk.", "......kk"], 4, 4, {"w": (240, 240, 244), "s": (120, 88, 46), "k": (92, 92, 98)})
    put(px, ["..k..", ".kkk.", "..s..", "..s..", "..s..", ".wsw.", ".wsw."], 3, 5, {"k": (92, 92, 98), "s": (120, 88, 46), "w": (232, 232, 238)})
    return put(px, ["rrrrr", "rwwwr", "rwrwr", "rwwwr", "rrrrr"], 9, 6, {"r": (188, 48, 44), "w": (240, 236, 228)})


def smoker(which):
    """0 its top, 1 its front, 2 the front with a fire in it."""
    rnd = random.Random(408)
    px = blank()
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((92, 88, 84), (106, 102, 97), (120, 116, 110)))
    if which == 0:
        framed(px, (58, 54, 50), (138, 132, 124))
        for y in range(5, 11):
            for x in range(4, 12):
                px[y][x] = (40, 36, 34) if (x + y) % 3 else (88, 80, 74)
        return px
    for y in range(16):
        for x in range(16):
            if y < 5 or x in (0, 1, 14, 15):
                px[y][x] = DARK[0 if y in (0, 4) or x in (1, 14) else 2 if (x + y) % 3 else 3]
    for y in range(8, 14):
        for x in range(4, 12):
            px[y][x] = (24, 20, 18) if y > 8 else (60, 56, 52)
    if which == 2:
        put(px, ["...o....", ".o.oo.o.", "ooyoyoyo", "oyyyyyyo", "yywyywyy"], 4, 9, {"o": (232, 116, 32), "y": (252, 190, 70), "w": (255, 244, 190)})
    return px


def cutter(top):
    rnd = random.Random(409)
    px = blank()
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((118, 116, 116), (130, 128, 128), (140, 138, 138)))
    if top:
        for x in range(1, 15):
            px[7][x], px[8][x] = (44, 42, 44), (30, 28, 30)
        return framed(px, (84, 82, 82), (164, 162, 160))
    for x in range(16):
        px[7][x], px[15][x] = (166, 164, 162), (80, 78, 78)
        px[10][x] = (92, 72, 44)
        px[11][x] = (122, 96, 58)
    return px


def saw():
    px = blank()
    for y in range(9, 16):
        for x in range(1, 15):
            d = ((x - 7.5) ** 2 + (y - 16) ** 2) ** .5
            if d < 7.2:
                px[y][x] = (230, 232, 238) if d > 6 and (x + y) % 2 else (196, 200, 208) if d > 5 else (164, 168, 178) if d > 2 else (112, 116, 126)
    # it stands on the block's top, nine up: move it there
    return [[px[y + 9][x] if y < 7 else None for x in range(16)] for y in range(16)]


def terracotta():
    px, rnd = blank(), random.Random(410)
    for y in range(16):
        for x in range(16):
            px[y][x] = (156, 84, 58) if y == 11 else rnd.choice(((118, 60, 42), (128, 66, 46), (138, 74, 52)))
            if y > 11 and x in (5, 10):
                px[y][x] = (98, 48, 34)
    for y in range(6, 10):
        for x in range(6, 10):
            px[y][x] = (70, 50, 34)
    return px


def hang():
    px, rnd = blank(), random.Random(411)
    for y in range(16):
        for x in range(16):
            edge = x in (0, 15) or y in (0, 15)
            px[y][x] = PALE[3 if edge and (x == 0 or y == 0) else 1] if edge else rnd.choice(((132, 88, 56), (144, 98, 62), (152, 106, 70)))
    return px


def picture(which, w, h):
    """Seven pictures of our own: moonrise, a lantern; far hills, two boats; a tower; the red mountain, a wood in autumn."""
    wide, high, rnd = 16 * w, 16 * h, random.Random(420 + which)
    px = [[None] * wide for _ in range(high)]
    def mix(a, b, t):
        return tuple(int(a[k] + (b[k] - a[k]) * t) for k in range(3))
    for y in range(high):
        for x in range(wide):
            t, r = y / high, rnd.random() * .12
            if which == 0:
                c = mix((22, 26, 64), (92, 70, 130), t + r)
                if (x - 10) ** 2 + (y - 5) ** 2 < 8:
                    c = (248, 240, 200)
                if y > 11 + (x // 3) % 2:
                    c = mix((16, 40, 36), (30, 66, 48), r * 8)
            elif which == 1:
                d = ((x - 7.5) ** 2 + (y - 8) ** 2) ** .5
                c = mix((250, 208, 104), (58, 30, 26), min(1, d / 8 + r))
                if 5 < x < 10 and 5 < y < 12:
                    c = (255, 246, 190) if 6 < x < 9 and 6 < y < 11 else (84, 60, 40)
                if x in (7, 8) and y < 5:
                    c = (60, 44, 34)
            elif which == 2:
                c = mix((130, 186, 230), (236, 226, 190), t * 1.6 + r)
                for k, (at, col) in enumerate(((7, (124, 158, 176)), (10, (92, 140, 104)), (12, (62, 108, 60)))):
                    if y > at + 2.2 * math.sin(x / (5 - k) + k * 2):
                        c = mix(col, (255, 255, 255), r)
            elif which == 3:
                c = mix((238, 170, 110), (250, 220, 160), t * 2 + r) if y < 8 else mix((60, 110, 150), (36, 74, 112), (t - .5) * 2 + r)
                for bx in (8, 22):
                    if bx - 4 <= x <= bx + 4 and y in (9, 10) and abs(x - bx) < 5 - (y - 9):
                        c = (96, 54, 30)
                    if 3 <= y <= 8 and 0 <= x - bx <= (y - 2) * .8:
                        c = (244, 238, 222)
                    if x == bx - 1 and 2 <= y <= 8:
                        c = (70, 44, 28)
            elif which == 4:
                c = mix((94, 150, 206), (214, 226, 226), t * 1.2 + r)
                if y > 25:
                    c = mix((70, 116, 54), (92, 140, 66), r * 8)
                if 5 <= x <= 10 and 9 <= y <= 27:
                    c = mix((146, 142, 138), (108, 104, 104), (x - 5) / 6 + r)
                if 4 <= x <= 11 and 7 <= y <= 9:
                    c = (120, 116, 114) if x % 2 or y > 7 else c
                if x in (7, 8) and y in (13, 14, 18, 19):
                    c = (244, 206, 96)
                if x in (7, 8) and 24 <= y <= 27:
                    c = (70, 46, 28)
            elif which == 5:
                c = mix((246, 214, 160), (252, 238, 206), t + r)
                top = 6 + abs(x - 17) * (1.05 if x < 17 else .85)
                if y > top:
                    c = mix((192, 74, 48), (96, 34, 40), (y - top) / 26 + r) if x < 17 + (y - 6) * .2 else mix((126, 44, 44), (70, 26, 36), (y - top) / 26 + r)
                    if y < 11 + (x % 3):
                        c = (250, 244, 236)
                if y > 26 + math.sin(x / 3):
                    c = mix((46, 66, 44), (70, 92, 56), r * 8)
            else:
                c = mix((232, 206, 150), (240, 228, 190), t + r)
                for k, tx in enumerate((4, 13, 21, 28)):
                    if abs(x - tx - math.sin(y / 5 + k)) < 1.4:
                        c = (232, 226, 214) if (y * 3 + k) % 7 else (60, 48, 42)
                    if ((x - tx) / 5.4) ** 2 + ((y - 7 - k % 2 * 3) / 6) ** 2 < 1 - r * 3:
                        c = ((226, 120, 34), (204, 72, 36), (240, 172, 48))[(k + (x + y) // 3) % 3]
                if y > 26:
                    c = ((196, 112, 40), (168, 84, 34), (120, 98, 44))[rnd.randrange(3)]
            if x == 0 or y == 0 or x == wide - 1 or y == high - 1:
                c = (92, 62, 34) if x == 0 or y == 0 else (62, 40, 22)
            px[y][x] = tuple(max(0, min(255, v)) for v in c)
    return [[[px[16 * j + y][16 * i + x] for x in range(16)] for y in range(16)] for j in range(h) for i in range(w)]


def clad(kind):
    """Plates of what armour is of: leather, copper, iron, umbrite, gold, emberite; and wings."""
    pal = (((74, 42, 24), (118, 70, 42), (136, 84, 52), (166, 108, 70)), ((116, 54, 32), (178, 96, 66), (200, 112, 78), (232, 150, 112)),
           ((104, 108, 116), (170, 174, 182), (192, 196, 204), (232, 234, 238)), ((56, 38, 74), (104, 74, 132), (124, 90, 154), (166, 128, 196)),
           ((150, 100, 20), (222, 170, 50), (240, 194, 72), (255, 230, 136)), ((30, 24, 28), (58, 48, 52), (72, 60, 64), (106, 90, 92)),
           ((70, 70, 92), (120, 120, 148), (142, 142, 170), (180, 180, 204)))[kind]
    px, rnd = blank(), random.Random(440 + kind)
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[3 if x % 8 == 0 or y % 8 == 0 else 0 if x % 8 == 7 or y % 8 == 7 else rnd.choice((1, 2, 2))]
    return px


def fire_log(lit):
    px, rnd = blank(), random.Random(450)
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((44, 32, 24), (58, 42, 30), (34, 26, 22)))
            if lit and rnd.random() < .34:
                px[y][x] = rnd.choice(((250, 160, 50), (236, 104, 30), (255, 214, 110)))
    return px


def fire():
    px = blank()
    rows = ["................", "................", "................", ".......r........", "......rr..r.....", "...r..ro.rr.....", "...rr.roorr..r..", "..rorrroorr.rr..",
            "..rooroyyorrro..", "..royooyyooroo..", ".rroyyyyyyoyor..", ".royyywwyyyyor..", ".royywwwwyyyor..", "..oyywwwwwyyo...", "..royywwwyyor...", "...rooyyyoor...."]
    return put(px, rows, 0, 0, {"r": (218, 78, 24), "o": (246, 138, 38), "y": (255, 202, 84), "w": (255, 244, 188)})


def bed_dyed(px, colour):
    """The blue-green bed in another colour: what is that in it is the other, as light as it was."""
    out = blank()
    for y in range(16):
        for x in range(16):
            c = px[y][x]
            if c and c[2] > 1.5 * c[0]:
                k = (c[0] + c[1] + c[2]) / 300
                c = tuple(max(0, min(255, int(v * k))) for v in colour)
            out[y][x] = c
    return out


BED_DYES = ((214, 218, 218), (172, 42, 36), (232, 188, 44), (52, 66, 164), (36, 36, 42))


def stalk(bloom):
    px, rnd = blank(), random.Random(460 + bloom)
    pal = [(78, 54, 80), (102, 72, 104), (122, 88, 122), (148, 112, 146)] if not bloom else [(120, 92, 120), (156, 128, 156), (184, 158, 182), (222, 204, 218)]
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[rnd.choice((0, 1, 1, 2, 2, 3))]
    if bloom:
        for y in range(16):
            for x in range(16):
                if abs(x - 7.5) < 2 or abs(y - 7.5) < 2:
                    px[y][x] = pal[3 if (x + y) % 3 else 2]
    return px


def void_rod():
    px = blank()
    for y in range(16):
        for x in range(16):
            px[y][x] = (255, 252, 244) if (x + y) % 5 else (244, 226, 240)
        if y > 13:
            px[y] = [(170, 150, 170)] * 16
    return px


BOX_DYES = ((146, 104, 146), (160, 44, 40), (236, 190, 48), (54, 62, 158), (88, 112, 34), (34, 34, 40))


def lurker_box(colour, top):
    px, rnd = blank(), random.Random(470)
    def lit(k):
        return tuple(max(0, min(255, int(v * k + (8 if k > 1 else 0)))) for v in colour)
    for y in range(16):
        for x in range(16):
            px[y][x] = lit(rnd.choice((.92, 1, 1.05)))
    framed(px, lit(.66), lit(1.28))
    if top:
        for k in range(4, 12):
            px[4][k] = px[k][4] = lit(.7)
            px[11][k] = px[k][11] = lit(1.25)
    else:
        for x in range(1, 15):
            px[7][x], px[8][x] = lit(.55), lit(1.24)
        for x in (3, 4, 11, 12):
            px[6][x], px[9][x] = lit(.6), lit(.6)
    return px


def sensor(which):
    """0 its side, 1 its top, 2 the same as it hears; 3 and 4 the feelers on it."""
    px, rnd = blank(), random.Random(480)
    if which > 2:
        c = ((36, 150, 158), (20, 96, 108)) if which == 3 else ((178, 255, 250), (64, 220, 222))
        for x0, lean in ((2, -1), (6, 1), (9, -1), (13, 1)):
            for k in range(7):
                x = x0 + (lean if k > 3 else 0)
                px[7 - k + 0][x] = c[k < 4]
        # they stand on it, eight up
        return [[px[y][x] for x in range(16)] for y in range(16)]
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((10, 28, 36), (14, 38, 46), (8, 22, 30)))
            if rnd.random() < .1:
                px[y][x] = (28, 122, 130)
    if which:
        framed(px, (92, 100, 96), (196, 200, 180))
        for x, y in ((4, 4), (11, 4), (4, 11), (11, 11), (7, 7), (8, 8)):
            px[y][x] = (170, 255, 248) if which == 2 else (40, 160, 166)
    return px


NEW = {"COMPOSTER": composter(False), "COMPOSTER_TOP": composter(True), "COMPOST": compost(False), "COMPOST_READY": compost(True), "LECTERN": lectern(),
       "SMITHING_TOP": smithing(True), "SMITHING": smithing(False), "MAPPING_TOP": mapping(True), "MAPPING": mapping(False), "FLETCHING_TOP": fletching(True), "FLETCHING": fletching(False),
       "SMOKER_TOP": smoker(0), "SMOKER": smoker(1), "SMOKER_LIT": smoker(2), "CUTTER_TOP": cutter(True), "CUTTER": cutter(False), "SAW": saw(), "POT": terracotta(), "HANG": hang()}
for which, (w, h) in enumerate(((1, 1), (1, 1), (2, 1), (2, 1), (1, 2), (2, 2), (2, 2))):
    for cell in picture(which, w, h):
        NEW[f"PAINT_{sum(k.startswith('PAINT_') for k in NEW)}"] = cell
NEW.update({f"CLAD_{k}": clad(k) for k in range(7)})
NEW.update({"FIRE_LOG": fire_log(False), "FIRE_LOG_LIT": fire_log(True), "FIRE": fire()})
for k, dye in enumerate(BED_DYES):
    for part, of in (("HEAD", "BED_HEAD"), ("FOOT", "BED_FOOT"), ("SIDE_HEAD", "BED_SIDE_HEAD"), ("SIDE", "BED_SIDE")):
        NEW[f"BED_{k}_{part}"] = bed_dyed(SPRITES[of], dye)
NEW.update({"STALK": stalk(0), "BLOOM": stalk(1), "VOID_ROD": void_rod()})
for k, dye in enumerate(BOX_DYES):
    NEW[f"BOX_{k}"], NEW[f"BOX_{k}_SIDE"] = lurker_box(dye, True), lurker_box(dye, False)
NEW.update({"SENSOR": sensor(0), "SENSOR_TOP": sensor(1), "SENSOR_TOP_ON": sensor(2), "FEELER": sensor(3), "FEELER_ON": sensor(4)})
SPRITES.update(NEW)


# ---- 3.1: what is hidden, and what guards it ----
def grain(pal, seed, rough=.12):
    """Loose ground: mostly the two middle tones, specks of the others."""
    rnd = random.Random(seed)
    return [[pal[rnd.choice((1, 2))] if rnd.random() > rough * 2 else pal[rnd.choice((0, 3))] for _ in range(16)] for _ in range(16)]


def dark_skull(face):
    """Half as big as a block: what shows of the picture is its middle, 4 to 12, the lower eight rows."""
    px = grain(((36, 36, 39), (48, 48, 52), (58, 58, 63), (74, 74, 80)), 810)
    if face:
        for x in range(4, 12):
            px[8][x] = (84, 84, 91)
        for y in (11, 12):
            for x in (5, 6, 9, 10):
                px[y][x] = (8, 8, 10)
        px[12][5] = px[12][10] = (92, 96, 104)
        px[13][7] = px[13][8] = (14, 14, 16)
        for x in range(5, 11):
            px[14][x] = (12, 12, 14) if x % 2 else (74, 74, 80)
    return px


def beacon_core():
    px, rnd = blank(), random.Random(811)
    for y in range(16):
        for x in range(16):
            d = max(abs(x - 7.5), abs(y - 7.5))
            px[y][x] = (236, 255, 252) if d < 2 else (150, 240, 232) if d < 3.6 else (84, 206, 204) if d < 5 else (42, 150, 158)
            if d >= 2 and rnd.random() < .16:
                px[y][x] = tuple(min(255, v + 26) for v in px[y][x])
    return px


def loose(gravel, step):
    """Something lies in it: a ring of softer ground, and the more of it is brushed off the more of the thing shows."""
    pal = ((92, 88, 86), (122, 117, 114), (140, 135, 131), (162, 157, 152)) if gravel else ((196, 180, 128), (214, 199, 147), (222, 208, 158), (234, 222, 176))
    px = grain(pal, 812 + gravel)
    dark = tuple(int(v * .78) for v in pal[1])
    for y in range(16):
        for x in range(16):
            r = math.hypot(x - 7.5, (y - 7.5) * 1.1)
            if 4.4 + step * .5 < r < 5.6 + step * .5 and (x * 5 + y * 3) % 4:
                px[y][x] = dark
            elif r < 2 + step * 1.1:
                px[y][x] = tuple(int(v * (.9 - .07 * step)) for v in px[y][x])
    if step:                                          # a bit of fired clay comes out
        for y in range(8 - step, 8 + step):
            for x in range(8 - step, 7 + step):
                px[y][x] = (168, 88, 62) if (x + y) % 3 else (194, 112, 80)
    return px


CLAY = ((116, 60, 42), (142, 76, 54), (156, 86, 62), (176, 102, 74))
# a picture for each sherd, eight by eight dots (items.h: I_SHERD)
SHERD = {
    "fox": """
.X....X.
.XX..XX.
.XXXXXX.
XX.XX.XX
.XXXXXX.
..XXXX..
...XX...
........""",
    "sun": """
...X....
.X.X..X.
..XXXX..
XXX..XX.
..X..XXX
..XXXX..
.X..X.X.
....X...""",
    "wave": """
........
..XXX...
.X..XX..
.X....X.
.....XX.
.XX.XX.X
X..XX.XX
........""",
    "blade": """
......XX
.....XXX
....XXX.
.X.XXX..
.XXXX...
..XX....
.X.XX...
X.......""",
    "skull": """
.XXXXXX.
XXXXXXXX
X..XX..X
X..XX..X
XXX..XXX
.XXXXXX.
.X.XX.X.
........""",
    "wheat": """
...X....
..X.X...
...X....
.X.X.X..
..XXX...
.X.X.X..
..XXX...
...X....""",
    "eye": """
........
..XXXX..
.X....X.
X..XX..X
X..XX..X
.X....X.
..XXXX..
........""",
    "peak": """
........
...X....
..XXX...
..X.X.X.
.XX..XXX
.X....X.
XX....XX
XXXXXXXX""",
}


def vase(which):
    """A fired pot's side (None: plain, "top": its top), a band round it, and one of those pictures."""
    px = grain(CLAY, 820, .08)
    for x in range(16):
        px[15][x], px[4][x] = CLAY[0], CLAY[0]
        px[3][x] = CLAY[3]
    for y in range(3, 16):
        px[y][1], px[y][14] = CLAY[3], CLAY[0]
    if which == "top":
        for y in range(16):
            for x in range(16):
                r = max(abs(x - 7.5), abs(y - 7.5))
                px[y][x] = (40, 22, 16) if r < 3 else CLAY[3] if r < 4 else px[y][x] if y not in (3, 4, 15) else CLAY[2]
    elif which:
        for y, row in enumerate(SHERD[which].strip().split("\n")):
            for x, c in enumerate(row):
                if c == "X":
                    px[6 + y][4 + x] = (66, 30, 22)
    return px


OLD_COPPER = ((58, 104, 92), (78, 140, 122), (98, 166, 146), (132, 196, 174))


def trial(which, lit):
    """The bars of a trial's cage, or its top; lit: 0 asleep, 1 at work, 2 at rest."""
    px = grain(((70, 72, 67), (84, 87, 80), (96, 99, 91), (112, 115, 106)), 830)
    glow = ((36, 60, 64), (255, 178, 74), (60, 84, 90))[lit]
    for k in range(16):
        for d in (0, 15):
            px[d][k] = px[k][d] = OLD_COPPER[1 if (k // 2) % 2 else 2]
    for k in range(1, 15):
        px[1][k], px[k][1], px[14][k], px[k][14] = OLD_COPPER[3], OLD_COPPER[3], OLD_COPPER[0], OLD_COPPER[0]
    if which == "side":
        for y in range(3, 13):
            for x in range(3, 13):
                px[y][x] = OLD_COPPER[2 if x % 3 == 0 else 0] if x % 3 == 0 or y in (3, 12) else (14, 20, 22)
        for x, y in ((5, 7), (10, 7), (5, 8), (10, 8), (7, 10), (8, 10)):
            px[y][x] = glow
    else:
        for y in range(4, 12):
            for x in range(4, 12):
                r = abs(x - 7.5) + abs(y - 7.5)
                px[y][x] = glow if r < 2.5 else tuple(int(v * .6) for v in glow) if r < 4.5 else (20, 28, 30)
    return px


def vault(state):
    """A strong door of old copper with a keyhole; 1: open, 2: what was in it is yours; "top"."""
    px = grain(((70, 72, 67), (84, 87, 80), (96, 99, 91), (112, 115, 106)), 831)
    for k in range(16):
        for d in (0, 15):
            px[d][k] = px[k][d] = OLD_COPPER[2 if (k // 3) % 2 else 1]
    if state == "top":
        for k in range(3, 13):
            px[3][k] = px[k][3] = OLD_COPPER[3]
            px[12][k] = px[k][12] = OLD_COPPER[0]
        return px
    for y in range(3, 13):
        for x in range(3, 13):
            edge = x in (3, 12) or y in (3, 12)
            px[y][x] = OLD_COPPER[3 if y == 3 or x == 3 else 0] if edge else (46, 52, 54) if state != 1 else (255, 214, 120) if (x + y) % 3 else (255, 240, 190)
    if state != 1:
        c = (255, 170, 66) if not state else (74, 84, 86)
        for x, y in ((7, 6), (8, 6), (7, 7), (8, 7), (7, 8), (8, 8), (7, 9), (8, 9), (6, 6), (9, 6)):
            px[y][x] = c
    return px


NEW = {"SKULL": dark_skull(False), "SKULL_FACE": dark_skull(True), "BEACON": beacon_core()}
NEW.update({f"LOOSE_{4 * g + s}": loose(g, s) for g in (0, 1) for s in range(4)})
NEW.update({"VASE": vase(None)})
NEW.update({f"VASE_{n.upper()}": vase(n) for n in SHERD})
NEW.update({"VASE_TOP": vase("top"), "TRIAL": trial("side", 0), "TRIAL_ON": trial("side", 1), "TRIAL_TOP": trial("top", 0), "TRIAL_TOP_ON": trial("top", 1), "TRIAL_TOP_REST": trial("top", 2),
            "VAULT": vault(0), "VAULT_OPEN": vault(1), "VAULT_DONE": vault(2), "VAULT_TOP": vault("top")})
SPRITES.update(NEW)


# ---- 3.2: creatures' places, and what grows in the Ember's newer lands ----
GREY_BARK = ((84, 78, 74), (104, 97, 92), (122, 114, 108), (142, 133, 126))
RESIN = ((150, 62, 10), (206, 96, 20), (244, 138, 40), (255, 190, 96))


def gnarl_heart(side, awake):
    """A knot in grey wood with resin running round it; awake, the knot is an open eye that glows."""
    rnd, px = random.Random(901), blank()
    if side:
        for x in range(16):
            at = rnd.randrange(4)
            for y in range(16):
                if rnd.random() < .3:
                    at = rnd.randrange(4)
                px[y][x] = GREY_BARK[at]
    else:
        for y in range(16):
            for x in range(16):
                d = int(max(abs(x - 7.5), abs(y - 7.5)))
                px[y][x] = GREY_BARK[0] if d == 7 else ((178, 166, 152), (156, 144, 131))[(d + (rnd.random() < .12)) % 2]
    for y in range(16):
        for x in range(16):
            d = math.hypot(x - 7.5, (y - 7.5) * (.8 if side else 1))
            if d < 5.6 and rnd.random() < .9 - max(0, d - 4) * .4:
                px[y][x] = RESIN[(1 if d > 4.4 else 2) if awake else (0 if d > 4.4 else 1)]
            if d < 3.4:
                px[y][x] = ((RESIN[3] if d < 1.8 else RESIN[2]) if awake else ((38, 28, 24) if d < 2.2 else (70, 44, 26)))
    for x in range(6, 10):
        if side and awake:
            px[7][x] = px[8][x] = (255, 236, 176) if 6 < x < 9 else RESIN[3]
    return px


def hive_side(kind, face, full=False):
    """A beekeeper's box of planks ("box"), or a nest of paper ("nest"); its front has the way in, full honey runs out of it."""
    rnd = random.Random(910 + (kind == "nest") * 7)
    px = blank()
    if kind == "box":
        pal = ((112, 84, 46), (162, 128, 76), (184, 148, 92), (204, 168, 108))
        for y in range(16):
            for x in range(16):
                px[y][x] = pal[0] if (y in (0, 15) or x in (0, 15)) else pal[1] if y % 5 == 0 else pal[2 + (rnd.random() < .3)]
        if face == "end":
            for k in range(3, 13):
                px[3][k] = px[12][k] = px[k][3] = px[k][12] = pal[1]
        rows = (6, 7, 8) if face == "front" else ()
        for y in rows:
            for x in range(3, 13):
                px[y][x] = (52, 34, 18) if y != 8 else (88, 60, 32)
    else:
        pal = ((138, 94, 26), (192, 138, 46), (220, 168, 68), (240, 196, 102))
        for y in range(16):
            at = (y // 2 + (1 if y % 4 == 3 else 0)) % 3
            for x in range(16):
                px[y][x] = pal[0] if y % 4 == 3 and rnd.random() < .7 else pal[1 + (at + (rnd.random() < .3)) % 3]
        if face == "top":
            for y in range(16):
                for x in range(16):
                    px[y][x] = pal[1 + int(max(abs(x - 7.5), abs(y - 7.5)) + (rnd.random() < .2)) % 3]
        if face == "bottom":
            for y in range(16):
                for x in range(16):
                    px[y][x] = pal[0] if (x + 2 * (y % 2)) % 4 == 0 else pal[2]
        if face == "front":
            for y in range(6, 11):
                for x in range(5, 11):
                    if (x in (5, 10)) + (y in (6, 10)) < 2:
                        px[y][x] = (60, 36, 10) if (x in (5, 10)) + (y in (6, 10)) == 0 else pal[0]
    if full:
        top = 8 if kind == "box" else 9
        for x, long in zip(range(3, 13), (3, 5, 2, 6, 7, 3, 5, 2, 4, 1)):
            for y in range(top, min(16, top + long)):
                px[y][x] = (255, 214, 92) if y == top else (246, 166, 28) if x % 3 else (255, 190, 54)
    return px


def clutch(crack):
    """The shell of a shellback's egg: pale with green spots; cracked a little, a lot."""
    rnd = random.Random(920)
    px = [[(226, 224, 198) if rnd.random() < .7 else (208, 206, 178) for _ in range(16)] for _ in range(16)]
    for _ in range(13):
        x, y, c = rnd.randrange(16), rnd.randrange(16), ((118, 156, 102), (150, 180, 128))[rnd.randrange(2)]
        for dx, dy in ((0, 0), (1, 0), (0, 1)):
            px[(y + dy) % 16][(x + dx) % 16] = c
    for k in range(3 * crack):
        x, y = rnd.randrange(16), rnd.randrange(3)
        while y < 16:
            px[y][x] = (92, 84, 66)
            x, y = (x + rnd.choice((-1, 0, 1))) % 16, y + rnd.choice((1, 1, 0))
            if rnd.random() < .08:
                break
    return px


EMBER_PLANT = {"ember": ((84, 10, 14), (134, 18, 24), (176, 34, 36), (222, 78, 62)), "blue": ((8, 76, 82), (16, 110, 112), (26, 148, 140), (88, 204, 182))}


def ember_roots(hue):
    px, pal, rnd = blank(), EMBER_PLANT[hue], random.Random(930 + len(hue))
    for x0, high in ((1, 5), (3, 9), (5, 12), (7, 8), (8, 14), (10, 10), (12, 12), (14, 6)):
        x = x0
        for k in range(high):
            px[15 - k][min(15, max(0, x))] = pal[min(3, k * 4 // high)]
            if k > 3 and rnd.random() < .28:
                x += -1 if x0 < 8 else 1
    return px


def ember_fungus(hue):
    px, pal = blank(), EMBER_PLANT[hue]
    stem, spot = ((150, 110, 84), (118, 82, 62)), (255, 176, 60)
    for y in range(9, 16):
        px[y][7], px[y][8] = stem[0], stem[1]
    for y, (a, b) in {3: (6, 10), 4: (4, 12), 5: (3, 13), 6: (2, 14), 7: (2, 14), 8: (3, 6), 9: (4, 5)}.items():
        for x in range(a, b):
            px[y][x] = pal[3 if y < 5 and x < 8 else 1 if y > 6 or x > 11 else 2]
    for x in range(10, 13):
        px[8][x] = pal[0]
    px[9][11] = pal[0]
    for x, y in ((5, 5), (9, 4), (11, 6), (7, 6), (4, 8)):
        px[y][x] = spot
    return px


def ember_sprouts():
    px, pal, rnd = blank(), EMBER_PLANT["blue"], random.Random(941)
    for x in range(16):
        high = rnd.randrange(1, 6)
        for k in range(high):
            px[15 - k][min(15, x + (k > 2))] = pal[min(3, 1 + k * 3 // (high + 1))]
    return px


NEW = {"HEART_SIDE": gnarl_heart(True, False), "HEART_SIDE_ON": gnarl_heart(True, True), "HEART_TOP": gnarl_heart(False, False), "HEART_TOP_ON": gnarl_heart(False, True),
       "HIVE_FRONT": hive_side("box", "front"), "HIVE_FRONT_FULL": hive_side("box", "front", True), "HIVE_SIDE": hive_side("box", "side"), "HIVE_END": hive_side("box", "end"),
       "NEST_FRONT": hive_side("nest", "front"), "NEST_FRONT_FULL": hive_side("nest", "front", True), "NEST_SIDE": hive_side("nest", "side"), "NEST_TOP": hive_side("nest", "top"),
       "NEST_BOTTOM": hive_side("nest", "bottom"),
       "CLUTCH_0": clutch(0), "CLUTCH_1": clutch(1), "CLUTCH_2": clutch(2),
       "BLUE_ROOTS": ember_roots("blue"), "BLUE_FUNGUS": ember_fungus("blue"), "EMBER_ROOTS": ember_roots("ember"), "EMBER_FUNGUS": ember_fungus("ember"), "SPROUTS": ember_sprouts()}
SPRITES.update(NEW)


def rgb565(c):
    return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3)


def main():
    head = ["/* Generated by art/make_sprites.py: don't edit by hand.", " * The pictures of the blocks that aren't cubes (shapes.h). */",
            "#pragma once", "#include <stdint.h>", "", "enum {"]
    head += [f"    SPR_{n}," for n in SPRITES] + ["    SPRITES", "};", "",
             "#define SPRITE_KEY 0xF81F              /* a see-through dot */",
             "extern const char *const SPRITE_NAMES[SPRITES];",
             "extern uint16_t SPRITE_PIXELS[SPRITES][256];", ""]
    (ROOT / "src" / "sprites.h").write_text("\n".join(head), encoding="utf-8", newline="\n")
    out = ["/* Generated by art/make_sprites.py: don't edit by hand. */", "#include \"sprites.h\"", "",
           "uint16_t SPRITE_PIXELS[SPRITES][256] = {"]
    sheet = Image.new("RGB", (16 * len(SPRITES), 16), (60, 66, 90))
    for n, (name, px) in enumerate(SPRITES.items()):
        rows = [", ".join(f"0x{KEY if c is None else rgb565(c):04X}" for c in r) for r in px]
        out.append(f"    /* {name} */\n    {{\n        " + ",\n        ".join(rows) + "\n    },")
        for y in range(16):
            for x in range(16):
                if px[y][x]:
                    sheet.putpixel((n * 16 + x, y), px[y][x])
    out += ["};", "", "const char *const SPRITE_NAMES[SPRITES] = {"] + [f'    "{n}",' for n in SPRITES] + ["};", ""]
    (ROOT / "src" / "sprites.c").write_text("\n".join(out), encoding="utf-8", newline="\n")
    sheet.resize((sheet.width * 6, 96), Image.NEAREST).save(ROOT / "art" / "sprites-6x.png")
    print(f"wrote src/sprites.c and .h ({len(SPRITES)}) and art/sprites-6x.png")


if __name__ == "__main__":
    main()
