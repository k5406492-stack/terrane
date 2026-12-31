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
