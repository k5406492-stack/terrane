"""Terrane's art: the palette, the 8x8 block textures, and a sample scene drawn at the
calculator's 320 x 240, so the look can be judged before the engine exists.

  py -3.13 art\\make_art.py      writes art/atlas.png, art/atlas-6x.png, art/scene*.png

All art here is original, drawn from seeded noise; nothing is copied from another
game. Colours are rounded to RGB565, as the calculator shows them.
"""
import math
import random
import sys
from pathlib import Path

from PySide6.QtCore import QPointF, Qt
from PySide6.QtGui import QColor, QGuiApplication, QImage, QPainter, QPolygonF, QTransform

HERE = Path(__file__).resolve().parent

# --- 16x16 textures, generated from seeded noise in a natural palette ---
S = 16


def rgb565(c):
    r, g, b = (max(0, min(255, int(v))) for v in c)
    return ((r >> 3) << 3 | (r >> 5), (g >> 2) << 2 | (g >> 6), (b >> 3) << 3 | (b >> 5))


GRASS = [(70, 98, 42), (80, 108, 47), (90, 118, 53), (104, 134, 62)]
DIRT = [(98, 69, 48), (121, 86, 60), (145, 104, 72), (168, 122, 86)]
STONE = [(106, 106, 107), (117, 117, 118), (127, 127, 128), (141, 141, 142)]
SAND = [(199, 186, 140), (212, 200, 154), (221, 209, 165), (232, 222, 180)]
BARK = [(84, 66, 40), (102, 81, 49), (121, 96, 60), (146, 117, 74)]
RINGS = [(142, 114, 68), (166, 134, 82), (186, 152, 97)]
LEAF = [(26, 42, 10), (46, 70, 16), (62, 92, 22), (86, 122, 32)]
PLANK = [(150, 119, 71), (166, 134, 82), (179, 146, 92), (194, 161, 106)]
WATER = [(38, 72, 148), (43, 80, 158), (47, 86, 166), (56, 98, 180)]
COAL = [(74, 74, 76), (48, 48, 50), (32, 32, 34)]
AMBER = [(255, 232, 150), (246, 190, 82), (206, 134, 44)]
GRAVEL = [(98, 92, 90), (118, 111, 108), (134, 128, 125), (152, 146, 143)]
CLAY = [(140, 146, 160), (150, 156, 170), (160, 166, 178), (170, 176, 186)]
SANDSTONE = [(196, 176, 122), (208, 190, 136), (218, 202, 150), (228, 214, 164)]
SNOW = [(228, 238, 242), (238, 246, 248), (246, 251, 252), (253, 254, 255)]
ICE = [(116, 158, 214), (122, 165, 221), (128, 171, 226), (140, 182, 234)]
SLATE = [(56, 56, 62), (70, 70, 76), (84, 84, 90), (102, 102, 107)]
COBBLE = [(92, 92, 93), (116, 116, 117), (136, 136, 137), (168, 168, 169)]
MORTAR = (84, 84, 86)
BRICK = [(112, 112, 114), (120, 120, 122), (128, 128, 130), (138, 138, 140)]
MOSS = [(64, 102, 46), (80, 120, 56), (96, 136, 66)]
NEEDLE = [(20, 40, 28), (34, 62, 42), (46, 82, 54), (62, 102, 68)]
IRON = [(230, 200, 178), (212, 170, 142), (170, 130, 108)]
COPPER = [(240, 156, 112), (218, 112, 72), (164, 76, 48)]
VERDIGRIS = [(126, 206, 170), (82, 166, 136), (54, 122, 102)]
CRYSTAL = [(238, 214, 255), (190, 140, 246), (128, 84, 200)]
# part A: ground, rock, trees, plants and made things
MUD = [(52, 46, 48), (60, 54, 56), (70, 62, 63), (82, 73, 73)]
PEAT = [(60, 40, 18), (82, 55, 24), (102, 70, 30), (128, 90, 40)]
DRYGRASS = [(92, 88, 40), (104, 100, 46), (116, 112, 52), (134, 130, 62)]
REDSAND = [(174, 90, 34), (186, 100, 40), (197, 110, 46), (210, 124, 58)]
SCREE = [(104, 100, 96), (122, 118, 112), (140, 134, 126), (96, 88, 80), (156, 150, 142)]
PACKSNOW = [(222, 234, 244), (232, 241, 249), (240, 247, 252), (250, 253, 255)]
PACKICE = [(122, 160, 236), (130, 169, 242), (139, 177, 246), (150, 188, 250)]
CHALK = [(204, 206, 200), (216, 217, 211), (225, 226, 221), (236, 237, 233)]
REDROCK = [(134, 56, 40), (142, 61, 43), (149, 66, 47), (157, 73, 53)]
OCHRE = [(154, 78, 34), (160, 82, 37), (166, 86, 40), (172, 92, 44)]
CREAM = [(202, 172, 150), (209, 179, 157), (215, 186, 164), (221, 193, 172)]
BASALT = [(42, 44, 50), (52, 54, 60), (62, 64, 70), (74, 76, 82)]
MARBLE = [(186, 186, 188), (208, 208, 209), (224, 224, 224), (240, 240, 239)]
PALEBARK = [(196, 196, 190), (210, 210, 204), (222, 222, 217), (234, 234, 230)]
PALELEAF = [(28, 40, 14), (44, 60, 24), (58, 76, 34), (82, 104, 50)]
SAVBARK = [(88, 82, 75), (100, 94, 86), (112, 106, 97), (128, 121, 111)]
SAVLEAF = [(46, 46, 18), (74, 74, 32), (98, 97, 44), (128, 126, 62)]
RAINBARK = [(68, 54, 26), (84, 67, 33), (98, 79, 40), (116, 96, 52)]
RAINLEAF = [(18, 44, 10), (36, 80, 20), (54, 116, 32), (78, 152, 48)]
AMBERLEAF = [(136, 78, 18), (178, 108, 28), (210, 140, 42), (234, 172, 68)]
RUSTLEAF = [(92, 30, 16), (128, 46, 24), (160, 66, 32), (190, 90, 46)]
REED = [(92, 118, 52), (110, 136, 62), (128, 150, 72), (150, 140, 82)]
TILE = [(138, 80, 66), (150, 90, 74), (162, 100, 84), (174, 112, 96)]
IRONWORK = [(40, 40, 44), (54, 54, 58), (66, 66, 70)]
GLOW = [(242, 186, 84), (250, 206, 110), (255, 226, 150), (255, 242, 196)]
# part F: the Netherglow, dim violet, teal and bone (never fire or red)
CINDER = [(44, 46, 56), (54, 56, 68), (64, 66, 80), (76, 78, 94)]
GLOAM = [(66, 48, 100), (80, 58, 118), (94, 70, 134), (108, 84, 150)]
GLOWMOSS = [(22, 76, 72), (34, 106, 96), (50, 134, 120), (78, 164, 144)]
BONE = [(212, 208, 186), (222, 218, 198), (230, 227, 208), (238, 236, 220)]
STALK = [(46, 28, 40), (58, 36, 50), (70, 44, 60), (84, 56, 72)]
CAP = [(62, 52, 112), (76, 64, 132), (90, 76, 150), (104, 90, 166)]
GLOWWATER = [(26, 112, 118), (36, 136, 140), (50, 160, 160), (84, 194, 186)]
RIFT = [(96, 70, 170), (120, 90, 200), (150, 116, 226), (190, 160, 246)]
UMBRITE = [(206, 250, 246), (112, 226, 214), (52, 158, 156)]
# villages (2026-12-22)
PATH = [(134, 108, 60), (146, 120, 68), (156, 130, 76), (170, 144, 88)]
WHEATEAR = [(134, 126, 46), (186, 154, 60), (208, 176, 78), (226, 200, 108)]
STRAW = [(158, 126, 26), (180, 148, 34), (198, 168, 48), (218, 190, 74)]
DARKPLANK = [(54, 34, 15), (64, 40, 18), (74, 47, 22), (88, 58, 29)]
SAVPLANK = [(154, 82, 44), (166, 90, 50), (177, 99, 57), (190, 112, 68)]
PLASTER = [(198, 168, 152), (206, 176, 160), (212, 184, 168), (220, 194, 178)]
THORN = [(44, 76, 26), (78, 116, 40), (92, 134, 48), (114, 156, 62)]


def noise(rnd, levels):
    """Per-pixel value noise smoothed with its neighbours: soft blotches, not static."""
    raw = [[rnd.random() for _ in range(S)] for _ in range(S)]
    out = [[0] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            v = (raw[y][x] * 2 + raw[y][(x + 1) % S] + raw[(y + 1) % S][x]
                 + raw[y][x - 1] + raw[y - 1][x]) / 6
            v = v * 0.6 + rnd.random() * 0.4
            out[y][x] = min(levels - 1, int(v * levels * 1.15 - 0.1 * levels))
    return out


def fill(pal, seed):
    rnd = random.Random(seed)
    n = noise(rnd, len(pal))
    return [[pal[max(0, n[y][x])] for x in range(S)] for y in range(S)]


def ore(spots, seed):
    px = fill(STONE, seed)
    rnd = random.Random(seed + 1)
    for _ in range(4):
        cx, cy = rnd.randrange(2, S - 3), rnd.randrange(2, S - 3)
        for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1), (-1, 0), (2, 1)):
            if rnd.random() < 0.85:
                px[cy + dy][cx + dx] = spots[rnd.randrange(len(spots))]
    return px


def bricks(seed, moss=False):
    rnd = random.Random(seed)
    px = []
    for y in range(S):
        row, course = [], y // 4
        for x in range(S):
            if y % 4 == 3 or (x + (4 if course % 2 else 0)) % 8 == 7:
                row.append(MORTAR)
            else:
                row.append(BRICK[min(3, max(0, 1 + (course + (x + 4 * (course % 2)) // 8) % 2
                                         + rnd.choice([-1, 0, 0, 0, 1])))])
        px.append(row)
    if moss:
        for _ in range(5):
            cx, cy = rnd.randrange(S), rnd.randrange(S)
            for _ in range(9):
                px[cy % S][cx % S] = MOSS[rnd.randrange(len(MOSS))]
                cx += rnd.choice([-1, 0, 1])
                cy += rnd.choice([0, 1, 1])
    return px


def needles():
    rnd = random.Random(51)
    px = fill(NEEDLE, 50)
    for _ in range(26):                 # short diagonal strokes
        x, y = rnd.randrange(S), rnd.randrange(S)
        for k in range(3):
            px[(y + k) % S][(x + k) % S] = NEEDLE[rnd.choice([2, 3])]
    return px


def ice():
    px = fill(ICE, 60)
    rnd = random.Random(61)
    for _ in range(3):                  # a few pale cracks
        x, y = rnd.randrange(S), rnd.randrange(S)
        for _ in range(7):
            px[y % S][x % S] = (214, 236, 250)
            x += rnd.choice([1, 1, 0])
            y += rnd.choice([1, 0, -1])
    return px


def crystal_ore():
    px = fill(SLATE, 70)
    rnd = random.Random(71)
    for _ in range(3):                  # little upright shards
        cx, cy = rnd.randrange(2, S - 2), rnd.randrange(4, S - 1)
        for k in range(4):
            px[cy - k][cx] = CRYSTAL[min(3, k)]
            if k < 2:
                px[cy - k][cx + 1] = CRYSTAL[0]
    return px


def grass_side():
    px = fill(DIRT, 12)
    g = fill(GRASS, 11)
    rnd = random.Random(13)
    for x in range(S):
        depth = 3 + rnd.choice([0, 0, 1, 1, 2, 3])
        for y in range(depth):
            px[y][x] = g[y][x]
    return px


def log_side():
    rnd = random.Random(21)
    cols = [rnd.randrange(len(BARK)) for _ in range(S)]
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            k = cols[x] + (1 if rnd.random() < 0.15 else 0) - (1 if rnd.random() < 0.15 else 0)
            row.append(BARK[max(0, min(len(BARK) - 1, k))])
        px.append(row)
    return px


def log_top():
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            d = max(abs(x - 7.5), abs(y - 7.5))
            if d > 6.5:
                row.append(BARK[1])
            else:
                row.append(RINGS[int(d) % 2 + (1 if d < 2 else 0)])
        px.append(row)
    return px


def leaves():
    px = fill(LEAF, 31)
    rnd = random.Random(32)
    for _ in range(18):
        x, y = rnd.randrange(S), rnd.randrange(S)
        px[y][x] = LEAF[0]
    return px


def planks():
    rnd = random.Random(41)
    px = []
    for y in range(S):
        board, row = y // 4, []
        joint = (5 + board * 7) % S
        for x in range(S):
            if y % 4 == 3 or x == joint:
                row.append((104, 80, 48))
            else:
                row.append(PLANK[min(3, max(0, 1 + (board % 2) + rnd.choice([-1, 0, 0, 0, 1])))])
        px.append(row)
    return px


def specks(pal, seed, spot, n):
    """A plain fill with a few single-pixel specks of another colour."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for _ in range(n):
        px[rnd.randrange(S)][rnd.randrange(S)] = spot
    return px


def wet(pal, seed):
    """Mud: soft blotches with a few bright wet glints."""
    px = specks(pal, seed, (138, 120, 100), 7)
    return px


def bubbles(pal, seed):
    """Packed ice: deep blue, a few round pale bubbles."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for _ in range(5):
        x, y = rnd.randrange(1, S - 1), rnd.randrange(1, S - 1)
        px[y][x] = (190, 220, 246)
        px[y][x + 1] = (160, 196, 236)
    return px


def veins(pal, seed, vein):
    """Marble: pale stone with a few thin wandering veins."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for _ in range(2):
        x, y = rnd.randrange(S), 0
        while y < S:
            px[y][x % S] = vein
            x += rnd.choice([-1, 0, 1, 1])
            y += 1
    return px


def nodules(base, seed, pal):
    """Flint in chalk: rounded dark lumps."""
    px = [row[:] for row in base]
    rnd = random.Random(seed)
    for _ in range(6):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for _ in range(rnd.choice([3, 4, 5, 6])):
            px[y % S][x % S] = pal[rnd.randrange(len(pal))]
            x += rnd.choice([-1, 0, 1])
            y += rnd.choice([-1, 0, 1])
    return px


def columns(pal, seed):
    """Basalt sides: upright columns with dark joints and a crack across now and then."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for x in (0, 5, 11):
        for y in range(S):
            px[y][x] = (30, 32, 36)
    for c0, c1 in ((1, 5), (6, 11), (12, 16)):
        y = rnd.randrange(S)
        for x in range(c0, c1):
            px[y][x] = (34, 36, 40)
    return px


def bark(pal, seed, crack, extra=None):
    """Log sides: vertical grain in pal, dark cracks, optional moss or lenticels."""
    rnd = random.Random(seed)
    cols = [rnd.randrange(len(pal)) for _ in range(S)]
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            k = cols[x] + (1 if rnd.random() < 0.15 else 0) - (1 if rnd.random() < 0.15 else 0)
            row.append(pal[max(0, min(len(pal) - 1, k))])
        px.append(row)
    for _ in range(4):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for k in range(rnd.choice([3, 4, 5])):
            px[(y + k) % S][x] = crack
    if extra:
        for _ in range(10):
            x, y = rnd.randrange(S), rnd.randrange(S)
            px[y][x] = extra[rnd.randrange(len(extra))]
            px[y][(x + 1) % S] = extra[rnd.randrange(len(extra))]
    return px


def stalks(pal, seed):
    """Reeds from the side: thin upright stalks over a dark gap, a few seed heads."""
    rnd = random.Random(seed)
    px = [[(40, 52, 30)] * S for _ in range(S)]
    for x in range(S):
        if rnd.random() < 0.7:
            top = rnd.randrange(0, 5)
            c = pal[rnd.randrange(3)]
            for y in range(top, S):
                px[y][x] = c
            if top < 3 and rnd.random() < 0.4:
                px[top][x] = (128, 96, 58)
    return px


def tufts(pal, seed):
    """Reeds from above: clumps of stalk ends."""
    px = [[(40, 52, 30)] * S for _ in range(S)]
    rnd = random.Random(seed)
    for _ in range(38):
        px[rnd.randrange(S)][rnd.randrange(S)] = pal[rnd.randrange(4)]
    return px


def thorn_top(pal):
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            d = max(abs(x - 7.5), abs(y - 7.5))
            row.append(pal[0] if d > 6.5 else pal[3] if int(d) % 3 == 0 else pal[1])
        px.append(row)
    return px


def lantern():
    """A lantern block: an iron frame round four warm panes."""
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            if x in (0, 7, 8, 15) or y in (0, 7, 8, 15):
                row.append(IRONWORK[1 if (x + y) % 5 else 2])
            else:
                d = math.hypot(x - 7.5, y - 7.5)
                row.append(GLOW[3 if d < 3.5 else 2 if d < 5.5 else 1 if d < 7 else 0])
        px.append(row)
    return px


def porous(pal, seed):
    """Cinder stone: dull blotches pitted with small dark holes."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for _ in range(16):
        x, y = rnd.randrange(S), rnd.randrange(S)
        px[y][x] = (28, 28, 36)
        if rnd.random() < 0.4:
            px[y][(x + 1) % S] = (36, 36, 46)
    return px


def streaked(pal, seed, streak):
    """Gloam rock: violet noise with pale slanting streaks."""
    px = fill(pal, seed)
    rnd = random.Random(seed + 1)
    for _ in range(5):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for k in range(rnd.choice([3, 4, 5])):
            px[(y + k) % S][(x + k // 2) % S] = streak
    return px


def bone_side(seed, pal=None, groove=(150, 142, 126)):
    """Bone (and a toadstool's stem): almost one pale tone, with faint upright grooves and a few chips."""
    pal = pal or BONE
    px = tones(pal, (6, 22, 44, 28), field(seed, 1, 7, .15))
    rnd = random.Random(seed)
    for x in range(1, S, 5):
        y = rnd.randrange(S)
        for i in range(rnd.choice([5, 7, 9])):
            px[(y + i) % S][(x + rnd.choice([0, 0, 0, 1])) % S] = tuple((a + b) // 2 for a, b in zip(pal[0], groove))
    return px


def bone_end():
    """A bone's end: pale rim, and the porous middle a little darker."""
    px = bone_side(175)
    f = field(176, 2, 2, .8)
    for y in range(S):
        for x in range(S):
            d = math.hypot(x - 7.5, y - 7.5)
            if d < 6.2:
                px[y][x] = [(182, 176, 148), (198, 192, 166), (210, 205, 180)][min(2, int(f[y][x] * 3.3))] if d < 5.3 else (224, 220, 200)
    return px


def faceted(pal, seed):
    """Rift stone: a block of crystal cut in facets, bright along the cuts."""
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            a, b = (x + y) % 8, (x - y) % 8
            if a == 0 or b == 0:
                row.append(pal[3])
            elif x in (0, 15) or y in (0, 15):
                row.append(pal[0])
            else:
                row.append(pal[1 + ((x // 4 + y // 4) % 2)])
        px.append(row)
    rnd = random.Random(seed)
    for _ in range(6):
        px[rnd.randrange(1, 15)][rnd.randrange(1, 15)] = (236, 226, 255)
    return px


def umbrite_ore(seed):
    px = streaked(GLOAM, seed, (122, 100, 160))
    rnd = random.Random(seed + 2)
    for _ in range(4):
        cx, cy = rnd.randrange(2, S - 3), rnd.randrange(2, S - 3)
        for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1), (-1, 1), (1, -1)):
            if rnd.random() < 0.8:
                px[cy + dy][cx + dx] = UMBRITE[rnd.randrange(len(UMBRITE))]
    return px


def chest(top):
    """A storage chest: boards painted deep teal, bound with two bronze bands and a bronze
    rim, the lid's edge a dark line, and an amber clasp on each side."""
    rnd = random.Random(158 + top)
    board = [(28, 74, 80), (34, 86, 92), (42, 98, 102), (52, 112, 114)]
    bronze = [(84, 54, 26), (138, 94, 44), (176, 124, 60), (214, 164, 92)]
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            seam = y in (4, 8, 12) if top else y in (9, 12)
            c = (20, 54, 60) if seam else board[min(3, (y // 4 + top) % 2 + rnd.choice([0, 1, 1, 2]))]
            if x in (3, 4, 11, 12):                             # the bands, lit from the left
                c = bronze[2 if x in (3, 11) else 1]
                if y % 6 == 2 and x in (3, 11):
                    c = bronze[3]                               # a stud
            if x in (0, S - 1) or y in (0, S - 1):              # the rim
                c = bronze[2] if y == 0 or x == 0 else bronze[1]
            if not top and y == 5:                              # where the lid closes
                c = (14, 34, 40)
            row.append(c)
        px.append(row)
    if not top:
        for y in range(3, 9):
            for x in range(6, 10):
                edge = y in (3, 8) or x in (6, 9)
                px[y][x] = bronze[0] if edge else AMBER[2 if y == 4 and x == 7 else 1 if y < 6 else 0]
    return px


# --- the look of the blocks (2026-12-22): blocky tones in runs and clumps, lit from the top
# left, as block games draw them. All of it is made here from seeded noise and our own maps. ---
def field(seed, across=1, down=1, own=0.35):
    """Wrapping noise, smeared across x down texels: runs and clumps."""
    rnd = random.Random(seed)
    raw = [[rnd.random() for _ in range(S)] for _ in range(S)]
    return [[(1 - own) * sum(raw[(y + j) % S][(x + i) % S] for j in range(down) for i in range(across))
             / (across * down) + own * rnd.random() / max(1, across * down) ** .5 * 1.4
             for x in range(S)] for y in range(S)]


def tones(pal, shares, f):
    """Texels in order of f take pal's tones, each its share of them."""
    order = sorted((f[y][x], y, x) for y in range(S) for x in range(S))
    px = [[pal[-1]] * S for _ in range(S)]
    at, total = 0, sum(shares)
    for c, s in zip(pal, shares):
        n = round(S * S * s / total)
        for _, y, x in order[at:at + n]:
            px[y][x] = c
        at += n
    return px


def mul(c, k):
    return tuple(min(255, int(v * k)) for v in c)


def soil(pal, seed, bits=()):
    """Clumps of four tones, with a few small stones (bits) in it."""
    px = tones(pal, (14, 34, 36, 16), field(seed, 2, 2))
    rnd = random.Random(seed + 9)
    for k in range(4 if bits else 0):
        x, y = (k % 2) * 8 + rnd.randrange(1, 7), (k // 2) * 8 + rnd.randrange(1, 7)
        px[y][x] = bits[0]
        if k % 2:
            px[y][(x + 1) % S] = bits[-1]
    return px


def turf(pal, seed):
    return tones(pal, (16, 34, 34, 16), field(seed, 2, 1, .6))


def rock(pal, seed, shares=(12, 28, 44, 16)):
    """Stone: short level runs of close tones."""
    return tones(pal, shares, field(seed, 4, 1, .25))


def over(base, top, seed, least=2):
    """base with a ragged edge of top hanging down over it, shaded where it ends."""
    px = [row[:] for row in base]
    rnd = random.Random(seed)
    deep = least + 1
    for x in range(S):
        if rnd.random() < .8:
            deep = least + rnd.choice([0, 1, 1, 2, 3, 3])
        for y in range(deep):
            px[y][x] = top[y][x]
        px[deep - 1][x] = mul(top[deep - 1][x], .84)
        px[deep][x] = mul(px[deep][x], .8)
    return px


# each lump of ore: where, and its shape ('h' lit, 'm' its colour, 'd' its shaded side)
LUMPS = [(1, 1, ["hm.", "mmd", ".d."]), (8, 0, [".hm", "mmd"]), (12, 4, ["hm", "md"]),
         (5, 5, [".hm.", "hmmd", ".dd."]), (0, 8, ["hm", "md"]), (10, 8, [".hm", "hmd", "md."]),
         (4, 11, ["hmm", ".md"]), (12, 12, ["hm.", "mmd"]), (7, 14, ["hm"])]


def ore(pal, seed, base=None, second=None):
    """Rock with lumps of pal (lit, mid, shaded) in it; second: every other lump's colours."""
    px = [row[:] for row in (base or rock(STONE, 3))]
    flip = random.Random(seed).random() < .5
    for k, (x, y, shape) in enumerate(LUMPS):
        p = second if second and k % 2 else pal
        for j, row in enumerate(shape):
            for i, ch in enumerate(row):
                if ch != ".":
                    xx = (S - 1 - x - i if flip else x + i) % S
                    px[(y + j) % S][xx] = p["hmd".index(ch)]
                    if (y + j + 1) % S != 0 and (j + 1 >= len(shape) or shape[j + 1][i] == "."):
                        below = (y + j + 1) % S
                        px[below][xx] = mul(px[below][xx], .84)     # its shadow
    return px


def stones(pal, seed, grid=4, gap=None):
    """Rounded stones packed together: lit above and left, dark below and right."""
    rnd = random.Random(seed)
    step = S / grid
    pts = [((i + (j % 2) * .5 + rnd.uniform(.1, .8)) * step, (j + rnd.uniform(.1, .8)) * step)
           for j in range(grid) for i in range(grid)]
    tone = [rnd.choice([1, 1, 2]) for _ in pts]

    def cell(x, y):
        def d(p):
            dx, dy = abs(x + .5 - p[0]) % S, abs(y + .5 - p[1]) % S
            return min(dx, S - dx) ** 2 * .8 + min(dy, S - dy) ** 2 * 1.25
        return min(range(len(pts)), key=lambda k: d(pts[k]))
    c = [[cell(x, y) for x in range(S)] for y in range(S)]
    px = [[None] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            me = c[y][x]
            low, right = c[(y + 1) % S][x] != me, c[y][(x + 1) % S] != me
            top, left = c[y - 1][x] != me, c[y][x - 1] != me
            k = tone[me] + (rnd.random() < .2) - (rnd.random() < .2)
            if (low or right) and rnd.random() < .84:
                px[y][x] = gap or mul(pal[0], .8 if low else .92)
            elif top or left:
                px[y][x] = pal[3]
            else:
                px[y][x] = pal[max(0, min(2, k))]
    return px


def slab_bricks(pal, seed, gap, tall=8, wide=16, moss=None):
    """Cut stone in courses: each block lit along its top and left, dark below and right."""
    f = rock(pal, seed)
    px = [[None] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            j, i = y % tall, (x + (wide // 2 if (y // tall) % 2 else 0)) % wide
            if j == tall - 1 or i == wide - 1:
                px[y][x] = gap
            elif j == 0 or i == 0:
                px[y][x] = mul(f[y][x], 1.12)
            elif j == tall - 2 or i == wide - 2:
                px[y][x] = mul(f[y][x], .88)
            else:
                px[y][x] = f[y][x]
    if moss:
        rnd = random.Random(seed + 5)
        for k in range(6):                       # it grows out along the joints
            x, y = rnd.randrange(S), (k % 2) * 8 + 7
            for _ in range(11):
                px[y % S][x % S] = moss[rnd.randrange(len(moss))]
                x += rnd.choice([-1, 0, 1, 1])
                y += rnd.choice([-1, 0, 0, 1])
    return px


def boards(pal, seed, line):
    """Four boards: level grain, a dark line under each, a joint in each and its nails."""
    f = tones(pal, (18, 32, 34, 16), field(seed, 6, 1, .15))
    for b in range(4):
        joint = (3 + b * 8 + (b // 2) * 5) % S
        for x in range(S):
            f[b * 4 + 3][x] = line if (x * 7 + b * 3) % 5 else mul(line, 1.14)
        for y in range(3):
            f[b * 4 + y][joint] = mul(line, 1.12)
        f[b * 4 + 1][(joint + 2) % S] = f[b * 4 + 1][(joint - 2) % S] = mul(pal[0], .86)
    return f


def trunk(pal, seed, crack, dashes=None):
    """Bark: long upright ridges with cracks between; dashes: level marks (a pale trunk)."""
    if dashes:
        px = tones(pal, (10, 24, 42, 24), field(seed, 3, 2))
        rnd = random.Random(seed + 2)
        for k in range(9):
            y, x = (k * 7 + rnd.randrange(3)) % S, rnd.randrange(S)
            for i in range(rnd.choice([1, 2, 3, 4])):
                px[y][(x + i) % S] = dashes[0] if i else dashes[1]
        return px
    px = tones(pal, (22, 32, 30, 16), field(seed, 1, 6, .2))
    rnd = random.Random(seed + 2)
    for x in range(0, S, 2):
        x += rnd.choice([0, 1])
        y, n = rnd.randrange(S), rnd.choice([3, 4, 5, 6])
        for j in range(n):
            px[(y + j) % S][x] = crack
    return px


def cut_end(bark_px, wood):
    """The end of a trunk: its bark round rings with their corners taken off."""
    px = [row[:] for row in bark_px]
    rnd = random.Random(len(bark_px) + wood[0][0])
    for y in range(1, S - 1):
        for x in range(1, S - 1):
            ax, ay = abs(x - 7.5), abs(y - 7.5)
            d = max(ax, ay, (ax + ay) * .74)
            if max(ax, ay) > 6 and ax + ay > 12:
                continue
            k = 0 if int(d + .5) % 2 else 2
            px[y][x] = wood[min(2, max(0, k + rnd.choice([0, 0, 1 if not k else -1])))]
    return px


def canopy(pal, seed, spots=None):
    """Leaves: small bright clumps over dark gaps."""
    px = tones(pal, (24, 28, 30, 18), field(seed, 2, 2, .75))
    if spots:
        rnd = random.Random(seed + 3)
        for k in range(7):
            x, y = (k * 5 + rnd.randrange(3)) % S, (k * 9 + rnd.randrange(4)) % S
            for i, j, c in ((0, 0, 1), (1, 0, 0), (0, 1, 0), (1, 1, 2)):
                px[(y + j) % S][(x + i) % S] = spots[min(c, len(spots) - 1)]
    return px


def ripple(pal, seed):
    return tones(pal, (22, 34, 30, 14), field(seed, 6, 1, .1))


def frozen(pal, seed, glint, n):
    """Ice: smooth, with pale slanting streaks."""
    px = tones(pal, (15, 35, 35, 15), field(seed, 4, 4, .15))
    rnd = random.Random(seed + 1)
    for k in range(n):
        x, y = (k * 16 // n + rnd.randrange(3)) % S, (k * 7 + rnd.randrange(4)) % S
        for i in range(rnd.choice([3, 4, 5])):
            px[(y - i) % S][(x + i) % S] = glint
    return px


def dressed(pal, seed):
    """Sandstone's side: a smooth lip over a dark line, then rough rock with pits in it, and a plain foot."""
    px = tones(pal, (14, 30, 36, 20), field(seed, 3, 2, .45))
    lip, rnd = tones(pal, (0, 20, 50, 30), field(seed + 1, 6, 1, .1)), random.Random(seed + 4)
    for x in range(S):
        for y in (0, 1, 2, 13, 14):
            px[y][x] = lip[y][x]
        px[0][x] = mul(pal[3], 1.02)
        px[3][x] = mul(pal[0], .9 if (x * 5) % 7 else .98)
        px[12][x] = mul(pal[0], .94 if (x * 3) % 5 else 1.05)
        px[15][x] = mul(pal[0], .9)
    for _ in range(7):
        x, y = rnd.randrange(S), rnd.randrange(5, 11)
        for i in range(rnd.choice([2, 3])):
            px[y][(x + i) % S] = mul(pal[0], .88)
            px[y + 1][(x + i) % S] = pal[3]
    return px


def powder_bricks(seed):
    """Smoky purple-black bricks, four courses."""
    return slab_bricks([(40, 34, 44), (48, 42, 53), (57, 50, 62), (70, 62, 76)], seed, (24, 20, 28), 4, 8)


def knotted(pal, seed):
    """A cap's flesh: small bright knobs close together on dark."""
    px = tones(pal, (26, 34, 28, 12), field(seed, 1, 2, .7))
    return px


def veined(bark_pal, glow, seed):
    """A great fungus's stalk: dark bark, with bright sap showing in slanting cracks."""
    px = tones(bark_pal, (22, 34, 30, 14), field(seed, 1, 5, .25))
    rnd = random.Random(seed + 1)
    for k in range(5):
        x, y = k * 3 + rnd.randrange(2), rnd.randrange(S)
        for i in range(rnd.choice([6, 7, 9])):
            px[(y + i) % S][x % S] = glow[1 if i % 4 else 2]
            px[(y + i) % S][(x + 1) % S] = mul(bark_pal[0], .8)
            if i % 3 == 2:
                x += rnd.choice([1, 1, -1])
                px[(y + i) % S][x % S] = glow[0]
    return px


def dappled(pal, seed, glow, n):
    """Ground the Netherglow's blue forest grows on: dark and bright patches of moss, a few warm specks."""
    px = tones(pal, (22, 32, 28, 18), field(seed, 2, 2, .6))
    rnd = random.Random(seed + 1)
    for _ in range(n):
        x, y = rnd.randrange(S), rnd.randrange(S)
        px[y][x] = glow[0]
        if rnd.random() < .5:
            px[y][(x + 1) % S] = glow[1]
    return px


def basalt_end():
    """A basalt pillar's end: small many-sided columns packed side by side, pale along their rims."""
    px = stones([(50, 52, 58), (68, 70, 75), (82, 84, 89), (126, 128, 133)], 124, 4, (38, 40, 46))
    return [[mul(c, 1.08) if x in (0, 15) or y in (0, 15) else c for x, c in enumerate(r)] for y, r in enumerate(px)]


def pane():
    """Glass: a pale frame round a clear face, two glints across it."""
    clear, edge, glint = [(196, 220, 228), (203, 226, 233), (208, 230, 236)], (236, 246, 248), (240, 250, 252)
    f = tones(clear, (30, 40, 30), field(155, 4, 4, .1))
    for i in range(S):
        f[0][i] = f[i][0] = edge
        f[15][i] = f[i][15] = (168, 196, 206)
    for x, y, n in ((3, 6, 4), (4, 7, 3), (9, 13, 4)):
        for i in range(n):
            f[y - i][x + i] = glint
    return f


def chest_face(top):
    """A chest of warm boards in a dark frame. It is a box 14 wide and 14 high (shapes.c), so its
    side lies in columns 1 to 14 and rows 2 to 15; its catch is a box of its own."""
    pal = [(140, 92, 36), (156, 106, 44), (168, 118, 52), (184, 132, 62)]
    rim, seam = (72, 46, 20), (54, 34, 16)
    px = tones(pal, (18, 32, 34, 16), field(190 + top, 6, 1, .15))
    y0 = 1 if top else 2
    y1 = 14 if top else 15
    for y in range(S):
        for x in range(S):
            if x <= 1 or x >= 14 or y <= y0 or y >= y1:
                px[y][x] = rim
    for i in range(2, 14):
        px[y0 + 1][i] = pal[3]
        px[y1 - 1][i] = mul(pal[0], .85)
        if not top:
            px[6][i], px[7][i] = seam, mul(pal[1], .8)
            px[11][i] = mul(pal[0], .86)
    if not top:
        for x in (1, 14):
            px[6][x] = seam
    return px


def lamp():
    """The lantern: glowing lumps behind a dark crossed frame."""
    glow = tones(GLOW, (18, 30, 34, 18), field(192, 3, 3, .3))
    f, lit = (62, 44, 34), (96, 70, 50)
    for i in range(S):
        for a, b in ((0, i), (15, i), (i, 0), (i, 15)):
            glow[a][b] = f
        if 0 < i < 15:
            glow[1][i] = glow[i][1] = lit
            glow[7][i] = glow[i][7] = lit
            glow[8][i] = glow[i][8] = f
    return glow


def ribs(pal, seed):
    """The thorn's side: upright ribs, dark between, pale spines on them."""
    px = tones(pal[1:4], (30, 44, 26), field(seed, 1, 4, .2))
    for y in range(S):
        for x in range(S):
            if x % 5 == 0:
                px[y][x] = pal[0]
            elif x % 5 == 1:
                px[y][x] = pal[3]
            if x % 5 == 3 and (y + x) % 5 == 0:
                px[y][x] = (214, 218, 178)
                px[(y + 1) % S][x] = mul(pal[1], .9)
    return px


def rib_top(pal):
    px = tones(pal[1:4], (30, 40, 30), field(153, 2, 2))
    for y in range(S):
        for x in range(S):
            d = max(abs(x - 7.5), abs(y - 7.5))
            if d > 7:
                px[y][x] = pal[0] if (x + y) % 5 else (214, 218, 178)
            elif d > 6:
                px[y][x] = pal[3]
            elif 2 < d < 4:
                px[y][x] = pal[1]
    return px


STONE_PX = rock(STONE, 3)
DIRT_PX = soil(DIRT, 12, [(132, 128, 124), (112, 106, 100)])
GRASS_PX, DRY_PX, SNOW_PX = turf(GRASS, 1), turf(DRYGRASS, 104), rock(SNOW, 84)
BARKS = {n: trunk(p, s, c, d) for n, p, s, c, d in (
    ("log", BARK, 21, (60, 46, 28), None),
    ("pale", PALEBARK, 130, None, [(58, 54, 48), (92, 88, 78)]),
    ("savanna", SAVBARK, 134, (76, 70, 64), None), ("rain", RAINBARK, 138, (50, 40, 22), None))}
def hay(top):
    """A straw bale: upright straws and two red cords; from above its ends, wound round."""
    px = tones(STRAW, (20, 32, 32, 16), field(200 + top, 1, 5, .25))
    cord = [(150, 62, 30), (176, 82, 40)]
    for y in range(S):
        for x in range(S):
            if top:
                d = max(abs(x - 7.5), abs(y - 7.5))
                if int(d) % 3 == 1:
                    px[y][x] = mul(STRAW[0], .86)
                if x in (3, 12):
                    px[y][x] = cord[y % 3 == 0]
            elif y in (3, 12):
                px[y][x] = cord[x % 3 == 0]
            elif y in (4, 13):
                px[y][x] = mul(px[y][x], .8)
    return px


def door(upper):
    """Half a door: a frame of boards, sunk panels below, four panes above."""
    wood = [(142, 110, 62), (156, 122, 70), (168, 133, 80), (182, 148, 94)]
    rim, sunk = (96, 72, 40), (120, 92, 52)
    px = tones(wood, (18, 32, 34, 16), field(210 + upper, 1, 5, .2))
    for i in range(S):
        px[i][0] = px[i][15] = rim
        px[0 if upper else 15][i] = rim
    boxes = [(3, 3, 4, 5), (9, 3, 4, 5), (3, 10, 4, 4), (9, 10, 4, 4)] if upper else [(3, 2, 4, 4), (9, 2, 4, 4), (3, 8, 4, 5), (9, 8, 4, 5)]
    for x0, y0, w, h in boxes:
        for y in range(h):
            for x in range(w):
                edge = y == 0 or x == 0
                if upper:
                    px[y0 + y][x0 + x] = rim if edge else (176, 206, 218) if x + y < 4 else (146, 180, 196)
                else:
                    px[y0 + y][x0 + x] = mul(sunk, .84) if edge else sunk
    if not upper:
        px[0][13] = px[1][13] = (58, 58, 62)
        px[0][12] = (150, 150, 156)
    return px


def shelf():
    """Two rows of books, no two beside each other alike, between boards."""
    px = boards(PLANK, 41, (112, 86, 50))
    rnd = random.Random(221)
    spines = [(142, 44, 34), (52, 84, 142), (58, 112, 54), (122, 78, 40), (166, 138, 66), (92, 58, 120), (170, 160, 138)]
    for y0 in (1, 9):
        for y in range(6):
            for x in range(1, 15):
                px[y0 + y][x] = (52, 38, 22)
        x, last = 1, None
        while x < 15:
            c, tall, wide = rnd.choice([s for s in spines if s != last]), rnd.choice([5, 6, 6]), rnd.choice([1, 2, 2])
            last = c
            for i in range(min(wide, 15 - x)):
                for y in range(6 - tall, 6):
                    px[y0 + y][x + i] = mul(c, 1.18 if i == 0 and wide > 1 else .9)
                px[y0 + 2 + (x % 2)][x + i] = mul(c, 1.5)
            x += wide
    return px


def bench(top):
    """The workbench: on top nine squares ruled in a dark frame with pale corners; saw and hammer
    hung on its side."""
    dark, deep = (74, 50, 28), (54, 36, 20)
    if top:
        px = tones([(146, 92, 48), (160, 104, 56), (174, 116, 64), (188, 130, 76)], (18, 34, 32, 16), field(225, 5, 1, .2))
        for i in range(S):
            for a in (0, 1, 14, 15):
                px[a][i] = px[i][a] = dark if a in (1, 14) else deep
            if 1 < i < 14:
                for a in (2, 5, 9, 13):
                    px[a][i] = px[i][a] = (98, 62, 34)
        for a in (0, 1, 14, 15):
            for b in (0, 1, 14, 15):
                px[a][b] = PLANK[3 if a in (0, 14) else 1]
        return px
    px = boards(PLANK, 41, (112, 86, 50))
    for i in range(S):
        px[0][i], px[1][i], px[2][i] = (160, 104, 56), dark, mul(PLANK[0], .84)
        for x in (0, 15):
            px[i][x] = dark if i > 1 else px[i][x]
        for x in (7, 8):
            px[i][x] = px[i][x] if i < 2 else PLANK[1 if x == 7 else 0]
    steel, shade, wood, end = (196, 198, 204), (132, 134, 142), (112, 72, 36), (84, 52, 26)
    for y, r in enumerate(["SSS..", "SsSss", ".w...", ".w...", ".e...", ".w...", ".w...", ".e..."]):       # a hammer
        for x, c in enumerate(r):
            if c != ".":
                px[4 + y][2 + x] = {"S": steel, "s": shade, "w": wood, "e": end}[c]
    for y, r in enumerate([".ww.", "w..w", ".we.", ".Ss.", ".SS.", ".Ss.", ".SS.", ".Ss.", "..S."]):         # a saw
        for x, c in enumerate(r):
            if c != ".":
                px[4 + y][10 + x] = {"S": steel, "s": shade, "w": wood, "e": end}[c]
    return px


MOUTH = ["...######...", "..########..", ".##########.", ".##########.", ".##########.", ".##########."]


def furnace():
    """A stone oven: a slot for the draught over a round mouth, dark while it is out."""
    px = tones(STONE, (16, 32, 34, 18), field(222, 3, 2, .3))
    for i in range(S):
        px[0][i] = px[i][0] = STONE[3]
        px[15][i] = px[i][15] = mul(STONE[0], .72)
        if 0 < i < 15:
            px[7][i] = mul(STONE[0], .82)
    for x in range(3, 13):
        px[2][x], px[3][x], px[4][x] = mul(STONE[0], .6), (38, 37, 39), (52, 51, 53)
        px[5][x] = STONE[3]
    for y, r in enumerate(MOUTH):
        for x, c in enumerate(r):
            if c == "#":
                px[9 + y][2 + x] = (26, 25, 27) if y < 4 else (40, 38, 40)
                if y == 0 or r[x - 1] == "." or MOUTH[y - 1][x] == ".":
                    px[8 + y][2 + x] = STONE[3]
    return px


def furnace_lit():
    """The same with a fire in its mouth."""
    px = furnace()
    rnd = random.Random(300)
    tall = [3 + rnd.randrange(4) for _ in range(12)]
    for y, r in enumerate(MOUTH):
        for x, c in enumerate(r):
            up = 6 - y
            if c == "#":
                px[9 + y][2 + x] = (255, 242, 180) if up < tall[x] - 3 else (252, 192, 78) if up < tall[x] - 1 else \
                    (226, 108, 32) if up < tall[x] else (86, 34, 20)
    for x in range(4, 12):
        px[4][x] = (176, 84, 32) if x % 3 else (236, 150, 60)
    return px


def tilled(wet):
    """Earth turned over in rows."""
    pal = [(64, 42, 26), (80, 54, 34), (96, 66, 42), (112, 78, 52)] if wet else \
        [(122, 88, 58), (146, 106, 70), (168, 124, 84), (188, 142, 98)]
    px = tones(pal, (10, 30, 40, 20), field(310, 4, 1, .4))
    for y in range(S):
        for x in range(S):
            px[y][x] = mul(px[y][x], (1.14, 1, .84, .6)[x % 4])
    return px


def rune(top):
    """The rune table: black gloam glass under a red cloth, a gem let into each corner, and our
    ring of marks worked in it."""
    base = tones(OBSIDIAN, (30, 34, 28, 8), field(162, 3, 2, .3))
    cloth_ = tones([(112, 18, 34), (128, 24, 40), (144, 30, 46), (162, 42, 56)], (18, 32, 34, 16), field(163, 2, 1, .4))
    glow, dim = (156, 240, 226), (84, 180, 176)
    if top:
        for y in range(1, 15):
            for x in range(1, 15):
                base[y][x] = cloth_[y][x]
        for y, r in enumerate(["...####...", "..#....#..", ".#..##..#.", "#..#..#..#", "#.#.##.#.#", "#.#.##.#.#", "#..#..#..#", ".#..##..#.", "..#....#..", "...####..."]):
            for x, c in enumerate(r):
                if c == "#":
                    base[y + 3][x + 3] = (232, 178, 84) if (x + y) % 3 else (186, 126, 50)
        for y0 in (0, 13):
            for x0 in (0, 13):
                for j in range(3):
                    for i in range(3):
                        base[y0 + j][x0 + i] = glow if i + j < 2 else dim if i + j < 4 else (44, 112, 116)
        return base
    for x in range(S):
        deep = (3, 4, 4, 5, 6, 5, 4, 4)[x % 8]                 # the cloth hangs down in points
        for y in range(deep + 3):                               # (the table is 12 high: rows 4 to 15)
            base[y][x] = cloth_[y][x] if y < deep + 2 else (196, 140, 60)
    for x0, mark in ((2, ["#.#", "###", "..#", ".##"]), (7, [".#.", "#.#", ".#.", "###"]), (11, ["##.", ".#.", "###", "#.."])):
        for y, r in enumerate(mark):
            for x, c in enumerate(r):
                if c == "#":
                    base[9 + y][x0 + x] = glow if y < 2 else dim
    return base


def bell():
    """The gold a bell is of: its body is rows 3 to 9 of it, its lip rows 10 and 11 (shapes.c)."""
    px = tones([(214, 156, 38), (232, 180, 54), (244, 198, 74), (252, 218, 108)], (14, 34, 36, 16), field(230, 2, 4))
    for x in range(S):
        px[3][x] = px[10][x] = (255, 232, 140)
        px[9][x] = px[11][x] = (168, 114, 28)
    for y in range(4, 9):
        px[y][5] = px[y][6] = (255, 238, 160) if y < 7 else (250, 214, 100)
        px[y][10] = (186, 130, 32)
    return px


def awning():
    """Woven cloth in yellow and white stripes."""
    a = tones([(226, 172, 34), (238, 188, 44), (246, 200, 60)], (30, 40, 30), field(240, 2, 2, .8))
    b = tones([(214, 216, 216), (226, 228, 228), (238, 240, 240)], (30, 40, 30), field(241, 2, 2, .8))
    return [[(a if x // 4 % 2 == 0 else b)[y][x] for x in range(S)] for y in range(S)]


# --- 2.0: the ember world, wiring, new woods and made things ---
OBSIDIAN = [(12, 9, 20), (20, 15, 32), (34, 25, 54), (74, 56, 112)]
SPARK = [(255, 120, 96), (226, 32, 22), (150, 12, 10)]
GOLDEN = [(255, 244, 170), (248, 206, 74), (196, 142, 30)]
PALEPLANK = [(178, 162, 112), (192, 176, 124), (204, 188, 136), (218, 203, 152)]
RAINPLANK = [(136, 96, 66), (150, 108, 76), (163, 119, 86), (178, 133, 98)]
EMBERROCK = [(74, 26, 26), (96, 36, 34), (116, 48, 44), (144, 68, 60)]
EMBERBRICK = [(38, 18, 22), (46, 22, 27), (55, 27, 32), (68, 34, 40)]
LAVA = [(196, 62, 8), (224, 92, 14), (244, 136, 32), (255, 204, 88)]
ASHSAND = [(62, 48, 38), (76, 60, 48), (90, 72, 58), (104, 85, 70)]
WHITEQ = [(222, 214, 204), (232, 226, 217), (240, 235, 228), (248, 245, 240)]
BLOSSOM = [(206, 118, 156), (230, 150, 182), (244, 178, 204), (253, 212, 228)]
DARKLEAF = [(26, 40, 9), (46, 68, 15), (66, 94, 23), (90, 124, 34)]
DARKBARK = [(40, 28, 16), (52, 37, 21), (64, 46, 27), (80, 59, 36)]
MOULD = [(94, 80, 92), (108, 93, 107), (122, 106, 121), (140, 123, 139)]
REDCAP = [(150, 26, 22), (174, 34, 28), (192, 44, 36), (208, 60, 50)]
STEMWHITE = [(194, 186, 174), (202, 194, 184), (208, 200, 190), (216, 208, 199)]
GOURD = [(186, 98, 18), (206, 114, 24), (222, 130, 34), (238, 150, 52)]
RIND = [(72, 104, 24), (92, 126, 32), (112, 148, 42), (138, 172, 58)]
EMBERMOSS = [(98, 16, 18), (122, 26, 26), (146, 36, 34), (172, 54, 46)]
EMBERBARK = [(72, 20, 26), (86, 24, 30), (100, 30, 36), (118, 38, 46)]
EMBERCAP = [(92, 2, 4), (110, 4, 5), (126, 7, 6), (146, 16, 10)]


def metal(pal, seed):
    """A block of metal: a bright rim, and level bands across its face as if poured in bars."""
    f = tones(pal[:3], (24, 40, 36), field(seed, 7, 1, .1))
    px = [row[:] for row in f]
    for y in range(S):
        for x in range(S):
            if y in (4, 8, 12):
                px[y][x] = mul(pal[0], .96)
            elif y in (1, 5, 9, 13):
                px[y][x] = pal[2] if (x + y) % 7 else pal[3]
            if y == 0 or x == 0:
                px[y][x] = pal[3]
            if y == 15 or x == 15:
                px[y][x] = mul(pal[0], .82)
    return px


def gem_block(pal):
    """A block of cut crystal: a bright rim, its face cut in slanting planes."""
    px = [[None] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            k = (x * 2 + y * 3) % 26
            px[y][x] = pal[3] if k < 3 else pal[2] if k < 11 else pal[1] if k < 20 else mul(pal[1], .94)
            if x == 0 or y == 0:
                px[y][x] = mul(pal[3], 1.04)
            elif x == 15 or y == 15:
                px[y][x] = pal[0]
    return px


def spark_block(on=True):
    """Packed spark dust: grains, brighter to the middle, held in a darker rim."""
    pal = [(118, 8, 6), (146, 14, 10), (176, 22, 16), (226, 48, 34)]
    if not on:
        return [[mul(c, .42) for c in r] for r in tones(pal, (20, 34, 30, 16), field(402, 2, 2))]
    f = field(401, 2, 2, .5)
    near = [[f[y][x] - .055 * max(abs(x - 7.5), abs(y - 7.5)) for x in range(S)] for y in range(S)]
    px = tones(pal, (22, 34, 30, 14), near)
    for i in range(S):
        px[15][i] = px[i][15] = mul(pal[0], .8)
        px[0][i] = px[i][0] = pal[1]
    return px


def spark_lamp(on):
    """Panes set cornerwise in a crossed frame."""
    glass = [(240, 176, 88), (255, 206, 122), (255, 230, 164), (255, 248, 214)] if on else \
        [(66, 40, 24), (88, 54, 30), (112, 70, 38), (138, 92, 54)]
    lead, rim = ((150, 98, 52), (110, 72, 42)) if on else ((44, 28, 18), (54, 36, 24))
    f = field(404, 2, 2, .3)
    px = [[None] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            a, b = (x + y + 1) % 8, (x - y) % 8
            far = min(a, 8 - a, b, 8 - b)
            px[y][x] = lead if far == 0 else glass[min(3, far - 1 + (f[y][x] > .5))]
    for i in range(S):
        for a, b in ((0, i), (15, i), (i, 0), (i, 15)):
            px[a][b] = rim
    return px


def keg(top):
    """A keg of blasting powder: red sticks bundled upright, a pale paper band round them with its name; its
    top shows the sticks' ends and the wicks."""
    red = [(126, 24, 18), (176, 40, 28), (206, 58, 40), (232, 96, 72)]
    px = [[red[(2, 3, 2, 1)[x % 4]] for x in range(S)] for _ in range(S)]
    f = field(410, 1, 4, .4)
    for y in range(S):
        for x in range(S):
            px[y][x] = mul(red[0], .8) if x % 4 == 3 else mul(px[y][x], .9 + .2 * f[y][x])
    if top:
        for y in range(S):
            for x in range(S):
                i, j = x % 4, y % 4
                px[y][x] = mul(red[0], .62) if i == 3 or j == 3 else red[3 if i == 0 and j == 0 else 1 if i + j > 2 else 2]
                if i == j == 1:
                    px[y][x] = (64, 58, 56)
        for x, y in ((6, 5), (7, 6), (8, 7), (9, 8), (8, 9), (7, 9), (6, 10)):
            px[y][x] = (214, 206, 188) if (x + y) % 2 else (150, 142, 126)
        return px
    for x in range(S):
        px[0][x], px[15][x] = mul(px[0][x], 1.15), mul(px[15][x], .7)
        for y in range(5, 11):
            px[y][x] = (236, 232, 222) if y < 10 else (196, 190, 178)
        px[4][x] = mul(px[4][x], .8)
    for x0, rows in ((1, ("#..#", "#.#.", "##..", "#..#")), (6, ("###", "##.", "#..", "###")), (11, ("###.", "#...", "#.##", "###."))):
        for y, r in enumerate(rows):
            for x, c in enumerate(r):
                if c == "#":
                    px[6 + y][x0 + x] = (38, 34, 36)
    return px


def gourd(kind):
    ribs_at = (0, 5, 10, 15)
    pal = RIND if kind.startswith("melon") else GOURD
    px = tones(pal, (18, 32, 34, 16), field(420 + len(kind), 1, 6, .15))
    if kind.endswith("top"):
        for y in range(S):
            for x in range(S):
                dx, dy = x - 7.5, y - 7.5
                if abs(abs(dx) - abs(dy)) < .8 or abs(dx) < .8 or abs(dy) < .8:
                    px[y][x] = mul(px[y][x], .8)
        for y in range(6, 10):
            for x in range(6, 10):
                px[y][x] = (96, 112, 44) if (x + y) % 3 else (122, 138, 60)
        return px
    for y in range(S):
        for x in range(S):
            if x in ribs_at:
                px[y][x] = mul(pal[0], .8)
            elif x - 1 in ribs_at:
                px[y][x] = pal[3]
    if kind == "melon_side":
        for y in range(S):
            for x in range(S):
                if (x * 5 + y * 3 + (y // 4) * 2) % 11 == 0:
                    px[y][x] = (170, 194, 92)
    if kind == "jack":                            # our own face: round eyes, a crooked grin
        lit, core = (255, 196, 70), (255, 240, 160)
        for y, r in enumerate(["................", "................", "................", "...##......##...", "..####....####..",
                               "..####....####..", "...##......##...", "................", ".......##.......", "................",
                               ".#...........##.", ".##.##...##.##..", "..##.#####.##...", "....##.##.##....", "................"]):
            for x, c in enumerate(r):
                if c == "#":
                    px[y][x] = core if y in (4, 5, 12) else lit
    return px


def toad_cap():
    """A red cap with a few pale warts, no two alike."""
    px = tones([(176, 34, 32), (192, 42, 40), (204, 50, 47), (216, 62, 58)], (16, 36, 34, 14), field(480, 3, 2, .3))
    for x, y, w, h in ((2, 2, 2, 2), (10, 1, 2, 1), (6, 7, 2, 2), (13, 9, 2, 2), (3, 12, 2, 2), (9, 13, 1, 1)):
        for j in range(h):
            for i in range(w):
                px[y + j][x + i] = (232, 214, 206) if i + j < 2 else (210, 186, 178)
    return px


def glowrock():
    """Bright lumps in dull rock."""
    px = tones([(112, 72, 34), (142, 96, 46), (176, 124, 60), (204, 152, 78)], (24, 34, 28, 14), field(434, 2, 2, .4))
    for x, y in ((2, 1), (9, 0), (13, 4), (5, 4), (8, 8), (1, 7), (13, 10), (3, 12), (9, 13)):
        for i, j, c in ((0, 0, (255, 244, 196)), (1, 0, (255, 224, 136)), (0, 1, (250, 206, 112)), (1, 1, (228, 170, 78)), (2, 0, (236, 184, 92)), (-1, 1, (214, 156, 72))):
            px[(y + j) % S][(x + i) % S] = c
    return px


def polished(pal=STONE, seed=436):
    px = tones(pal, (14, 32, 38, 16), field(seed, 5, 3, .15) if pal is STONE else field(seed, 2, 2, .5))
    for i in range(S):
        px[0][i] = px[i][0] = mul(pal[3], 1.06)
        px[15][i] = px[i][15] = mul(pal[0], .82)
    return px


def piston(body):
    if body:
        px = stones(COBBLE, 87, 3)
        for y in range(S):
            for x in range(S):
                if y < 4:
                    px[y][x] = PLANK[1 + (x * 3 + y) % 3] if y else PLANK[3]
                elif y == 4:
                    px[y][x] = (58, 56, 56)
        return px
    px = boards(PLANK, 41, (112, 86, 50))
    for i in range(S):
        px[0][i] = px[i][0] = px[15][i] = px[i][15] = (112, 86, 50)
    for a, b in ((2, 2), (2, 13), (13, 2), (13, 13)):
        px[a][b] = (196, 196, 200)
    return px


def slimed():
    """The piston's face with a pat of slime on it."""
    px, goo = piston(False), tones([(86, 148, 62), (104, 172, 76), (128, 196, 96), (160, 220, 126)], (20, 32, 32, 16), field(477, 3, 3))
    for y in range(S):
        for x in range(S):
            a, b = abs(x - 7.5), abs(y - 7.5)
            wide = 5.8 + (((x * 5 + y * 3) // 4) % 3) * .7
            if a * a + b * b < wide * wide:
                px[y][x] = goo[y][x] if (a + 1) ** 2 + (b + 1) ** 2 < (wide + 1) ** 2 else mul(goo[y][x], .78)
    return px


def slime():
    """Slime: clear green with a faint darker lump inside."""
    px = tones([(104, 172, 88), (112, 182, 94), (120, 192, 102)], (30, 42, 28), field(530, 4, 3, .2))
    for y in range(S):
        for x in range(S):
            if x in (0, 15) or y in (0, 15):
                px[y][x] = (96, 160, 82)
            elif 4 <= x < 12 and 4 <= y < 12:
                px[y][x] = mul(px[y][x], .9 if x in (4, 11) or y in (4, 11) else .95)
    for x, y in ((2, 2), (3, 2), (2, 3)):
        px[y][x] = (150, 214, 130)
    return px


def cloth(pal, seed):
    return tones(pal, (16, 32, 34, 18), field(seed, 2, 2, .7))


BARKS["dark"] = trunk(DARKBARK, 440, (26, 18, 10))
BARKS["ember"] = trunk(EMBERBARK, 441, (46, 12, 26))
EMBER_PX = tones(EMBERROCK, (18, 32, 32, 18), field(442, 2, 2, .7))
MOULD_PX = tones(MOULD, (16, 34, 34, 16), field(443, 2, 1, .6))
EMBERMOSS_PX = dappled(EMBERMOSS, 444, [(88, 24, 26), (190, 74, 50)], 9)
GLOWMOSS_PX = dappled(GLOWMOSS, 164, [(118, 64, 52), (110, 198, 172)], 9)


# --- 2.5: under the ground ---
SLATE_PX = rock(SLATE, 86, (22, 30, 30, 18))
BEDROCK = [(34, 34, 36), (62, 62, 64), (96, 96, 98), (146, 146, 148)]
DRIP = [(104, 80, 66), (122, 96, 80), (138, 110, 92), (156, 128, 108)]
MOSSY = [(70, 88, 36), (84, 104, 42), (98, 120, 48), (116, 138, 58)]
GEODE = [(96, 68, 156), (124, 90, 188), (152, 116, 212), (196, 166, 242)]
TUFF = [(86, 88, 80), (100, 102, 94), (114, 116, 107), (132, 134, 124)]
CORAL = [[(36, 62, 168), (52, 88, 208), (76, 116, 230), (118, 156, 246)], [(176, 58, 124), (214, 86, 158), (234, 116, 180), (250, 164, 212)],
         [(116, 28, 124), (150, 44, 160), (178, 66, 188), (212, 112, 220)], [(142, 22, 32), (184, 34, 44), (212, 58, 62), (236, 104, 98)],
         [(184, 148, 24), (216, 184, 38), (238, 210, 62), (252, 236, 122)]]


def coral_block(k):
    """Coral: soft rounded knobs close together, one colour each."""
    c = CORAL[k]
    if k == 1:                                  # (this one winds about like a brain)
        f = field(641, 2, 2, .2)
        px = [[c[1] for _ in range(S)] for _ in range(S)]
        for y in range(S):
            for x in range(S):
                v = math.sin(x * math.pi / 4 + 2.4 * math.sin(y * math.pi / 8)) + math.cos(y * math.pi / 4 + 1.7 * math.sin(x * math.pi / 8)) + (f[y][x] - .5)
                px[y][x] = c[3] if v > .9 else c[2] if v > .15 else c[1] if v > -.55 else c[0]
        return px
    px = stones([c[0], mul(c[1], .94), c[1], c[2]], 640 + k, 5, mul(c[0], 1.04))
    rnd = random.Random(660 + k)
    for _ in range(9):
        px[rnd.randrange(S)][rnd.randrange(S)] = c[3]
    return px


# the metal above umbrite, in its rock: dark, ringed, a little violet, with bright rims
EMBERITE = [(52, 40, 42), (70, 54, 54), (90, 70, 66), (120, 94, 82)]


def emberite_ore():
    px = tones(EMBERITE, (24, 34, 28, 14), field(680, 4, 1, .3))
    for cx, cy, r in ((4, 5, 3), (11, 4, 2), (10, 11, 3), (3, 13, 2)):      # rings, like a cut through coiled scrap
        for y in range(S):
            for x in range(S):
                dx, dy = (x - cx + 8) % S - 8, (y - cy + 8) % S - 8
                d = round((dx * dx + dy * dy) ** .5)
                if d == r:
                    px[y][x] = (152, 118, 98) if dx + dy < 0 else (40, 30, 34)
                elif d == r - 2 and r > 2:
                    px[y][x] = (184, 146, 116) if dx + dy <= 0 else (104, 70, 62)
    return px


# the temples in the sea
SEASTONE = [(70, 122, 112), (90, 146, 132), (112, 168, 150), (146, 196, 174)]
SEABRICK = [(78, 142, 130), (94, 162, 148), (112, 180, 164), (142, 204, 188)]
SEADARK = [(42, 76, 64), (48, 86, 73), (55, 96, 82), (68, 114, 98)]


def sea_stone():
    """Rough blue-green stone in small lumps."""
    px = stones([mul(SEASTONE[0], 1.08), SEASTONE[1], SEASTONE[2], SEASTONE[3]], 690, 4, (72, 132, 120))
    rnd = random.Random(691)
    for _ in range(10):
        x, y = rnd.randrange(S), rnd.randrange(S)
        px[y][x] = (128, 176, 168)
    return px


def watcher_side():
    """An observer's flank: dark level ribs between lighter rims."""
    px = tones([(50, 49, 50), (58, 57, 58), (68, 66, 66)], (34, 40, 26), field(622, 5, 1, .2))
    for x in range(S):
        for y in (0, 1, 14, 15):
            px[y][x] = (112, 110, 109) if y in (0, 14) else (78, 76, 76)
        for y in (4, 8, 11):
            px[y][x] = (38, 37, 38)
            px[y + 1][x] = (88, 86, 86)
    for y in range(2, 14):
        px[y][0] = px[y][15] = (96, 94, 94)
    return px


def sea_tiles():
    """Dark sea stone cut into small square studs."""
    px = [[None] * S for _ in range(S)]
    f = field(694, 2, 2, .6)
    for y in range(S):
        for x in range(S):
            i, j = x % 4, y % 4
            px[y][x] = mul(SEADARK[0], .8) if i == 3 or j == 3 else SEADARK[3] if i == 0 or j == 0 else mul(SEADARK[1 + (f[y][x] > .5)], 1.06)
    return px


def sea_lamp():
    """A bright round light, softer towards the edge, in a frame of sea stone."""
    f = field(692, 2, 2, .4)
    px = []
    for y in range(S):
        row = []
        for x in range(S):
            d = math.hypot(x - 7.5, y - 7.5) + (f[y][x] - .5) * 1.6
            edge = x in (0, 15) or y in (0, 15)
            row.append((98, 142, 132) if edge and (x + y) % 3 else (132, 176, 164) if edge else (252, 254, 246) if d < 3.6 else (226, 240, 230) if d < 5.6
                       else (190, 218, 208) if d < 7.4 else (154, 192, 182))
        px.append(row)
    return px


MURK = [(6, 18, 24), (10, 28, 36), (14, 38, 48), (18, 50, 62)]
MURKLIT = [(28, 104, 116), (40, 150, 158), (74, 206, 206)]


def bedrock():
    """Black and pale rock run together, nothing even about it."""
    a, b = field(500, 3, 2, .25), field(501, 5, 1, .2)
    return tones(BEDROCK, (28, 34, 24, 14), [[a[y][x] * .7 + b[y][x] * .5 for x in range(S)] for y in range(S)])


def dripstone():
    """Brown stone laid down by water: wavy level bands."""
    f = field(503, 4, 2, .5)
    return tones(DRIP, (18, 32, 32, 18), [[f[y][x] + .09 * math.sin((y + 1.6 * math.sin(x * math.pi / 8)) * math.pi / 4)
                                            for x in range(S)] for y in range(S)])


def geode():
    """Violet crystal: flat faces that meet at slants, each lit its own way."""
    rnd = random.Random(505)
    pts = [(rnd.uniform(0, S), rnd.uniform(0, S), rnd.choice([0, 1, 1, 2])) for _ in range(9)]
    px = [[None] * S for _ in range(S)]
    for y in range(S):
        for x in range(S):
            def d(p):
                dx, dy = (x + .5 - p[0] + 8) % S - 8, (y + .5 - p[1] + 8) % S - 8
                return abs(dx + dy * .5) + abs(dy - dx * .3) * .8
            near = sorted(pts, key=d)
            k = near[0][2]
            dx, dy = (x + .5 - near[0][0] + 8) % S - 8, (y + .5 - near[0][1] + 8) % S - 8
            k += (dx + dy < -2.4) - (dx + dy > 3)
            if d(near[1]) - d(near[0]) < .9:
                k = 3 if dx + dy < 0 else 0
            px[y][x] = GEODE[max(0, min(3, k))]
    return px


def cage():
    """A cage of thin dark bars with nothing but the dark behind them."""
    px = tones([(10, 14, 22), (15, 21, 31), (22, 30, 42)], (40, 40, 20), field(520, 2, 2, .5))
    for y in range(S):
        for x in range(S):
            bar, rail = x % 5 == 0, y % 5 == 0
            if bar or rail:
                px[y][x] = (66, 78, 94) if bar and rail else (42, 53, 69) if (x + y) % 3 else (52, 64, 82)
            if x in (0, 15) or y in (0, 15):
                px[y][x] = (38, 48, 62) if (x + y) % 2 else (56, 68, 84)
    return px


def murk(seed=507, specks=9):
    px = tones(MURK, (24, 34, 28, 14), field(seed, 3, 3, .3))
    rnd = random.Random(seed + 1)
    for _ in range(specks):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for k in range(rnd.choice([1, 2, 3])):
            px[y][x] = MURKLIT[rnd.choice([0, 0, 1, 2])]
            x, y = (x + rnd.choice([-1, 0, 1])) % S, (y + rnd.choice([0, 1])) % S
    return px


def murk_horn(top):
    """What cries out when it hears you: pale bone that stands up in points round a dark throat."""
    px = murk(509, 5)
    pale = [(150, 154, 128), (190, 192, 168), (216, 217, 196)]
    if top:
        for y in range(S):
            for x in range(S):
                d, r = math.hypot(x - 7.5, y - 7.5), max(abs(x - 7.5), abs(y - 7.5))
                lobe = 5.6 + .9 * math.cos(4 * math.atan2(y - 7.5, x - 7.5))
                if d > lobe and r < 7.6:
                    px[y][x] = pale[2 if d - lobe < 1 else 1 if (x * 3 + y) % 4 else 0]
                elif d <= lobe:
                    px[y][x] = (30, 78, 86) if 2.2 < d < 3.2 else (5, 14, 20) if d < 4.6 else (18, 42, 50)
        return px
    for x in range(S):
        k = abs(x - 7.5)
        high = int(1 + k * .55) if k > 2 else 5                      # (two horns, and the gap between)
        for y in range(8):
            px[y][x] = (4, 12, 17) if y < high else pale[2 if y == high else 1 if (x + y * 2) % 4 else 0]
        if k < 3:
            px[6][x] = MURKLIT[0]
    return px


def stone_bricks():
    """Dressed stone: one long block over two halves, the edges worn."""
    return slab_bricks([mul(c, .97) for c in STONE], 611, mul(STONE[0], .66), 8, 16)


def pale_stone():
    """The World's End: pale yellow rock, pitted all over."""
    px = tones([(206, 208, 148), (216, 218, 158), (224, 226, 168), (232, 234, 180)], (14, 32, 38, 16), field(612, 3, 2, .5))
    rnd = random.Random(613)
    for _ in range(9):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for i, (dx, dy) in enumerate(((0, 0), (1, 0), (0, 1), (-1, 1))[:rnd.choice([2, 3, 4])]):
            px[(y + dy) % S][(x + dx) % S] = (186, 186, 126) if i else (172, 170, 112)
        px[(y + 2) % S][x] = (240, 241, 196)
    return px


def violet():
    """Violet bricks of the towers there: four to a block, a light upper edge on each."""
    pal = [(150, 106, 150), (164, 118, 164), (174, 128, 174), (188, 144, 187)]
    return slab_bricks(pal, 614, (122, 84, 124), 8, 8)


TEX = {
    "grass_top": GRASS_PX, "grass_side": over(DIRT_PX, GRASS_PX, 13), "dirt": DIRT_PX,
    "stone": STONE_PX, "sand": tones(SAND, (12, 30, 40, 18), field(4, 2, 1, .6)),
    "log_side": BARKS["log"], "log_top": cut_end(BARKS["log"], RINGS),
    "leaves": canopy(LEAF, 31), "planks": boards(PLANK, 41, (112, 86, 50)),
    "water": tones(WATER, (20, 34, 32, 14), field(5, 5, 2, .12)),
    "coal_ore": ore(COAL, 6), "amber_ore": ore(AMBER, 7),
    "gravel": tones(GRAVEL, (14, 26, 34, 26), field(80, 2, 2, .8)),
    "clay": tones(CLAY, (15, 35, 35, 15), field(81, 5, 2, .15)),
    "sandstone": dressed(SANDSTONE, 82), "sandstone_top": tones(SANDSTONE, (6, 24, 46, 24), field(83, 4, 2, .3)),
    "snow": SNOW_PX, "snow_side": over(DIRT_PX, SNOW_PX, 85), "ice": frozen(ICE, 60, (206, 228, 252), 4),
    "slate": rock(SLATE, 86, (22, 30, 30, 18)), "cobble": stones(COBBLE, 87, 3, (80, 80, 82)),
    "bricks": slab_bricks(BRICK, 88, MORTAR),
    "mossy_bricks": slab_bricks(BRICK, 88, MORTAR, moss=MOSS), "needles": canopy(NEEDLE, 51),
    "iron_ore": ore(IRON, 89), "copper_ore": ore(COPPER, 90, second=VERDIGRIS),
    "crystal_ore": ore(CRYSTAL, 71, rock(SLATE, 86, (22, 30, 30, 18))),
    # part A: new blocks; new textures go last so older numbers stay
    "mud": tones(MUD, (18, 34, 32, 16), field(100, 4, 2, .2)), "peat": soil(PEAT, 102, [(112, 88, 60)]),
    "dry_grass_top": DRY_PX, "dry_grass_side": over(DIRT_PX, DRY_PX, 105),
    "red_sand": tones(REDSAND, (12, 30, 40, 18), field(106, 2, 1, .6)),
    "scree": stones(SCREE, 108, 4),
    "packed_snow": rock(PACKSNOW, 110), "packed_ice": frozen(PACKICE, 112, (176, 204, 250), 5),
    "chalk": tones(CHALK, (12, 26, 38, 24), field(114, 3, 3, .3)),
    "red_rock": tones(REDROCK, (14, 36, 36, 14), field(116, 6, 1, .1)),
    "ochre_rock": tones(OCHRE, (14, 36, 36, 14), field(118, 6, 1, .1)),
    "cream_rock": tones(CREAM, (14, 36, 36, 14), field(120, 6, 1, .1)),
    "basalt_side": tones(BASALT, (20, 32, 30, 18), field(122, 1, 7, .12)),
    "basalt_top": basalt_end(),
    "marble": polished([(158, 158, 160), (182, 182, 184), (202, 202, 203), (224, 224, 224)], 126),
    "flint": nodules(tones(CHALK, (12, 26, 38, 24), field(114, 3, 3, .3)), 128,
                     [(52, 54, 60), (70, 72, 80), (86, 88, 96)]),
    "pale_log_side": BARKS["pale"], "pale_log_top": cut_end(BARKS["pale"], [(178, 158, 108), (198, 178, 124), (214, 194, 142)]),
    "pale_leaves": canopy(PALELEAF, 132),
    "savanna_log_side": BARKS["savanna"],
    "savanna_log_top": cut_end(BARKS["savanna"], [(148, 80, 44), (170, 94, 52), (190, 110, 64)]),
    "savanna_leaves": canopy(SAVLEAF, 136),
    "rain_log_side": BARKS["rain"], "rain_log_top": cut_end(BARKS["rain"], [(136, 100, 70), (158, 118, 84), (178, 136, 98)]),
    "rain_leaves": canopy(RAINLEAF, 140), "amber_leaves": canopy(AMBERLEAF, 142),
    "rust_leaves": canopy(RUSTLEAF, 144),
    "reeds_side": stalks(REED, 146), "reeds_top": tufts(REED, 148),
    "berry_bush": canopy(LEAF, 150, [(196, 32, 44), (244, 120, 120), (132, 18, 34)]),
    "thorn_side": ribs(THORN, 152), "thorn_top": rib_top(THORN),
    "glass": pane(), "clay_tiles": slab_bricks(TILE, 156, (172, 154, 142), 4, 8), "lantern": lamp(),
    "chest_side": chest_face(False), "chest_top": chest_face(True),
    # part F: the Netherglow
    "cinder": porous(CINDER, 160), "gloam": tones(GLOAM, (18, 32, 32, 18), field(162, 2, 3, .3)),
    "glow_moss": GLOWMOSS_PX,
    "glow_moss_side": over(EMBER_PX, GLOWMOSS_PX, 166),
    "stalk_side": veined(STALK, [(24, 92, 92), (38, 134, 128), (74, 176, 160)], 168),
    "stalk_top": cut_end(veined(STALK, [(24, 92, 92), (38, 134, 128), (74, 176, 160)], 168), [(38, 92, 94), (50, 112, 110), (64, 132, 126)]),
    "cap_top": knotted([(16, 98, 104), (22, 114, 118), (30, 130, 130), (46, 152, 146)], 170), "cap_under": knotted([(14, 88, 94), (20, 104, 108), (27, 118, 120), (40, 138, 134)], 171), "glowwater": ripple(GLOWWATER, 172),
    "bone_side": bone_side(174), "bone_top": bone_end(),
    "rift_stone": faceted(RIFT, 176),
    "umbrite_ore": ore(UMBRITE, 178, tones(GLOAM, (18, 32, 32, 18), field(162, 2, 3, .3))),
    "ruin_bricks": powder_bricks(180),
    # villages
    "path_top": tones(PATH, (16, 34, 34, 16), field(190, 2, 2, .7)), "wheat": stalks(WHEATEAR, 194),
    "hay_side": hay(False), "hay_top": hay(True),
    "dark_planks": boards(DARKPLANK, 41, (40, 24, 10)), "savanna_planks": boards(SAVPLANK, 41, (116, 60, 34)),
    "door": door(False), "door_top": door(True), "bookshelf": shelf(),
    "workbench_top": bench(True), "workbench_side": bench(False), "furnace": furnace(), "bell": bell(),
    "plaster": tones(PLASTER, (12, 34, 38, 16), field(196, 3, 3, .3)), "awning": awning(),
    # 2.0
    "furnace_lit": furnace_lit(), "soil": tilled(False), "wet_soil": tilled(True),
    "wool": tones([(206, 204, 198), (222, 221, 216), (234, 233, 229), (244, 244, 241)], (16, 32, 34, 18), field(320, 2, 2, .7)),
    "rune_top": rune(True), "rune_side": rune(False),
    # 3.0
    "obsidian": tones(OBSIDIAN, (32, 34, 24, 10), field(450, 3, 2, .2)), "spark_ore": ore(SPARK, 451), "spark_block": spark_block(),
    "wire_off": spark_block(False), "lamp": spark_lamp(False), "lamp_lit": spark_lamp(True),
    "keg_side": keg(False), "keg_top": keg(True), "gold_ore": ore(GOLDEN, 452),
    "pale_planks": boards(PALEPLANK, 41, (140, 124, 82)), "rain_planks": boards(RAINPLANK, 41, (102, 70, 48)),
    "iron_block": metal([(196, 196, 198), (212, 212, 214), (226, 226, 228), (246, 246, 247)], 453),
    "gold_block": metal([(224, 168, 40), (240, 192, 56), (250, 212, 80), (255, 240, 150)], 454),
    "coal_block": tones([(16, 16, 18), (22, 22, 25), (30, 30, 33), (46, 46, 50)], (26, 36, 26, 12), field(455, 4, 3, .1)),
    "crystal_block": gem_block([(140, 94, 210), (166, 118, 232), (190, 146, 246), (228, 202, 255)]),
    "ember_rock": EMBER_PX, "ember_bricks": slab_bricks(EMBERBRICK, 457, (22, 10, 13), 4, 8), "glowrock": glowrock(),
    "lava": tones(LAVA, (20, 34, 30, 16), field(458, 4, 3, .1)), "ash_sand": soil(ASHSAND, 459, [(48, 36, 28)]), "quartz_ore": ore(WHITEQ[::-1], 460, EMBER_PX),
    "quartz": tones(WHITEQ, (10, 26, 40, 24), field(461, 5, 2, .15)),
    "blossom_leaves": canopy(BLOSSOM, 462, [(104, 142, 58), (128, 168, 76), (82, 116, 46)]), "dark_leaves": canopy(DARKLEAF, 463),
    "dark_log_side": BARKS["dark"], "dark_log_top": cut_end(BARKS["dark"], [(72, 50, 28), (88, 62, 36), (104, 76, 46)]),
    "pumpkin_side": gourd("pumpkin"), "pumpkin_top": gourd("pumpkin_top"), "jack": gourd("jack"),
    "melon_side": gourd("melon_side"), "melon_top": gourd("melon_top"),
    "toad_cap": toad_cap(), "toad_stem": bone_side(464, STEMWHITE, (182, 174, 158)),
    "mould_top": MOULD_PX, "mould_side": over(DIRT_PX, MOULD_PX, 465),
    "red_wool": cloth([(138, 26, 24), (154, 34, 30), (168, 42, 38), (184, 56, 50)], 470),
    "blue_wool": cloth([(38, 48, 132), (46, 58, 148), (56, 70, 164), (72, 88, 180)], 471),
    "yellow_wool": cloth([(214, 164, 28), (230, 182, 40), (242, 198, 56), (250, 214, 84)], 472),
    "green_wool": cloth([(70, 92, 20), (82, 108, 26), (96, 124, 34), (112, 140, 46)], 473),
    "black_wool": cloth([(18, 18, 22), (24, 24, 29), (31, 31, 37), (42, 42, 49)], 474),
    "ember_moss": EMBERMOSS_PX, "ember_moss_side": over(EMBER_PX, EMBERMOSS_PX, 475),
    "ember_stalk": veined(EMBERBARK, [(58, 10, 20), (136, 24, 34), (172, 44, 48)], 477), "ember_cap": knotted(EMBERCAP, 476),
    "polished": polished(), "piston_side": piston(True), "piston_face": piston(False),
    "sticky_face": slimed(),
    # 2.5
    "bedrock": bedrock(), "cobbled_slate": stones([(58, 58, 64), (74, 74, 80), (90, 90, 96), (114, 114, 119)], 510, 3, (44, 44, 49)),
    "slate_bricks": slab_bricks([(62, 62, 68), (72, 72, 78), (82, 82, 88), (94, 94, 100)], 511, (38, 38, 43)),
    "slate_tiles": slab_bricks([(44, 44, 49), (52, 52, 57), (60, 60, 65), (70, 70, 75)], 512, (28, 28, 32), 8, 8),
    "slate_coal": ore([(66, 66, 70), (34, 34, 37), (18, 18, 21)], 6, SLATE_PX), "slate_iron": ore(IRON, 89, SLATE_PX),
    "slate_copper": ore(COPPER, 90, SLATE_PX, VERDIGRIS), "slate_gold": ore(GOLDEN, 452, SLATE_PX),
    "slate_spark": ore(SPARK, 451, SLATE_PX), "slate_amber": ore(AMBER, 7, SLATE_PX),
    "dripstone": dripstone(), "moss": tones(MOSSY, (16, 34, 34, 16), field(504, 3, 2, .5)), "geode": geode(),
    "tuff": tones(TUFF, (18, 32, 32, 18), field(506, 2, 2, .6)), "cage": cage(), "murk": murk(),
    "murk_horn": murk_horn(False), "murk_horn_top": murk_horn(True),
    # 2.6
    "slime": slime(),
    # 2.7
    "stone_bricks": stone_bricks(), "pale_stone": pale_stone(), "violet": violet(), "void": [[(24, 16, 33)] * S for _ in range(S)],
    # 3.0
    "anvil": tones([(54, 54, 54), (64, 64, 64), (72, 72, 72), (84, 84, 84)], (18, 34, 32, 16), field(620, 3, 2, .4)),
    "hopper": tones([(52, 52, 53), (60, 60, 61), (67, 67, 68), (78, 78, 79)], (18, 34, 32, 16), field(621, 6, 1, .2)),
    "observer": watcher_side(),
    "coral_0": coral_block(0), "coral_1": coral_block(1), "coral_2": coral_block(2), "coral_3": coral_block(3), "coral_4": coral_block(4),
    "emberite_ore": emberite_ore(), "sea_stone": sea_stone(), "sea_bricks": slab_bricks(SEABRICK, 693, (60, 112, 106), 8, 8),
    "sea_dark": sea_tiles(), "sea_lamp": sea_lamp(),
    # 3.1
    "tuff_bricks": slab_bricks([(92, 94, 86), (104, 106, 98), (116, 118, 108), (128, 130, 120)], 741, (66, 68, 62)),
}
ORDER = list(TEX)


def texture(name):
    img = QImage(S, S, QImage.Format_RGB32)
    for y, row in enumerate(TEX[name]):
        for x, c in enumerate(row):
            img.setPixelColor(x, y, QColor(*rgb565(c)))
    return img


def atlas():
    img = QImage(S * len(ORDER), S, QImage.Format_RGB32)
    p = QPainter(img)
    for i, n in enumerate(ORDER):
        p.drawImage(i * S, 0, texture(n))
    p.end()
    return img


# --- a sample world: hills, a pond with a sandy shore, two trees, a cut showing ore ---
SEA = 6


def world(seed=4):
    rnd = random.Random(seed)
    W = 28
    blocks = {}

    def h(x, z):
        return int(8 + 2.4 * math.sin(x * 0.32) + 2.0 * math.cos(z * 0.27 + 1)
                   + 1.2 * math.sin((x + z) * 0.5))
    for x in range(W):
        for z in range(W):
            d2 = (x - 8) ** 2 + (z - 19) ** 2
            top = h(x, z)
            if d2 < 16:
                top = min(top, SEA - 2)
            elif d2 < 30:
                top = min(top, SEA)
            for y in range(top + 1):
                if y == top:
                    b = "sand" if d2 < 30 else "grass"
                elif y > top - 3:
                    b = "sand" if d2 < 30 else "dirt"
                else:
                    b = rnd.choice(["stone"] * 9 + ["coal_ore", "amber_ore"])
                blocks[(x, y, z)] = b
            for y in range(top + 1, SEA):
                blocks[(x, y, z)] = "water"
    for tx, tz in [(17, 12), (23, 21), (5, 13)]:
        base = max(y for (x, y, z) in blocks if x == tx and z == tz) + 1
        for y in range(base, base + 4):
            blocks[(tx, y, tz)] = "log"
        for dy, r in ((2, 2), (3, 2), (4, 1), (5, 0)):
            for dx in range(-r, r + 1):
                for dz in range(-r, r + 1):
                    if r == 2 and abs(dx) == 2 and abs(dz) == 2:
                        continue        # round off the corners
                    blocks.setdefault((tx + dx, base + dy, tz + dz), "leaves")
    # a cut into the hill so stone and ore show
    for x in range(10, 16):
        for z in range(2, 8):
            top = max(y for (xx, y, zz) in blocks if xx == x and zz == z)
            for y in range(1 + (z - 2), top + 1):
                blocks.pop((x, y, z), None)
    return blocks


FACES = {  # name, normal, corners (unit cube), light
    "top": ((0, 1, 0), [(0, 1, 0), (1, 1, 0), (1, 1, 1), (0, 1, 1)], 1.00),
    "bottom": ((0, -1, 0), [(0, 0, 1), (1, 0, 1), (1, 0, 0), (0, 0, 0)], 0.55),
    "north": ((0, 0, -1), [(1, 1, 0), (0, 1, 0), (0, 0, 0), (1, 0, 0)], 0.80),
    "south": ((0, 0, 1), [(0, 1, 1), (1, 1, 1), (1, 0, 1), (0, 0, 1)], 0.80),
    "west": ((-1, 0, 0), [(0, 1, 0), (0, 1, 1), (0, 0, 1), (0, 0, 0)], 0.68),
    "east": ((1, 0, 0), [(1, 1, 1), (1, 1, 0), (1, 0, 0), (1, 0, 1)], 0.68),
}


def tex_for(block, face):
    if block == "grass":
        return {"top": "grass_top", "bottom": "dirt"}.get(face, "grass_side")
    if block == "log":
        return "log_top" if face in ("top", "bottom") else "log_side"
    return block


SKY_TOP, SKY_LOW = (110, 160, 235), (190, 215, 245)


def render(blocks, eye, yaw, pitch, w=320, h=240, fov=70, fog=(20, 34)):
    img = QImage(w, h, QImage.Format_RGB32)
    p = QPainter(img)
    for y in range(h):
        t = y / h
        p.setPen(QColor(*rgb565(tuple(int(a + (b - a) * t) for a, b in zip(SKY_TOP, SKY_LOW)))))
        p.drawLine(0, y, w, y)
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    f = (w / 2) / math.tan(math.radians(fov) / 2)

    def cam(v):
        x, y, z = v[0] - eye[0], v[1] - eye[1], v[2] - eye[2]
        x, z = x * cy - z * sy, x * sy + z * cy
        y, z = y * cp - z * sp, y * sp + z * cp
        return x, y, z
    texs = {n: texture(n) for n in TEX}
    faces = []
    for (x, y, z), b in blocks.items():
        for name, (n, corners, light) in FACES.items():
            nb = blocks.get((x + n[0], y + n[1], z + n[2]))
            if nb is not None and (nb != "water" or b == "water"):
                continue
            if b == "water" and name != "top":
                continue
            c = (x + .5, y + .5, z + .5)
            if (c[0] + n[0] * .5 - eye[0]) * n[0] + (c[1] + n[1] * .5 - eye[1]) * n[1] \
                    + (c[2] + n[2] * .5 - eye[2]) * n[2] >= 0:
                continue        # facing away
            pts = [cam((x + a, y + b2, z + c2)) for a, b2, c2 in corners]
            if any(q[2] < 0.3 for q in pts):
                continue
            d = math.dist(c, eye)
            if d > fog[1]:
                continue
            faces.append((d, [QPointF(w / 2 + q[0] * f / q[2], h / 2 - q[1] * f / q[2])
                              for q in pts], tex_for(b, name), light, d))
    faces.sort(key=lambda t: -t[0])
    for _, quad, tex, light, d in faces:
        src = QPolygonF([QPointF(0, 0), QPointF(S, 0), QPointF(S, S), QPointF(0, S)])
        t = QTransform()
        if not QTransform.quadToQuad(src, QPolygonF(quad), t):
            continue
        p.save()
        p.setTransform(t)
        p.drawImage(0, 0, texs[tex])
        fogk = min(1, max(0, (d - fog[0]) / (fog[1] - fog[0])))
        shade = int(255 * (1 - light))
        if shade:
            p.fillRect(0, 0, S, S, QColor(0, 0, 0, int(shade * 0.8)))
        if fogk:
            p.fillRect(0, 0, S, S, QColor(*SKY_LOW, int(255 * fogk)))
        p.restore()
    # HUD: crosshair and an 8-slot hotbar
    p.resetTransform()
    p.setPen(QColor(255, 255, 255))
    p.drawLine(w // 2 - 4, h // 2, w // 2 + 4, h // 2)
    p.drawLine(w // 2, h // 2 - 4, w // 2, h // 2 + 4)
    slots = ["grass_side", "dirt", "stone", "planks", "log_side", "leaves", "sand", "amber_ore"]
    x0 = w // 2 - 8 * 18 // 2
    for i, s in enumerate(slots):
        x = x0 + i * 18
        p.fillRect(x, h - 22, 18, 18, QColor(30, 30, 30, 160))
        p.drawImage(x + 3, h - 19, texs[s].scaled(12, 12))
        if i == 2:
            p.setPen(QColor(255, 244, 200))
            p.drawRect(x, h - 22, 17, 17)
    for i in range(10):
        p.setBrush(QColor(214, 64, 64) if i < 8 else QColor(70, 40, 40))
        p.setPen(Qt.NoPen)
        p.drawEllipse(x0 + i * 9, h - 32, 7, 7)
    p.end()
    return img


def main():
    QGuiApplication(sys.argv)
    a = atlas()
    a.save(str(HERE / "atlas.png"))
    a.scaled(a.width() * 6, a.height() * 6).save(str(HERE / "atlas-6x.png"))
    blocks = world()
    shots = {"scene": ((1.5, 15.0, 1.0), math.radians(42), math.radians(-22)),
             "scene-cliff": ((12.8, 10.5, -4.5), math.radians(4), math.radians(-14)),
             "scene-cut": ((12.9, 13.5, -1.5), math.radians(2), math.radians(-48))}
    for name, (eye, yaw, pitch) in shots.items():
        img = render(blocks, eye, yaw, pitch)
        img.save(str(HERE / f"{name}.png"))
        img.scaled(640, 480).save(str(HERE / f"{name}-2x.png"))
    print("wrote", ", ".join(sorted(p.name for p in HERE.glob("*.png"))))


if __name__ == "__main__":
    main()
