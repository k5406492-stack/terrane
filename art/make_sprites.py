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
    greens = [(14, 92, 10), (26, 118, 16), (44, 142, 22), (84, 168, 40)]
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


SAPLING = {   # its leaves (dark to light), its stem, and its clumps of leaves: where, and how big
    "BROAD": ([(38, 78, 22), (58, 106, 34), (80, 134, 48), (112, 164, 72)], (112, 84, 48), [(7.5, 3, 2.7), (3.5, 5.5, 2.6), (11.5, 5, 2.7), (5, 9.5, 2.2), (11, 10, 2.2)]),
    "PINE": ([(28, 42, 26), (40, 56, 34), (52, 72, 42), (70, 92, 56)], (74, 54, 32), [(7.5, 1.5, 1.6), (7.5, 4, 2.6), (5, 6.5, 2.1), (10, 6.5, 2.1), (7.5, 8.5, 3), (4, 11, 2.4), (11, 11, 2.4)]),
    "PALE": ([(86, 120, 50), (112, 146, 68), (134, 168, 86), (166, 196, 116)], (206, 204, 192), [(7.5, 2.5, 2.5), (5, 5.5, 2.5), (10, 5.5, 2.5), (4.5, 9, 2.4), (10.5, 9, 2.4), (7.5, 7, 2.2)]),
    "SAVANNA": ([(84, 82, 16), (110, 108, 22), (132, 130, 32), (158, 156, 52)], (112, 90, 62), [(4, 3, 2.5), (11, 3, 2.5), (7.5, 4.5, 2.6), (3.5, 7.5, 2.2), (11.5, 7.5, 2.2), (7.5, 9, 2.5)]),
    "BLOSSOM": ([(176, 92, 134), (222, 138, 178), (244, 180, 208), (255, 216, 234)], (66, 38, 46), [(4, 3.5, 3), (11, 3, 3.1), (7.5, 5, 2.6), (2.5, 7.5, 2.2), (13, 7.5, 2.3), (6, 8.5, 1.8)]),
    "DARK": ([(36, 62, 16), (54, 84, 24), (72, 104, 36), (96, 132, 52)], (74, 52, 28), [(4, 3, 2.9), (11, 3, 2.9), (7.5, 5, 3), (3, 7.5, 2.4), (12.5, 7.5, 2.4)]),
    "RAIN": ([(28, 58, 8), (42, 78, 14), (58, 98, 24), (82, 126, 38)], (88, 66, 32), [(7.5, 2, 2.2), (5.5, 4.5, 2.2), (9.5, 5, 2.2), (5.5, 8, 2.3), (10, 8.5, 2.3), (6, 11.5, 2), (10, 12, 1.9)]),
}


def sapling(kind):
    """A young tree: a stem that forks, and leaves in clumps at the ends of its twigs."""
    leaf, stem, clumps = SAPLING[kind]
    px, rnd = blank(), random.Random(kind)
    dark = tuple(int(c * .72) for c in stem)
    for y in range(3, 16):
        px[y][7] = stem
        if y > 9:
            px[y][8] = dark
    for cx, cy, r in clumps:                       # a twig to each clump, then the leaves
        x, y = 7.0, min(14.0, cy + abs(cx - 7) * .8 + 1)
        while abs(x - cx) > .6:
            px[int(y)][int(x)] = dark
            x, y = x + (1 if cx > x else -1), max(cy, y - .8)
    for cx, cy, r in clumps:
        for y in range(max(0, int(cy - r)), min(15, int(cy + r) + 1)):
            for x in range(max(0, int(cx - r)), min(16, int(cx + r) + 1)):
                d = math.hypot(x - cx, (y - cy) * 1.1)
                if d <= r and (d < r - 1 or rnd.random() < .72):
                    light = (1 if y > cy else 2) + (x + y < cx + cy - 1) + rnd.choice((-1, -1, 0, 0, 1))
                    px[y][x] = leaf[min(3, max(0, light))]
    return px


def flower(petal, heart, seed):
    """A small round flower on a thin stem, two leaves low down."""
    px, rnd = blank(), random.Random(seed)
    for y in range(9, 16):
        px[y][8 if y in (11, 12) else 7] = (48, 104, 30) if y % 3 else (70, 132, 42)
    for x, y in ((5, 13), (6, 14), (9, 13), (10, 12), (9, 14)):
        px[y][x] = (66, 126, 40)
    for y, r in enumerate([".pp.", "phhp", "pphp", ".pp."] if seed == 1 else [".ppp", "phhp", "pphp", "ppp."]):
        for x, c in enumerate(r):
            if c != ".":
                px[6 + y][6 + x] = heart if c == "h" else petal[(y > 1) ^ (rnd.random() < .2)]
    return px


def tuft(dry):
    """Grass: many thin blades of every height; dry, a bush of bare twigs."""
    px, rnd = blank(), random.Random(79 + dry)
    pal = [(74, 52, 24), (108, 78, 38), (136, 102, 56)] if dry else [(54, 74, 32), (76, 100, 45), (102, 130, 62)]
    if dry:                                         # twigs: from where, which way, how long
        for x, y, dx, n, c in ((7, 15, 0, 6, 0), (8, 15, 0, 4, 1), (7, 12, -1, 5, 0), (7, 11, 1, 6, 1), (8, 13, 1, 5, 0), (3, 8, 0, 4, 1), (4, 10, -1, 3, 2),
                               (7, 10, 0, 7, 1), (7, 7, -1, 4, 2), (11, 10, 1, 3, 2), (12, 7, 0, 4, 2), (10, 9, 0, 5, 1), (6, 14, -1, 4, 1), (4, 11, 0, 4, 1)):
            for k in range(n):
                if 0 <= x < 16:
                    px[y - k][x] = pal[min(2, c + (k * 2 > n))]
                x += dx
        return px
    for n in range(17):
        x, h, lean = 1 + n * 13 / 16, rnd.randrange(4, 15), rnd.choice((-.22, -.1, 0, .1, .22))
        for k in range(h):
            if 0 <= int(x) < 16 and (k > 1 or n % 2):
                px[15 - k][int(x)] = pal[min(2, k * 3 // h)]
            x += lean * (1.5 if k > h // 2 else .5)
    return px


def toadstool(cap):
    """Low and broad: a cap of two or three rows on a short stem."""
    px = blank()
    for y in range(12, 16):
        px[y][7], px[y][8] = (214, 200, 184), (176, 160, 146)
    for y, (a, b) in enumerate([(6, 10), (5, 11), (4, 12), (4, 12)]):
        for x in range(a, b):
            px[9 + y][x] = cap[0 if y < 2 and x < 8 else 2 if y == 3 else 1]
    if cap[0][0] > 200:                            # the red one has pale warts
        for x, y in ((6, 10), (9, 9), (10, 11)):
            px[y][x] = (240, 224, 214)
    for x in (6, 9):
        px[12][x] = tuple(int(c * .8) for c in cap[2])
    return px


def swirl():
    """The rift's face: deep violet turning slowly about its middle, brighter along the bands."""
    px = blank()
    pal = [(62, 4, 148), (78, 8, 176), (98, 20, 204), (132, 54, 232)]
    for y in range(16):
        for x in range(16):
            dx, dy = x - 7.5, y - 7.5
            d, t = math.hypot(dx, dy), math.atan2(dy, dx)
            v = math.sin(d * 1.25 - t * 2) + .5 * math.sin(x * math.pi / 4 + 1) * math.sin(y * math.pi / 4)
            px[y][x] = pal[3 if v > 1.1 else 2 if v > .45 else 1 if v > -.5 else 0]
    return px


def spark_torch(on):
    """A stick with a square red head, a little wider than itself."""
    px = blank()
    for y in range(8, 16):
        px[y][7], px[y][8] = WOOD[2 if y % 3 else 1], WOOD[1 if y % 4 else 0]
    edge, mid, hot = ((196, 20, 12), (244, 48, 30), (255, 172, 150)) if on else ((60, 14, 10), (92, 26, 20), (120, 40, 32))
    for y in range(5, 9):
        for x in range(6, 10):
            if on or x in (7, 8):
                px[y][x] = hot if (x, y) in ((7, 6), (8, 6), (7, 7)) else mid if x in (7, 8) else edge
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
    """Fronds that spread from one foot, each with small leaves along both sides."""
    px = blank()
    pal = [(44, 62, 26), (62, 84, 36), (82, 106, 48), (104, 130, 62)]
    for dx, dy, n in ((0, -1, 14), (-.55, -.85, 12), (.55, -.85, 12), (-.9, -.5, 8), (.9, -.5, 8)):
        x, y = 7.5, 15.0
        for k in range(n):
            xi, yi = int(x), int(y)
            if 0 <= xi < 16 and 0 <= yi < 16:
                px[yi][xi] = pal[0 if k < 3 else 1]
                wide = 0 if k < 3 else min(3, 1 + (n - k) // 4)
                if k % 2:
                    for q in range(1, wide + 1):
                        for s in (-1, 1):
                            a, b = (xi + s * q, yi - q // 2) if abs(dx) < .7 else (xi + (q // 2) * (1 if dx > 0 else -1), yi + s * q)
                            if 0 <= a < 16 and 0 <= b < 16:
                                px[b][a] = pal[3 if q == wide and s < 0 else 2]
            x, y = x + dx, y + dy + (k * .035 if dx else 0)
    return px


def tall_grass(top):
    """One plant two cells high: thin blades that part and lean, with sky between them."""
    px, rnd = blank(), random.Random(123)
    pal = [(58, 76, 34), (74, 96, 43), (92, 116, 54), (110, 138, 66)]
    for n in range(13):
        x = 1 + n * 14 / 12
        high, lean = rnd.randrange(20, 31) if n % 3 else rnd.randrange(9, 17), rnd.choice((-.16, -.08, .05, .1, .18))
        for k in range(high):
            y = 31 - k - (0 if top else 16)
            if 0 <= y < 16 and 0 <= int(x) < 16:
                px[y][int(x)] = pal[min(3, k * 4 // high)]
                if k == high - 4 and 0 < x < 15:
                    px[y][int(x) + (1 if lean > 0 else -1)] = pal[3]
            x += lean * (1.6 if k > high * .6 else .6)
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
    """A hanging cord with broad leaves in pairs."""
    px, rnd = blank(), random.Random(41)
    pal = [(54, 66, 24), (78, 92, 32), (102, 116, 42), (128, 142, 58)]
    for x0, sway in ((4, 0), (10, 2)):
        for y in range(16):
            x = x0 + ((y + sway) // 4) % 2
            px[y][x] = (92, 72, 40) if y % 3 else (70, 54, 30)
            if (y + sway) % 5 == 1:
                for s in (-1, 1):
                    for i, r in enumerate(((0, 1), (-1, 0, 1, 2), (0, 1, 2), (1,))):
                        for j in r:
                            q, t = x + s * (i + 1), (y + j) % 16
                            if 0 <= q < 16 and rnd.random() < .93:
                                px[t][q] = pal[3 if j == r[0] and s < 0 else 2 if j == r[0] else 1 if j < 2 else 0]
    if lit:
        for x, y in ((2, 4), (10, 9), (6, 12)):
            for j, r in enumerate((".ab.", "abbc", "abcc", ".cc.")):
                for i, c in enumerate(r):
                    if c != ".":
                        px[(y + j) % 16][x + i] = {"a": (255, 226, 128), "b": (244, 164, 48), "c": (196, 104, 24)}[c]
    return px


def cobweb():
    """Eight threads from the middle, and rings of thread that sag between them."""
    px = blank()
    a, b = (240, 243, 245), (212, 216, 220)
    for y in range(16):
        for x in range(16):
            dx, dy = x - 7.5, y - 7.5
            d, t = math.hypot(dx, dy), math.atan2(dy, dx) + .2
            part = (t / (math.pi / 4)) % 1
            sag = .9 * math.sin(part * math.pi)
            if min(part, 1 - part) * d * math.pi / 4 < .48 and d < 9.5:
                px[y][x] = a
            elif any(abs(d + sag - r) < .48 for r in (2.9, 5.4, 7.9)):
                px[y][x] = b if (x + y) % 3 else a
    return px


def rail():
    """Two thin rails on four sleepers that stick out past them."""
    px = blank()
    wood = [(84, 62, 34), (112, 85, 50), (132, 102, 62)]
    for y in (1, 5, 9, 13):
        for x in range(1, 15):
            px[y][x], px[y + 1][x] = wood[2 if (x * 3 + y) % 4 else 1], wood[0 if (x + y) % 3 else 1]
    for y in range(16):
        for x in (3, 12):
            px[y][x] = (168, 166, 162) if y % 4 in (1, 2) else (146, 144, 140)
            px[y][x + (1 if x == 3 else -1)] = (98, 95, 92) if y % 4 not in (1, 2) else px[y][x + (1 if x == 3 else -1)]
    return px


def rail_bend():
    """The rail round a corner: from the left edge to the top one."""
    px = blank()
    wood = [(84, 62, 34), (112, 85, 50), (132, 102, 62)]
    for y in range(16):
        for x in range(16):
            r, a = math.hypot(x + .5, y + .5), math.degrees(math.atan2(y + .5, x + .5))
            off = min((a - t for t in (11, 34, 56, 79)), key=abs) * r * math.pi / 180
            if abs(off) < 1 and 1.5 < r < 14.8:
                px[y][x] = wood[2 if (x * 3 + y) % 4 else 1] if off < 0 else wood[0]
            for at in (3, 12):
                if at <= r < at + 1:
                    px[y][x] = (168, 166, 162) if (x + y) % 3 else (146, 144, 140)
                elif abs(off) >= 1 and (at + 1 <= r < at + 1.8 if at == 3 else at - .8 <= r < at):
                    px[y][x] = (98, 95, 92)
    return px


def power_rail(on):
    """Rails of gold, sleepers between them, and a red strip down the middle that glows while a spark runs in it."""
    px = blank()
    wood = [(84, 62, 34), (112, 85, 50), (132, 102, 62)]
    for y in (1, 5, 9, 13):
        for x in range(1, 15):
            px[y][x], px[y + 1][x] = wood[2 if (x * 3 + y) % 4 else 1], wood[0]
    strip = ((255, 84, 52), (214, 26, 14)) if on else ((96, 20, 14), (66, 12, 9))
    for y in range(16):
        for x, c in ((2, (252, 220, 96)), (3, (214, 156, 44)), (12, (252, 220, 96)), (13, (214, 156, 44))):
            px[y][x] = c if (y + x) % 5 else tuple(int(v * .88) for v in c)
        for x in ((7, 8) if y % 4 in (1, 2) else (6, 7, 8, 9) if y % 4 == 3 else ()):
            px[y][x] = strip[0 if (x + y) % 2 else 1]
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
    """Thin patches with gaps, pale where they are thickest."""
    px, rnd = blank(), random.Random(57)
    pal = [(86, 104, 96), (106, 126, 116), (126, 148, 134), (154, 176, 156)]
    for x0, y0, r in ((3, 3, 3), (10, 3, 3), (6, 9, 3), (13, 11, 3), (2, 13, 2), (9, 14, 2)):
        for y in range(16):
            for x in range(16):
                d = abs(x - x0) + abs(y - y0) + rnd.random() * 2
                if d < r + 1 and rnd.random() < .6:
                    px[y][x] = pal[3 if d < 1.2 else 2 if d < r - .6 else rnd.choice([0, 1])]
    return px


def roots():
    """A fringe of fine roots, thick above and a few long ones below."""
    px, rnd = blank(), random.Random(58)
    pal = [(128, 86, 66), (158, 110, 88), (184, 136, 112), (206, 160, 136)]
    for x in range(16):
        high = rnd.choice((4, 5, 6, 7, 9, 11, 13)) if x % 2 else rnd.choice((2, 3, 4, 6))
        q = x
        for y in range(high):
            if rnd.random() < .9:
                px[y][q] = pal[rnd.choice((1, 2, 3)) if y < high - 2 else 0]
            if y > 2 and rnd.random() < .25:
                q = max(0, min(15, q + rnd.choice((-1, 1))))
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
    """The gate's frame from the side: pale stone under a green lip, and a dark slot let into it."""
    import make_art
    stone = make_art.TEX["pale_stone"]
    px = [[stone[y][x] for x in range(16)] for y in range(16)]
    for x in range(16):                      # (its top 13 rows from the bottom show)
        px[3][x] = [(74, 132, 108), (98, 158, 130), (52, 104, 88)][(x * 7 // 3) % 3]
        px[4][x] = [(38, 84, 74), (54, 104, 88)][(x // 2) % 2]
        if 2 <= x < 14:
            px[6][x] = (74, 118, 98)
            px[7][x] = px[8][x] = (20, 38, 36) if 2 < x < 13 else (52, 88, 76)
            px[9][x] = (196, 200, 148)
    return px


def frame_eye():
    """The eye in it: green round a slit, in a dark rim."""
    px = blank()
    for y in range(16):
        for x in range(16):
            d = math.hypot(x - 7.5, y - 7.5)
            px[y][x] = (10, 26, 24) if abs(x - 7.5) < 1 and d < 3.4 else (158, 200, 116) if d < 2.6 else (72, 132, 98) if d < 4.2 else (34, 82, 70) if d < 5.8 else (18, 46, 44)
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
    """The dragon's egg: nearly black, a breath of violet in it."""
    px, rng = blank(), random.Random(27)
    for y in range(16):
        for x in range(16):
            px[y][x] = rng.choice([(12, 8, 14), (16, 10, 18), (9, 6, 10), (20, 13, 24)])
    for _ in range(11):
        px[rng.randrange(16)][rng.randrange(16)] = (38, 20, 50)
    return px


SPRITES.update({"FRAME_TOP": frame_top(), "FRAME_SIDE": frame_side(), "FRAME_EYE": frame_eye(), "GATE": gate(), "EGG": egg()})


def wart(stage):
    """Ember wart: round dark knobs on short stalks, bigger with each stage."""
    px, rng = blank(), random.Random(80 + stage)
    red = [(72, 10, 14), (106, 14, 18), (138, 22, 24), (176, 44, 40)]
    for cx, high, r in (((3, 3, 1.5), (11, 4, 1.5), (7, 2, 1.1)), ((2, 5, 1.9), (6, 7, 2), (10, 4, 1.8), (13, 8, 2)), ((3, 6, 2.5), (6, 11, 2.7), (11, 12, 2.6), (13, 6, 2.5), (9, 5, 2.2)))[stage]:
        for y in range(15 - high, 16):
            px[y][cx] = (88, 24, 22) if y % 2 else (64, 14, 16)
        cy = 15 - high
        for y in range(max(0, int(cy - r)), min(16, int(cy + r) + 1)):
            for x in range(max(0, int(cx - r)), min(16, int(cx + r) + 1)):
                d = math.hypot(x - cx, y - cy)
                if d <= r + .2:
                    px[y][x] = red[3 if x < cx and y < cy else 0 if d > r - .7 and y > cy else rng.choice((1, 1, 2))]
    return px


def brewer(bottles):
    """The stand: a glowing rod in the middle, stone at its foot, arms that droop on both sides, and bottles on them."""
    px = blank()
    for y in range(1, 14):
        px[y][7], px[y][8] = ((255, 236, 130), (232, 150, 40)) if y % 4 else ((244, 196, 84), (206, 118, 28))
    for k, y in enumerate((3, 2, 2, 3, 4)):
        for x in (6 - k, 9 + k):
            for j in range(2 + (k > 2) * 3):
                px[y + j][x] = ((122, 118, 112), (94, 90, 86), (74, 71, 68))[min(2, j)]
    for y in (13, 14, 15):
        for x in range(5 if y > 13 else 6, 11 if y > 13 else 10):
            px[y][x] = (118, 116, 114) if y == 13 or x < 7 else (88, 86, 85)
    if bottles:
        glass, light, red, dark = (136, 160, 176), (236, 244, 250), (206, 44, 48), (142, 24, 34)
        for x0 in (0, 11):
            for y, row in enumerate((".gg.", ".gg.", "gwrg", "grrrg", "grrdg", "grddg", ".ggg.")):
                for k, c in enumerate(row):
                    if c != "." and 0 <= x0 + k < 16:
                        px[7 + y][x0 + k] = {"g": glass, "w": light, "r": red, "d": dark}[c]
    return px


SPRITES.update({**{f"WART_{k}": wart(k) for k in range(3)}, "BREWER": brewer(0), "BREWER_FULL": brewer(1)})


def trapdoor():
    """A frame of boards, a cross in it, and four square openings."""
    px, rnd = blank(), random.Random(300)
    pal = [(92, 70, 38), (118, 92, 52), (138, 108, 62), (160, 128, 78)]
    for y in range(16):
        for x in range(16):
            if (3 <= x < 7 or 9 <= x < 13) and (3 <= y < 7 or 9 <= y < 13):
                continue
            rim = (x in (2, 8) and 2 < y < 14) or (y in (2, 8) and 2 < x < 14)
            px[y][x] = pal[0 if x == 15 or y == 15 or rim else 3 if x == 0 or y == 0 else rnd.choice((1, 2, 2))]
    for x in (2, 12):
        for k in (0, 1):
            px[0][x + k], px[1][x + k] = (138, 138, 140), (88, 88, 90)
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
    """Feathery leaves in a row, taller each time; ripe: the roots push up out of the soil."""
    px, rnd = blank(), random.Random(310 + kind * 8 + stage)
    pal = [(20, 76, 20), (36, 102, 30), (56, 130, 42), (92, 164, 62)] if kind == 0 else [(48, 88, 28), (70, 112, 38), (94, 138, 52), (128, 168, 74)]
    if kind == 0:
        tall = (3, 5, 8, 11)[stage]
        for n in range(5):
            x0, h = 1 + n * 13 // 4, tall - rnd.randrange(0, 2 + stage)
            for k in range(h):
                y = 15 - k
                px[y][min(15, x0)] = pal[0 if k < 2 else 1]
                wide = 0 if k == h - 1 else 1 if k < 2 or stage < 2 else 2
                for d in range(1, wide + 1):
                    for s in (-1, 1):
                        if 0 <= x0 + s * d < 16 and (k + d) % 2 == 0 and rnd.random() < .85:
                            px[y][x0 + s * d] = pal[3 if k > h - 3 else 2]
    else:                                          # two bushy plants, leaves in threes
        tall = (3, 6, 9, 12)[stage]
        for x0 in ((8,) if stage < 2 else (4, 10)):
            h = tall - rnd.randrange(0, 1 + stage)
            for k in range(h):
                px[15 - k][x0 + (k // 4) % 2] = pal[0]
            for k in range(1, h + 1, 3):
                for s in (-1, 1):
                    for i, j in ((1, 0), (2, 0), (2, -1), (1, -1), (3, 0))[:3 + stage // 2 + (k < h - 2)]:
                        x, y = x0 + s * i + (k // 4) % 2, 15 - k + j
                        if 0 <= x < 16 and 0 <= y < 16:
                            px[y][x] = pal[3 if j and s < 0 else 2 if s < 0 else 1]
            px[max(0, 15 - h)][x0 + (h // 4) % 2] = pal[3]
    if stage == 3:
        root = [(178, 84, 12), (232, 124, 24), (255, 160, 60)] if kind == 0 else [(150, 112, 48), (196, 154, 78), (222, 186, 110)]
        for x0 in (1, 6, 9, 13):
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
    """The observer: a stone face with two eyes over a mouth, and a back with a red point, dull or lit."""
    px = stony(330, ((70, 69, 70), (104, 103, 104), (124, 122, 122), (164, 162, 161)))
    if which == 0:
        for y in range(16):
            for x in range(16):
                if y < 3 or y > 12:
                    px[y][x] = (152, 150, 149) if y in (0, 13) else (92, 90, 90) if y in (2, 15) else px[y][x]
        put(px, ["kkkkkkkkkkkk", "kwwwkkkkwwwk", "kwdwkkkkwdwk", "kkkkkkkkkkkk"], 2, 4, {"k": (46, 45, 47), "w": (206, 204, 202), "d": (22, 21, 24)})
        put(px, ["llllllll", "dddddddd", "ldldldld"], 4, 9, {"l": (178, 176, 174), "d": (34, 33, 36)})
        return px
    for y in range(1, 15):
        for x in range(1, 15):
            px[y][x] = (48, 47, 48) if y % 4 == 3 else (70, 68, 68) if (x + y) % 5 else (80, 78, 78)
    hot = ((255, 176, 150), (246, 40, 20), (150, 18, 10)) if which == 2 else ((128, 34, 24), (88, 18, 14), (52, 12, 10))
    for y in range(5, 11):
        for x in range(5, 11):
            edge = x in (5, 10) or y in (5, 10)
            px[y][x] = (112, 110, 109) if edge and (x == 5 or y == 5) else (34, 33, 34) if edge else hot[0 if x < 8 and y < 8 else 1 if x < 9 or y < 9 else 2]
    return px


def spout(drops):
    """A dispenser's stone face, its round mouth wide open; a dropper's mouth is a flat smile."""
    px = stony(331, ((78, 78, 79), (112, 112, 113), (130, 130, 130), (160, 160, 160)))
    for y in range(2, 14):
        for x in range(2, 14):
            px[y][x] = (150, 150, 150) if x == 2 or y == 2 else (94, 94, 95) if x == 13 or y == 13 else px[y][x]
    for x in (4, 5, 10, 11):                       # two eyes
        px[5][x], px[4][x] = (26, 26, 28), (88, 88, 90)
    if drops:
        put(px, ["k......k", "kkkkkkkk", ".kkkkkk.", "..llll.."], 4, 8, {"k": (24, 24, 26), "l": (182, 182, 182)})
    else:
        put(px, [".llll.", "lkkkkl", "kkkkkk", "kkkkkk", ".kkkk."], 5, 7, {"k": (22, 22, 24), "l": (176, 176, 176)})
    return px


def seaweed(kind):
    """0 short seagrass, 1 and 2 the tall one and its top, 3 kelp, 4 the tip of it."""
    px, rnd = blank(), random.Random(340 + kind)
    if kind < 3:
        pal = [(26, 84, 8), (42, 112, 8), (60, 138, 14), (92, 168, 34)]
        for n in range(5):
            x, top = 1 + n * 3, 0 if kind == 1 else (6, 3, 8, 2, 5)[n] + (kind == 0) * 2
            for y in range(15, top - 1, -1):
                bend = ((y + n) // 5) % 2
                px[y][x + bend] = pal[3 if y < top + 2 and kind != 1 else 2 if (y + n) % 3 else 1]
                if y > top:
                    px[y][x + bend + 1] = pal[0 if y % 3 else 1]
    else:
        pal = [(52, 96, 26), (74, 122, 36), (96, 148, 50), (128, 178, 72)]
        first = 6 if kind == 4 else 0
        for y in range(first, 16):
            px[y][7], px[y][8] = pal[1], pal[0]
        for n, y0 in enumerate(range(first, 16, 5)):
            for s in (-1, 1):
                y = y0 + (2 if s > 0 else 0)
                for k in range(6):
                    for j in range(3 if 1 <= k < 4 else 2 if k < 5 else 1):
                        x, t = (8 if s > 0 else 7) + s * (k + 1), y - (k + 1) // 2 + j + 1
                        if 0 <= x < 16 and 0 <= t < 16:
                            px[t][x] = pal[3 if j == 0 else 2 if j == 1 else 0]
    return px


def coral_fan(kind):
    """Five corals, each its own way: a clump of pipes, a brainy bush, a head of bubbles, a branching fire, and horns."""
    px, rnd = blank(), random.Random(350 + kind)
    pal = (((30, 52, 158), (46, 84, 212), (88, 128, 240)), ((158, 50, 112), (212, 90, 160), (242, 144, 200)), ((116, 16, 118), (160, 26, 160), (198, 62, 198)),
           ((126, 22, 36), (176, 38, 52), (218, 78, 84)), ((162, 142, 38), (212, 190, 62), (240, 224, 112)))[kind]
    if kind == 0:
        for x0, top, w in ((1, 8, 3), (4, 4, 4), (8, 6, 3), (11, 2, 3), (13, 9, 3)):
            for y in range(top, 16):
                for x in range(x0, min(16, x0 + w)):
                    px[y][x] = pal[2 if x == x0 or y == top else 0 if x == x0 + w - 1 or (y == top + 1 and w > 3) else 1]
        return px
    if kind == 2:
        for cx, cy, r in ((4, 8, 3.2), (11, 7, 3.4), (7, 4, 3), (8, 11, 3.6), (3, 13, 2.5), (13, 12, 2.6)):
            for y in range(16):
                for x in range(16):
                    d = math.hypot(x - cx, y - cy)
                    if d < r:
                        px[y][x] = pal[2 if d < r - 1 and x < cx and y < cy else 0 if d > r - 1 and x + y > cx + cy else 1]
        return px
    def branch(x, y, dx, n, deep):
        for k in range(n):
            if 0 <= int(x) < 16 and 0 <= int(y) < 16:
                px[int(y)][int(x)] = pal[2 if k > n - 3 else 1]
                if int(x) < 15 and k < n - 1:
                    px[int(y)][int(x) + 1] = px[int(y)][int(x) + 1] or pal[0]
            if deep and k in ((2, 4, 6) if kind == 1 else (3, 6)):
                branch(x, y, dx + (.8 if k % 4 else -.8), n - k - 1, deep - 1)
            x, y = x + dx + (rnd.choice((-.4, 0, .4)) if kind == 1 else 0), y - (.8 if kind == 1 else 1)
    for x, dx, n in ((7, 0, 13), (6, -.5, 11), (8, .5, 11)):
        branch(x, 15, dx, n, 2 if kind in (1, 3) else 1)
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
PALE = [(150, 134, 92), (184, 168, 118), (198, 182, 132), (212, 198, 150)]


def composter(top):
    """Slats side by side between two level bands; its top is the rim round a hollow."""
    px, rnd = blank(), random.Random(401)
    pal = [(84, 50, 24), (122, 76, 38), (146, 94, 50), (172, 114, 64)]
    for y in range(16):
        for x in range(16):
            slat = x % 4
            px[y][x] = pal[0 if slat == 3 else 3 if slat == 0 else rnd.choice((1, 2))]
            if top:
                px[y][x] = pal[0 if x == 15 or y == 15 else 3 if x == 0 or y == 0 else rnd.choice((2, 2, 1, 3))]
    if not top:
        for x in range(16):
            for y in (1, 8):
                px[y][x], px[y + 1][x], px[y + 2][x] = pal[3], pal[2 if x % 5 else 1], pal[0]
    return px


def compost(ready):
    px, rnd = blank(), random.Random(402)
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((74, 50, 18), (88, 60, 22), (100, 70, 28), (82, 64, 22), (96, 80, 30)))
            if ready and rnd.random() < .13:
                px[y][x] = (232, 226, 206)
                if x:
                    px[y][x - 1] = (186, 178, 156)
    return px


def lectern():
    """The slope a book lies on, open at two pages."""
    px = boards(403, OAK, 5)
    page = {"p": (236, 228, 206), "s": (206, 194, 166), "t": (150, 138, 118), "l": (112, 58, 32)}
    return put(px, ["llllllllllll", "lppppsspppll", "lpttpssttppl", "lppppsspppll", "lptttssttppl", "lppppsspppll", "lpttpsstpppl", "llllllllllll"], 2, 4, page)


def smithing(top):
    """A table with a plate of dark iron on it, and dark red wood below with a smith's tools hung on it."""
    if top:
        px, rnd = blank(), random.Random(405)
        for y in range(16):
            for x in range(16):
                px[y][x] = ((50, 51, 62), (58, 59, 71), (64, 65, 78), (72, 74, 88))[rnd.choice((0, 1, 1, 2, 2, 3))]
        framed(px, (38, 38, 47), (86, 88, 102))
        for k in range(3, 13):
            px[3][k] = px[k][3] = (48, 49, 60)
            px[12][k] = px[k][12] = (78, 80, 94)
        return px
    px = boards(404, [(38, 18, 18), (62, 30, 30), (74, 37, 35), (90, 48, 44)])
    for x in range(16):
        for y in range(4):
            px[y][x] = ((92, 94, 108), (64, 65, 78), (56, 57, 69), (34, 34, 42))[y]
    put(px, ["sss..t.t", "sss..t.t", ".w...ttt", ".w....t.", ".w....t.", ".w....t."], 4, 6, {"s": (158, 160, 168), "t": (118, 120, 130), "w": (136, 100, 56)})
    for y in range(4, 16):
        px[y][0], px[y][15] = (88, 46, 42), (36, 17, 17)
    return px


def mapping(top):
    """A table spread with maps, ink and a compass; below, its dark boards."""
    px = boards(406, [(44, 27, 12), (64, 41, 19), (74, 48, 23), (88, 59, 30)])
    sheet = {"p": (232, 222, 190), "q": (204, 190, 152), "g": (112, 146, 66), "b": (70, 110, 196), "r": (186, 44, 36), "k": (40, 34, 30), "w": (246, 242, 230), "o": (124, 88, 48)}
    if top:
        framed(px, (40, 24, 10), (104, 72, 38))
        return put(px, ["ppppp..qqqqq", "pbbgp..qpppq", "pbggp..qprpq", "pgggp..qpppq", "ppppp..qqqqq", "............", "..kk..ppppp.", ".kwrk.pggbp.", ".krwk.pgbbp.", "..kk..pbbbp.", "......ppppp."], 2, 2, sheet)
    for x in range(16):
        px[0][x], px[1][x], px[2][x] = (116, 82, 46), (96, 66, 35), (42, 25, 11)
    for y in range(3, 16):
        for x in (0, 7, 8, 15):
            px[y][x] = (90, 60, 30) if x in (0, 8) else (46, 28, 13)
    for x in (5, 10):
        px[9][x] = (150, 148, 144)
    return px


def fletching(top):
    """A pale table with an arrow's parts laid out on it, and on its front a target's ring and arrows."""
    px = boards(407, PALE)
    parts = {"w": (244, 244, 246), "s": (122, 92, 50), "k": (84, 84, 90), "f": (214, 214, 220), "d": (132, 112, 74), "r": (186, 52, 46)}
    if top:
        framed(px, PALE[0], PALE[3])
        return put(px, [".........kk.", ".........sk.", "........s...", "..d....s....", ".d.d..s.....", ".d..ds......", ".d..sd......", "..ds..d.....", "ffs..d......", "wf.dd...ww..", ".w.....wfw..", ".......ww..."], 2, 2, parts)
    for x in range(16):
        px[0][x], px[1][x], px[2][x] = PALE[3], PALE[2], (118, 98, 60)
    put(px, ["..k", ".ks", "..s", "..s", "..s", ".ws", ".wf", "..w"], 1, 5, parts)
    put(px, ["..rrr.", ".rwwwr", "rwrrwr", "rwrrwr", ".rwwwr", "..rrr."], 8, 6, parts)
    for y in range(3, 16):
        px[y][0], px[y][15] = (150, 126, 82), (104, 84, 50)
    return px


def smoker(which):
    """0 its top, 1 its front: a stone oven with a grate under a wooden lid; 2 the front with a fire in it."""
    px, rnd = blank(), random.Random(408)
    stone, wood = ((74, 72, 69), (96, 94, 90), (112, 109, 104), (140, 137, 130)), ((58, 40, 20), (86, 62, 34), (106, 78, 44), (128, 98, 58))
    for y in range(16):
        for x in range(16):
            px[y][x] = stone[rnd.choice((1, 1, 2, 2, 3))] if which == 0 or y > 5 else wood[3 if y == 0 else 0 if y == 5 else 1 + (x // 2 + y) % 2]
    framed(px, stone[0], stone[3])
    if which == 0:
        for y in range(3, 13):
            for x in range(3, 13):
                d = math.hypot(x - 7.5, y - 7.5)
                px[y][x] = (28, 26, 25) if d < 3.4 else (62, 59, 56) if d < 4.6 else px[y][x]
        return px
    put(px, [".kkkkkkkk.", "kkkkkkkkkk", "kkkkkkkkkk"], 3, 2, {"k": (36, 30, 26)})
    for x in range(4, 12, 2):
        px[3][x] = (150, 120, 84)
    for y in range(8, 14):
        for x in range(3, 13):
            px[y][x] = (26, 23, 21) if y > 8 else (58, 55, 52)
    for x in range(3, 13):
        px[11][x] = (104, 101, 97) if x % 2 else (66, 64, 61)
    if which == 2:
        put(px, ["..o...oo..", ".oyo.oyyo.", "oyywoyywyo"], 3, 11, {"o": (226, 112, 26), "y": (250, 186, 62), "w": (255, 242, 180)})
        for x in range(4, 12):
            px[10][x] = (96, 44, 18)
    return px


def cutter(top):
    """A stonecutter's bed of stone with a slot along it; below, stone on a wooden frame."""
    px, rnd = blank(), random.Random(409)
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((112, 109, 103), (122, 118, 110), (130, 126, 117), (122, 118, 110)))
    if top:
        for x in range(1, 15):
            px[7][x], px[8][x] = (92, 89, 84), (76, 73, 69)
        for k in range(2, 14, 11):
            for y in range(3, 13):
                px[y][k] = (102, 99, 93)
        return framed(px, (92, 89, 84), (146, 142, 134))
    for x in range(16):
        px[7][x], px[8][x] = (146, 142, 134), (120, 116, 108)
        px[10][x], px[11][x], px[12][x] = (82, 79, 75), (116, 84, 48), (96, 68, 38)
    for y in range(11, 16):
        for x in range(16):
            px[y][x] = ((116, 84, 48), (100, 72, 40), (84, 58, 30))[(x // 3 + y) % 3] if y < 13 or x in (0, 1, 2, 13, 14, 15) else (62, 46, 30)
    return px


def saw():
    """Half a round blade with sharp teeth, pale steel."""
    px = blank()
    for y in range(9, 16):
        for x in range(1, 15):
            t = math.atan2(16 - y, x - 7.5)
            d = math.hypot(x - 7.5, y - 16)
            if d < 6.3 + .9 * (int(t * 14 / math.pi) % 2):
                px[y][x] = (244, 244, 244) if d > 5.4 else (226, 226, 226) if d > 3.4 else (206, 206, 207) if d > 1.8 else (150, 150, 152)
    # it stands on the block's top, nine up: move it there
    return [[px[y + 9][x] if y < 7 else None for x in range(16)] for y in range(16)]


def terracotta():
    """A pot's side: smooth fired clay, a lip round its top."""
    px, rnd = blank(), random.Random(410)
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((112, 58, 44), (122, 66, 50), (130, 72, 55)))
            if y in (6, 7):
                px[y][x] = (148, 86, 66) if y == 6 else (92, 46, 35)
    for y in range(6, 10):
        for x in range(6, 10):
            px[y][x] = (70, 50, 34) if y > 6 and (x in (7, 8)) else px[y][x]
    return px


def hang():
    """A frame to hang a thing in: birch round a square of leather."""
    px, rnd = blank(), random.Random(411)
    for y in range(16):
        for x in range(16):
            d = min(x, y, 15 - x, 15 - y)
            px[y][x] = PALE[3 if (x == 0 or y == 0) else 1] if d == 0 else (96, 50, 30) if d == 1 else rnd.choice(((118, 68, 42), (128, 75, 47), (136, 82, 52)))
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
           ((104, 108, 116), (170, 174, 182), (192, 196, 204), (232, 234, 238)), ((16, 92, 92), (44, 164, 158), (70, 210, 198), (168, 250, 238)),
           ((150, 100, 20), (222, 170, 50), (240, 194, 72), (255, 230, 136)), ((30, 24, 28), (58, 48, 52), (72, 60, 64), (106, 90, 92)),
           ((70, 70, 92), (120, 120, 148), (142, 142, 170), (180, 180, 204)))[kind]
    px, rnd = blank(), random.Random(440 + kind)
    for y in range(16):
        for x in range(16):
            px[y][x] = pal[3 if x % 8 == 0 or y % 8 == 0 else 0 if x % 8 == 7 or y % 8 == 7 else rnd.choice((1, 2, 2))]
    return px


def fire_log(lit):
    """A log half burnt: bark above, ash and coals below."""
    px, rnd = blank(), random.Random(450)
    for y in range(16):
        for x in range(16):
            if y < 4:
                px[y][x] = ((70, 54, 32), (92, 72, 44), (110, 88, 54), (84, 66, 40))[(x // 3 + y * 2) % 4]
            elif y < 8:
                px[y][x] = rnd.choice(((40, 32, 26), (54, 43, 33), (68, 54, 40)))
            else:
                px[y][x] = rnd.choice(((54, 58, 68), (70, 76, 88), (86, 92, 104), (46, 48, 56)))
            if lit and y > 2 and rnd.random() < (.5 if y > 7 else .3):
                px[y][x] = rnd.choice(((250, 170, 54), (228, 104, 24), (255, 218, 116), (190, 70, 16)))
    return px


def fire():
    """Tall flames from a broad foot: dark orange outside, pale yellow in the heart."""
    px = blank()
    rows = ["........o.......", ".......oo.......", ".......oyo......", "......oyyo..o...", "...o..oyyo..o...", "...oo.oyyyo.....", "...oyooyyyoo....", "....oyyywyyo.o..",
            "..o.oyywwyyo.oo.", "..oooyywwwyyoyo.", ".oyyyywwwwyyyyo.", ".oyywywwwwwyyyo.", ".oyywwwwwwwwyyo.", "..oywwwwwwwwyo..", "..oyywwwwwwyyo..", "...ooyywwyyoo..."]
    return put(px, rows, 0, 0, {"o": (220, 120, 26), "y": (242, 182, 60), "w": (255, 238, 164)})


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
    """A World's End plant: purple flesh in rounded swellings; its bloom, a pale flower of four petals on it."""
    import make_art
    pal = [(64, 36, 64), (88, 52, 88), (104, 64, 104), (132, 88, 132)]
    px = make_art.stones([pal[1], pal[1], pal[2], pal[3]], 462, 3, pal[0])
    if bloom:
        for y in range(16):
            for x in range(16):
                dx, dy = x - 7.5, y - 7.5
                d, t = math.hypot(dx, dy), math.atan2(dy, dx)
                edge = 5.6 + 1.5 * abs(math.cos(2 * t))
                if d < edge:
                    px[y][x] = (236, 226, 236) if d < 1.9 else (150, 110, 150) if d < 2.9 else (244, 236, 244) if d < edge - 1.2 else (206, 182, 206)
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
    if which > 2:                                  # (two broad feelers, each tapering to a point)
        c = ((28, 84, 98), (16, 62, 74), (8, 40, 50)) if which == 3 else ((92, 226, 224), (18, 158, 166), (6, 104, 116))
        for x0 in (1, 9):
            for y in range(8):
                wide = (1, 1, 1, 2, 2, 3, 3, 3)[y]
                for k in range(-wide, wide):
                    px[y][x0 + 3 + k] = c[0 if k == -wide or y == 0 else 2 if k == wide - 1 else 1]
        return px
    for y in range(16):
        for x in range(16):
            px[y][x] = rnd.choice(((7, 58, 74), (8, 66, 82), (10, 76, 92))) if which else rnd.choice(((8, 26, 34), (11, 34, 43), (6, 20, 27)))
    if which:
        framed(px, (5, 44, 58), (14, 88, 104))
        for x, y in ((3, 4), (10, 2), (5, 10), (12, 8), (8, 13), (2, 12), (13, 13), (7, 6)):
            px[y][x] = (150, 246, 236) if which == 2 else (34, 126, 138)
    else:
        for x in range(16):
            px[8][x] = (14, 92, 106) if x % 3 else (36, 134, 142)
            if x % 4 == 1:
                px[11][x] = px[12][x] = (22, 100, 112)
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
    px = [[((34, 35, 35), (40, 41, 41), (47, 48, 48))[((x * 5) // 7 + y // 2 * 2) % 3] for x in range(16)] for y in range(16)]
    if face:
        for x in range(4, 12):
            px[8][x] = (62, 63, 63)
        for x in (5, 6, 9, 10):
            px[11][x] = (10, 10, 11)
            px[12][x] = (22, 22, 23)
        px[13][7] = px[13][8] = (16, 16, 17)
        for x in range(5, 11):
            px[14][x] = (12, 12, 13)
            px[15][x] = (54, 55, 55) if x % 2 else (30, 30, 31)
    return px


def beacon_core():
    """Bright blue-green glass with a white heart."""
    px, rnd = blank(), random.Random(811)
    for y in range(16):
        for x in range(16):
            d = math.hypot(x - 7.5, y - 7.5)
            px[y][x] = (240, 255, 253) if d < 2.4 else (186, 250, 244) if d < 4 else (128, 236, 228) if d < 6 else (84, 214, 208)
            if d > 3 and rnd.random() < .12:
                px[y][x] = tuple(min(255, v + 22) for v in px[y][x])
            if x in (0, 15) or y in (0, 15):
                px[y][x] = (58, 180, 178)
    return px


def loose(gravel, step):
    """Something lies in it: softer ground with cracks round it, and the more of it is brushed off the deeper the hollow."""
    pal = ((92, 88, 86), (122, 117, 114), (140, 135, 131), (162, 157, 152)) if gravel else ((198, 183, 133), (214, 199, 147), (222, 208, 158), (234, 222, 176))
    px = grain(pal, 812 + gravel, .16)
    dark, deep = tuple(int(v * .84) for v in pal[1]), tuple(int(v * .7) for v in pal[1])
    rnd = random.Random(815 + gravel)
    for k in range(4 + step * 2):                     # cracks that run in to the middle
        a = k * 2.4 + .5
        for d in range(2, 5 + step + rnd.randrange(2)):
            x, y = int(7.5 + d * math.cos(a + d * .12)), int(7.5 + d * math.sin(a + d * .12))
            if 0 <= x < 16 and 0 <= y < 16:
                px[y][x] = dark if (d + k) % 3 else pal[3]
    for y in range(16):
        for x in range(16):
            r = math.hypot(x - 7.5, (y - 7.5) * 1.15) + rnd.random() * .8
            if r < 1.2 + step:
                px[y][x] = deep if r < .4 + step * .6 and step else dark
            elif r < 2 + step:
                px[y][x] = pal[3]
    return px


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
    """A fired pot's side (None: plain, "top": its top), smooth, and one of those pictures."""
    clay = ((112, 60, 48), (126, 69, 56), (133, 74, 60), (148, 86, 70))
    px = grain(clay, 820, .05)
    for x in range(16):
        px[15][x], px[3][x] = clay[0], clay[3]
    for y in range(3, 16):
        px[y][1], px[y][14] = clay[3], clay[0]
    if which == "top":
        for y in range(16):
            for x in range(16):
                r = max(abs(x - 7.5), abs(y - 7.5))
                px[y][x] = (62, 32, 26) if r < 2 else clay[0] if r < 3 else clay[3] if r in (3.5, 7.5) else px[y][x] if y not in (3, 15) else clay[2]
    elif which:
        for y, row in enumerate(SHERD[which].strip().split("\n")):
            for x, c in enumerate(row):
                if c == "X":
                    px[6 + y][4 + x] = (74, 36, 32)
    return px




def trial(which, lit):
    """The bars of a trial's cage, or its top; lit: 0 asleep, 1 at work, 2 at rest."""
    steel = ((26, 34, 46), (46, 60, 76), (66, 84, 102), (98, 122, 138))
    px = grain(steel[:1] + steel[:2] + steel[1:2], 830)
    flame_, dim = ((66, 90, 104), (40, 58, 72)) if lit != 1 else ((255, 158, 62), (206, 90, 28))
    if which == "side":
        for y in range(16):
            for x in range(16):
                bar = (x + y) % 5 == 0 or (x - y) % 5 == 0
                px[y][x] = steel[2 if (x + y) % 5 == 0 else 1] if bar else (12, 16, 24)
                if y < 3 or y > 12:
                    px[y][x] = steel[3 if y in (0, 13) else 2 if (x // 2) % 2 else 1]
        for k in range(16):
            px[k][0], px[k][15] = steel[3], steel[1]
        for x, y in ((1, 1), (14, 1), (1, 14), (14, 14)):
            px[y][x] = flame_
        return px
    for y in range(16):
        for x in range(16):
            r = max(abs(x - 7.5), abs(y - 7.5))
            px[y][x] = steel[3 if r == 7.5 else 1 if r == 6.5 else 2 if r == 5.5 else 1 if r == 4.5 else 2 if r == 3.5 else 0]
            if r < 3 and lit == 2:
                px[y][x] = (10, 14, 22)
            elif r < 2:
                px[y][x] = flame_ if r < 1 else dim
    for x, y in ((1, 1), (14, 1), (1, 14), (14, 14)):
        px[y][x] = flame_
        px[y][x + (1 if x < 8 else -1)] = dim
    return px


def vault(state):
    """A strong door of dark steel with a keyhole, coals under it; 1: open, 2: what was in it is yours; "top"."""
    steel = ((24, 32, 42), (44, 56, 68), (64, 80, 94), (100, 122, 134))
    px = grain((steel[0], steel[1], steel[1], steel[2]), 831, .1)
    for k in range(16):
        px[0][k], px[k][0], px[15][k], px[k][15] = steel[3], steel[3], steel[0], steel[0]
    if state == "top":
        for y in range(16):
            for x in range(16):
                dx, dy = abs(x - 7.5), abs(y - 7.5)
                if 1 < max(dx, dy) < 7:
                    px[y][x] = steel[0] if abs(dx - dy) < 1 or min(dx, dy) < 1 else steel[2 if dx > dy else 1]
        return px
    for y in range(3, 11):
        for x in range(3, 13):
            edge = x in (3, 12) or y in (3, 10)
            px[y][x] = steel[3 if y == 3 or x == 3 else 1] if edge else (18, 22, 30) if state != 1 else (34, 44, 56)
    key = (206, 132, 62) if state == 0 else (255, 210, 120) if state == 1 else (78, 92, 100)
    for x, y in ((7, 5), (8, 5), (6, 6), (9, 6), (7, 6), (8, 6), (7, 7), (8, 7), (7, 8), (8, 8)):
        px[y][x] = key if (x, y) not in ((7, 6), (8, 6)) else (26, 20, 18)
    for x in range(3, 13):
        hot = ((255, 196, 90), (236, 116, 30), (172, 60, 16)) if state != 2 else ((92, 108, 116), (66, 80, 90), (46, 58, 68))
        px[12][x], px[13][x] = hot[(x * 5) % 3], hot[1 + (x * 3) % 2]
    return px


NEW = {"SKULL": dark_skull(False), "SKULL_FACE": dark_skull(True), "BEACON": beacon_core()}
NEW.update({f"LOOSE_{4 * g + s}": loose(g, s) for g in (0, 1) for s in range(4)})
NEW.update({"VASE": vase(None)})
NEW.update({f"VASE_{n.upper()}": vase(n) for n in SHERD})
NEW.update({"VASE_TOP": vase("top"), "TRIAL": trial("side", 0), "TRIAL_ON": trial("side", 1), "TRIAL_TOP": trial("top", 0), "TRIAL_TOP_ON": trial("top", 1), "TRIAL_TOP_REST": trial("top", 2),
            "VAULT": vault(0), "VAULT_OPEN": vault(1), "VAULT_DONE": vault(2), "VAULT_TOP": vault("top")})
SPRITES.update(NEW)


# ---- 3.2: creatures' places, and what grows in the Ember's newer lands ----
RESIN = ((150, 62, 10), (206, 96, 20), (244, 138, 40), (255, 190, 96))


def gnarl_heart(side, awake):
    """Grey bark drawn in to a knot, with resin in its cracks; awake, every crack glows."""
    rnd, px = random.Random(901), blank()
    bark = ((48, 38, 35), (70, 57, 53), (88, 73, 68), (110, 93, 86))
    for y in range(16):
        for x in range(16):
            dx, dy = x - 7.5, y - 7.5
            if side:                                # the grain bends round the knot
                k = int(x + 1.7 * math.sin(y * .55 + x * .3) + (2.2 if dx > 0 else -2.2) * math.exp(-(dy / 4) ** 2)) * 7 % 5
            else:
                k = int(max(abs(dx), abs(dy)) + .4 * math.sin(x * 1.3 + y)) * 3 % 4
            px[y][x] = bark[(1, 2, 0, 3, 1)[k]]
            crack = k == 2
            if crack and awake:
                px[y][x] = RESIN[2 if rnd.random() < .6 else 1 if rnd.random() < .6 else 3]
            elif crack and rnd.random() < .12:
                px[y][x] = RESIN[0]
            d = math.hypot(dx, dy * (.8 if side else 1))
            if d < 2.3:
                px[y][x] = (RESIN[3] if d < 1.2 else RESIN[2]) if awake else ((26, 19, 18) if d < 1.5 else bark[0])
    return px


def hive_side(kind, face, full=False):
    """A beekeeper's box of planks ("box"), or a nest of paper ("nest"); its front has the way in, full honey runs out of it."""
    rnd = random.Random(910 + (kind == "nest") * 7)
    px = blank()
    if kind == "box":
        pal = ((106, 82, 46), (146, 117, 70), (164, 133, 82), (186, 154, 98))
        for y in range(16):
            for x in range(16):
                px[y][x] = pal[0 if y % 5 == 4 or y == 15 else 3 if y % 5 == 0 else 1 + (rnd.random() < .6)]
                if x in (0, 15):
                    px[y][x] = pal[3 if x == 0 else 0]
        if face == "end":
            px = [[((176, 143, 88), (184, 150, 94), (172, 139, 84))[rnd.randrange(3)] if y % 4 != 3 else (150, 120, 72) for x in range(16)] for y in range(16)]
        if face == "front":
            for x in range(3, 13):
                px[7][x], px[8][x], px[9][x] = (58, 40, 22), (44, 30, 17), pal[3]
            for x in (2, 13):
                px[7][x] = px[8][x] = pal[0]
    else:
        pal = ((134, 92, 46), (180, 138, 72), (208, 166, 84), (232, 198, 116))
        if face in ("top", "bottom"):
            for y in range(16):
                for x in range(16):
                    r = int(max(abs(x - 7.5), abs(y - 7.5)))
                    px[y][x] = (pal[0] if r % 3 == 1 else pal[3] if r % 3 == 2 else pal[2]) if face == "top" else \
                        ((122, 92, 58), (176, 144, 100), (164, 132, 92))[0 if r % 3 == 1 else 1 if r % 3 == 2 else 2]
                    if rnd.random() < .12:
                        px[y][x] = pal[1]
            return px
        for y in range(16):                        # layers of paper, each a little out over the one below
            for x in range(16):
                wave = (y + ((x + 3) // 6) % 2) % 5
                px[y][x] = (pal[3], pal[2], pal[2], pal[1], pal[0])[wave] if rnd.random() < .88 else pal[1]
        if face == "front":
            for x0, y0, w in ((3, 3, 3), (9, 8, 4)):
                for y in range(y0, y0 + 3):
                    for x in range(x0, x0 + w):
                        px[y][x] = (64, 42, 24) if y < y0 + 2 else (98, 66, 34)
    if full:
        top = 9 if kind == "box" else 10
        for x, long in zip(range(3, 13), (2, 4, 2, 5, 5, 2, 3, 1, 3, 1)):
            for y in range(top, min(16, top + long)):
                px[y][x] = (255, 222, 104) if y == top else (244, 168, 30) if x % 3 else (255, 196, 62)
    return px


def clutch(crack):
    """The shell of a shellback's egg: pale, evenly flecked with green; cracked a little, a lot."""
    rnd = random.Random(920)
    px = [[(232, 232, 204) if rnd.random() < .7 else (218, 218, 188) for _ in range(16)] for _ in range(16)]
    for y in range(1, 16, 4):
        for x in range((y // 4) % 2 * 2, 16, 4):
            px[y][x] = (104, 156, 132)
            if rnd.random() < .5:
                px[(y + 1) % 16][x] = (150, 188, 162)
    for k in range(4 * crack):
        x, y = rnd.randrange(16), rnd.randrange(12)
        for _ in range(5):
            px[y % 16][x] = (128, 122, 98)
            x, y = (x + rnd.choice((-1, 1))) % 16, y + 1
    return px


EMBER_PLANT = {"ember": ((88, 4, 24), (116, 8, 38), (140, 16, 46), (176, 44, 62)), "blue": ((8, 76, 82), (16, 110, 112), (26, 148, 140), (88, 204, 182))}


def ember_roots(hue):
    """A tangle of thin stems that fork and curl at their ends."""
    px, pal, rnd = blank(), EMBER_PLANT[hue], random.Random(930 + len(hue))
    for x0, high, lean in ((2, 9, -.15), (4, 13, .1), (6, 7, -.3), (8, 15, 0), (10, 11, .25), (12, 14, .05), (14, 8, .1)):
        x = float(x0)
        for k in range(high):
            if 0 <= int(x) < 16:
                px[15 - k][int(x)] = pal[1 if k < 3 else 2]
            if k > high - 4 or (k > 3 and k % 4 == x0 % 4):
                q = int(x) + (1 if (x0 + k) % 2 else -1)
                if 0 <= q < 16:
                    px[15 - k][q] = pal[2 if k < high - 2 else 3]
            x += lean + rnd.choice((-.35, 0, 0, .35))
    return px


def ember_fungus(hue):
    """A small broad cap on a thick short stem, orange spots in it."""
    px, pal = blank(), EMBER_PLANT[hue]
    stem = ((126, 62, 62), (98, 44, 48)) if hue == "ember" else ((116, 54, 66), (88, 38, 50))
    for y in range(10, 16):
        px[y][7], px[y][8] = stem[0], stem[1]
    for y, (a, b) in {6: (6, 10), 7: (4, 12), 8: (3, 13), 9: (3, 13), 10: (3, 6)}.items():
        for x in range(a, b):
            px[y][x] = pal[3 if y < 8 and x < 7 else 1 if y > 8 or x > 10 else 2]
    for x in (11, 12):
        px[10][x] = pal[0]
    for x, y in ((6, 7), (7, 7), (10, 8), (4, 9), (8, 9), (9, 7)):
        px[y][x] = (250, 160, 52) if hue == "blue" else (255, 190, 76)
    return px


def ember_sprouts():
    """Short even blades, close together."""
    px, pal, rnd = blank(), EMBER_PLANT["blue"], random.Random(941)
    for x in range(1, 16, 2):
        high = rnd.randrange(3, 7)
        for k in range(high):
            px[15 - k][min(15, x + (k > 3))] = pal[1 if k < 2 else 2 if k < high - 1 else 3]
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
