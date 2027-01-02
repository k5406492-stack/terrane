"""The creatures' skins, painted here from nothing: soft patches of a few tones, light above and
dark below, with faces and clothes drawn as letters. No other game's picture is read or traced;
only the way a box is unfolded (tools/pack_creatures.py) is the one packs use, so that a pack can
dress the same creatures. Some keep a shape of their own (the puffcap, the wraith, the stonegrim).

  py art/make_creatures.py              src/creatures.c, .h (what the game draws)
  py art/make_creatures.py --file F     a texture pack's file with them, to look at in the game
  py art/make_creatures.py --sheets DIR the unfolded skins as PNGs"""
import math, os, random, re, struct, sys
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HERE, "tools"))
import pack_creatures as pc


# ---- tones ----

def field(seed, n=64, coarse=3, fine=.55):
    """n x n numbers, 0 to 1: patches some `coarse` dots wide with single dots over them."""
    r = random.Random(seed)
    m = n // coarse + 2
    g = [[r.random() for _ in range(m)] for _ in range(m)]
    out = []
    for y in range(n):
        for x in range(n):
            i, j, a, b = x // coarse, y // coarse, x % coarse / coarse, y % coarse / coarse
            v = (g[j][i] * (1 - a) + g[j][i + 1] * a) * (1 - b) + (g[j + 1][i] * (1 - a) + g[j + 1][i + 1] * a) * b
            out.append(v * (1 - fine) + r.random() * fine)
    rank = sorted(range(n * n), key=out.__getitem__)
    for k, i in enumerate(rank):
        out[i] = k / (n * n)
    return [out[y * n:y * n + n] for y in range(n)]


_fields = {}


def tones(pal, seed, coarse=3, fine=.42, share=(.2, .34, .3, .16)):
    """A painter: pal from dark to light, so much of each."""
    f = _fields.setdefault((seed, coarse, fine), field(seed, 64, coarse, fine))
    steps = [sum(share[:k + 1]) for k in range(len(pal))]

    def paint(side, x, y, w, h, u, v):
        n = f[(v + y) % 64][(u + x) % 64]
        return pal[next((k for k, s in enumerate(steps) if n < s), len(pal) - 1)]
    return paint


def around(c, spread=.13):
    """Four tones round a colour, dark to light, the dark ones a little cooler."""
    out = []
    for k in (-1.5, -.5, .4, 1.2):
        f = 1 + k * spread
        out.append(tuple(max(0, min(255, round(q * f + (k < 0) * (i - 1) * 2))) for i, q in enumerate(c)))
    return out


def fur(c, seed, spread=.1, **k):
    return tones(around(c, spread), seed, **k)


def patches(a, b, seed, share, coarse=6):
    """a with patches of b on it."""
    f = _fields.setdefault((seed, coarse, .06), field(seed, 64, coarse, .06))
    return lambda side, x, y, w, h, u, v: (b if f[(v + y) % 64][(u + x) % 64] < share else a)(side, x, y, w, h, u, v)


def bands(a, b, seed, every=4, slant=0):
    """a with stripes of b across it, broken here and there."""
    f = _fields.setdefault((seed, 2, .5), field(seed, 64, 2, .5))
    return lambda side, x, y, w, h, u, v: (b if (y + x * slant) % every < 1 and f[(v + y) % 64][(u + x) % 64] < .75 else a)(side, x, y, w, h, u, v)


def rows(*parts):
    """(up to this row, painter)...: one below the other."""
    def paint(side, x, y, w, h, u, v):
        for to, p in parts:
            if y < to or side in ("top",):
                return p and p(side, x, y, w, h, u, v)
        return parts[-1][1] and parts[-1][1](side, x, y, w, h, u, v)
    return paint


def sides(default, **by):
    return lambda side, x, y, w, h, u, v: (by[side] if side in by else default) and (by[side] if side in by else default)(side, x, y, w, h, u, v)


def nothing(*_):
    return None


def ragged(p, seed, least=.5):
    """p with its lower edge torn."""
    r = random.Random(seed)
    cut = [r.random() for _ in range(64)]
    return lambda side, x, y, w, h, u, v: None if side in ("front", "back", "left", "right") and y >= h - 1 - 3 * (cut[(u + x) % 64] > least) * cut[(u * 7 + x) % 64] else p(side, x, y, w, h, u, v)


# ---- sheets ----

class Skin:
    """A sheet: base painter, others for some boxes (by where they are unfolded), and marks:
    (box, side, x, y, rows of letters, their colours) put on after the light."""
    def __init__(self, size, base, boxes={}, marks=(), light=1.0, whole=False, under=False):
        self.under = under
        self.size, self.base, self.boxes, self.marks, self.light, self.whole = size, base, boxes, marks, light, whole


def corner(uv, size, side):
    (u, v), (w, h, d) = uv, size
    return {"right": (u, v + d, d, h), "front": (u + d, v + d, w, h), "left": (u + d + w, v + d, d, h), "back": (u + 2 * d + w, v + d, w, h),
            "top": (u + d, v, w, d), "bottom": (u + d + w, v, w, d)}[side]


def lit(c, side, x, y, w, h, lying, much):
    """The light painted in: from above, and a little round the edges."""
    if lying:                                       # on its belly: its front is below, its back above
        down = {"front": 1, "back": 0, "left": 1 - (x + .5) / w, "right": (x + .5) / w}.get(side, (y + .5) / h if side == "top" else .5)
        if side == "left":
            down = 1 - (x + .5) / w
    else:
        down = {"top": -.15, "bottom": 1.25}.get(side, (y + .5) / h)
    f = 1.07 - .2 * down * much
    if side not in ("top", "bottom") and w > 3 and x in (0, w - 1):
        f -= .035 * much
    return tuple(max(0, min(255, round(q * f))) for q in c[:3])


def paint(skin, boxes):
    im = Image.new("RGBA", skin.size)
    px = im.load()
    if skin.whole or skin.under:
        for y in range(im.height):
            for x in range(im.width):
                px[x, y] = tuple(skin.base("front", x, y, im.width, im.height, 0, 0)) + (255,)
    for uv, (size, lying) in boxes.items() if not skin.whole else ():
        p = skin.boxes.get(uv, skin.base)
        for side in ("right", "front", "left", "back", "top", "bottom"):
            X, Y, w, h = corner(uv, size, side)
            for y in range(h):
                for x in range(w):
                    c = p(side, x, y, w, h, X, Y) if p else None
                    if c and X + x < im.width and Y + y < im.height:
                        px[X + x, Y + y] = (c if len(c) == 4 else lit(c, side, x, y, w, h, lying, skin.light) + (255,))
    for uv, side, x0, y0, art, pal in skin.marks:
        X, Y = (uv[0], uv[1]) if side is None else corner(uv, boxes[uv][0], side)[:2]
        for y, row in enumerate(art.split()):
            for x, ch in enumerate(row):
                if ch != ".":
                    c = pal[ch]
                    px[X + x0 + x, Y + y0 + y] = (0, 0, 0, 0) if c is None else tuple(c) + (255,)
    return im


class Sheets:
    """What pack_creatures.Shapes asks a pack for, from the skins below."""
    def __init__(self, skins):
        self.skins, self.boxes, self.done = skins, {}, {}
        record, real = {}, pc.bake

        def bake(tex, uv, at, size, on=(0, 0, 0), turn=0, **k):
            record.setdefault(tex.info.get("name"), {}).setdefault(uv, (size, turn == 90))
            return real(tex, uv, at, size, on, turn, **k)

        def blank(name):
            if name not in skins or name in OVER:
                return None
            im = Image.new("RGBA", skins[name].size, (1, 1, 1, 255))
            im.info["name"] = name
            return im
        pc.bake = bake
        try:
            Creatures(blank)
        finally:
            pc.bake = real
        self.boxes = record
        self.boxes["slime/slime"].update({(32, 0): ((2, 2, 2), False), (32, 4): ((2, 2, 2), False), (32, 8): ((1, 1, 1), False)})
        for n in ("ghast/ghast", "ghast/ghast_shooting"):           # (its arms are in the corner the body leaves)
            self.boxes[n] = {(0, 0): ((16, 16, 16), False)}

    def __call__(self, name):
        if name not in self.skins:
            return None
        if name not in self.done:
            self.done[name] = paint(self.skins[name], self.boxes.get(OVER.get(name, name), {}))
        return self.done[name].copy()


# ---- the skins ----

def hexes(s):
    return [tuple(int(q[i:i + 2], 16) for i in (0, 2, 4)) for q in s.split()]


def letters(s):
    """"k 1a1a1e w ffffff": a colour for each letter."""
    p = s.split()
    return {p[i]: None if p[i + 1] == "-" else tuple(int(p[i + 1][j:j + 2], 16) for j in (0, 2, 4)) for i in range(0, len(p), 2)}


SKINS, OVER = {}, {}


def skin(name, size, base, boxes={}, marks=(), over=None, **k):
    SKINS[name] = Skin(size, base, boxes, marks, **k)
    if over:
        OVER[name] = over


# --- of the fields ---
HOOF = fur((62, 50, 44), 5, .14)
HIDE, WHITE = fur((104, 66, 42), 11, .1), fur((222, 214, 202), 12, .05)
COW = patches(HIDE, WHITE, 13, .3, 5)
skin("cow/cow", (64, 32), COW, {(0, 16): rows((10, COW), (12, HOOF)), (22, 0): fur((206, 198, 180), 14, .08), (52, 0): fur((226, 162, 156), 15, .06),
                                (0, 0): sides(HIDE, top=patches(HIDE, WHITE, 13, .4, 4))},
     [((0, 0), "front", 0, 0, "...ww... ...ww... .e.ww.e. ke.ww.ek ...ww... .mmmmmm. mmnmmnmm .mmppmm.",
       letters("w e6ddd0 e efe8de k 1c1614 m caa79a n 5a3f3a p b48a80"))])
PINK = fur((236, 158, 158), 21, .055)
skin("pig/pig", (64, 32), PINK, {(0, 16): rows((4, PINK), (6, fur((196, 112, 108), 22, .08)))},
     [((0, 0), "front", 0, 0, "........ .d....d. d......d ........ wk....kw c......c c......c", letters("d da8688 k 2a1c20 w fdf6f4 c f0a4a6")),
      ((16, 16), "front", 0, 0, "dddd nddn dddd", letters("d d97f82 n 8c4048"))])
FACE = fur((206, 172, 142), 31, .07)
skin("sheep/sheep", (64, 32), FACE, {(28, 8): fur((228, 216, 204), 32, .05), (0, 16): rows((10, FACE), (12, HOOF))},
     [((0, 0), "front", 0, 0, "tttttt .tttt. k....k w....w ..nn.. ..pp..", letters("t ece7df k 1e1a1c w f8f4ee n b48c78 p d59a94"))])
FLEECE = tones(hexes("d6d4cf e1dfda ebeae6 f4f3f0"), 33, 3, .35)
skin("sheep/sheep_fur", (64, 32), FLEECE, {(0, 0): sides(FLEECE, front=nothing)},
     [((0, 0), "front", 0, 0, "ffffff f....f", letters("f eeece8"))])
DOWN = tones(hexes("d3d6da e4e6e8 f1f2f3 fbfbfb"), 41, 2, .5)
skin("chicken", (64, 32), DOWN, {(14, 0): fur((226, 156, 52), 42, .08), (14, 4): fur((206, 44, 38), 43, .09), (24, 13): bands(DOWN, fur((206, 208, 214), 44, .04), 45, 3),
                                 (26, 0): sides(nothing, top=nothing, bottom=fur((226, 166, 60), 46, .1), front=nothing)},
     [((0, 0), "front", 0, 1, "k..k", letters("k 201c1e")), ((26, 0), "back", 1, 0, "l l l l l", letters("l dfa23c")), ((26, 0), "bottom", 0, 0, "l.l lll .l.", letters("l e0a440"))])
HARE = fur((150, 118, 84), 51, .09)
BELLY = fur((212, 196, 172), 52, .05)
skin("rabbit/brown", (64, 32), HARE, {(52, 6): BELLY, (0, 0): sides(HARE, bottom=BELLY), (32, 9): fur((214, 130, 134), 53, .05)},
     [((32, 0), "front", 0, 1, "k...k w...w .bbb.", letters("k 241a18 w eadfce b d6c6ae")), ((52, 0), "front", 0, 1, ".p .p .p", letters("p d8a49a")),
      ((58, 0), "front", 0, 1, "p. p. p.", letters("p d8a49a"))])


# the same one in the coats of the snow and of the sand
for name, c, belly, eye in (("white", (226, 228, 232), (248, 248, 250), "8c3038"), ("gold", (222, 190, 128), (246, 230, 192), "2a1c16")):
    COAT, UNDER = fur(c, 54, .05), fur(belly, 52, .03)
    skin("rabbit/" + name, (64, 32), COAT, {(52, 6): UNDER, (0, 0): sides(COAT, bottom=UNDER), (32, 9): fur((222, 146, 150), 53, .05)},
         [((32, 0), "front", 0, 1, "k...k w...w .bbb.", letters("k %s w ffffff b %02x%02x%02x" % ((eye,) + belly))), ((52, 0), "front", 0, 1, ".p .p .p", letters("p e6b4b0")),
          ((58, 0), "front", 0, 1, "p. p. p.", letters("p e6b4b0"))])


# --- 3.2: bees, the white bear, frogs, waders ---
HONEYED, UMBER = fur((238, 186, 62), 671, .07), fur((74, 46, 34), 672, .12)


def behind(side, x, y, w, h):
    """How far behind its front a dot of a box lies, in dots."""
    return {"right": w - 1 - x, "left": x, "front": 0, "back": 99}.get(side, h - 1 - y)


def striped(side, x, y, w, h, u, v):
    at = behind(side, x, y, w, h)
    if side == "back" or at in (3, 6, 7, 9):
        return UMBER(side, x, y, w, h, u, v)
    return HONEYED(side, x, y, w, h, u, v)


def dusted(side, x, y, w, h, u, v):
    """With pollen all over its lower half."""
    grain = _fields.setdefault((673, 2, .8), field(673, 64, 2, .8))[(v + y) % 64][(u + x) % 64]
    return (255, 244, 206) if grain < (.34 if y > h // 2 or side == "bottom" else .1) else striped(side, x, y, w, h, u, v)


def gauze(side, x, y, w, h, u, v):
    """A wing: a pale rim, a vein, and holes for what you see through."""
    x, y, w, h = x - 3, y, 6, 5
    if side not in ("top", "bottom") or x < 0 or y >= h or (x == 0 and y in (0, h - 1)):
        return None
    rim = x in (0, w - 1) or y in (0, h - 1)
    return (244, 248, 252) if rim else (206, 220, 232) if (x + y) % 3 == 0 else None


def feeler(side, x, y, w, h, u, v):
    """Bent at its end."""
    return (52, 34, 28) if side in ("left", "right") and (y == 0 or behind(side, x, y, w, h) == 0) else None


for name, coat, eyes in (("bee", striped, "......... .kk.kk. .kb.bk. .kk.kk. ......."), ("bee_nectar", dusted, "......... .kk.kk. .kb.bk. .kk.kk. ......."),
                         ("bee_angry", striped, "..k.k.. .rk.kr. .rr.rr. .rr.rr. .......")):
    skin("bee/" + name, (64, 64), coat, {(26, 7): UMBER, (2, 0): feeler, (2, 3): feeler,
                                         (26, 1): lambda side, x, y, w, h, u, v: (52, 34, 28) if side == "front" and x % 3 == 0 else None, (0, 18): gauze},
         [((0, 0), "front", 0, 1, eyes, letters("k 241c20 b 9fd8e8 r c8322c"))], light=.6)

ICY = tones(hexes("cfd6da dfe4e6 edf0f0 f9f9f7"), 675, 3, .35)
skin("bear/polarbear", (128, 64), ICY, {(50, 22): rows((8, ICY), (10, fur((196, 202, 206), 676, .06))), (50, 40): rows((8, ICY), (10, fur((196, 202, 206), 676, .06)))},
     [((0, 0), "front", 0, 2, ".k...k.", letters("k 1c1a1e")), ((0, 44), "front", 0, 0, ".kkk. .gkg. .ggg.", letters("k 1e1c22 g b8bcc0")),
      ((26, 0), "front", 0, 0, ".. gg", letters("g b4b4b8")), ((50, 22), "front", 0, 9, "k.k.", letters("k 4a4a50")), ((50, 40), "front", 0, 9, "k.k.", letters("k 4a4a50"))])

for name, c, belly, spot in (("temperate_frog", (176, 102, 56), (226, 190, 132), (128, 68, 40)), ("warm_frog", (206, 204, 196), (238, 232, 214), (150, 146, 140))):
    BACK, LOW = patches(fur(c, 681, .08), fur(spot, 682, .1), 683, .2, 3), fur(belly, 684, .05)
    TOES = lambda side, x, y, w, h, u, v, c=c: None if side not in ("top", "bottom") or not (2 <= x <= 5 and 1 <= y <= 5) or (y not in (3, 4) and x % 2) else tuple(q * 4 // 5 for q in c)
    skin("frog/" + name, (48, 48), BACK, {(3, 1): sides(LOW, top=nothing), (0, 13): sides(rows((2, BACK), (3, LOW)), top=BACK, bottom=LOW), **{k: TOES for k in ((2, 32), (18, 32), (18, 40), (2, 40))}},
         [((0, 0), "front", 0, 0, "... kk.", letters("k 1c1816")), ((0, 0), "right", 0, 0, "... .kg", letters("k 1c1816 g d8c86a")), ((0, 5), "front", 0, 0, "... .kk", letters("k 1c1816")),
          ((0, 5), "left", 0, 0, "... gk.", letters("k 1c1816 g d8c86a")), ((0, 13), "front", 0, 1, "..k.k..", letters("k 5a3626"))], light=.7)


def strands(side, x, y, w, h, u, v):
    """Of the sheet only where a strand of its hair lies (pack_creatures.py cuts it out)."""
    return None


for name, c, dark, sole, hair in (("strider", (152, 50, 48), (106, 30, 36), (82, 74, 78), (232, 196, 170)), ("strider_cold", (116, 74, 104), (82, 50, 78), (78, 74, 84), (196, 186, 200))):
    SKIN = patches(fur(c, 691, .09), fur(dark, 692, .1), 693, .26, 3)
    SHANK = rows((5, SKIN), (9, patches(SKIN, fur(sole, 694, .12), 695, .5, 2)), (16, fur(sole, 694, .12)))
    lines = []
    for v, n in ((33, 5), (65, 4)):
        for k in range(n):
            y = v + 1 + k * 16 // n
            long = 8 + (k * 5 + v) % 4
            lines.append(((32, y), None, 0, 0, "#" * long if k % 2 else "#" * (long - 3) + "+++", {"#": hair, "+": tuple(q * 4 // 5 for q in hair)}))
    skin("strider/" + name, (64, 128), SKIN, {(0, 32): SHANK, (0, 55): SHANK},
         [((0, 0), "front", 0, 8, "..k..........k.. ..w..........w.. ................ ....mmmmmmmm.... ...m........m...", letters("k 241418 w f2e6da m 4e1a20"))] + lines, light=.8)
skin("strider/strider_saddle", (64, 128), nothing, {(0, 0): lambda side, x, y, w, h, u, v: None if not (side == "top" and 2 <= x <= 13 and 2 <= y <= 13 or side in ("left", "right") and 6 <= x <= 8 and y < 9)
                                                    else (70, 40, 24) if side != "top" else (232, 186, 96) if (x in (5, 10) and y in (5, 10)) else (116, 66, 36) if x in (2, 13) or y in (2, 13) else (176, 104, 58)})


def scutes(side, x, y, w, h, u, v):
    a, b = x % 6 + (y // 5 % 2) * 3, y % 5
    edge = b == 0 or a % 6 == 0
    return tones(hexes("3a6e36 437a3d 376833 4a8443") if edge else hexes("5b9f4a 66ab53 72b75d 86c46c"), 61, 2)(side, x, y, w, h, u, v)


SEA = patches(fur((96, 168, 74), 62, .07), fur((62, 126, 56), 63, .08), 64, .3, 2)
PLASTRON = fur((212, 204, 150), 65, .06)
skin("turtle/big_sea_turtle", (128, 64), SEA, {(7, 37): sides(fur((52, 104, 46), 66, .09), back=scutes, front=PLASTRON), (31, 1): PLASTRON},
     [((3, 0), "front", 0, 1, "kw..wk ...... .d..d.", letters("k 141c14 w e9f0da d 3f7a38")), ((3, 0), "right", 4, 1, "wk", letters("k 141c14 w e9f0da")),
      ((3, 0), "left", 0, 1, "kw", letters("k 141c14 w e9f0da"))])
WOLF = fur((190, 184, 180), 71, .06)
MANE = fur((172, 164, 160), 72, .07)
for name, eye in (("wolf/wolf", "c8a040"), ("wolf/wolf_tame", "4a3a34")):
    skin(name, (64, 32), WOLF, {(21, 0): MANE, (18, 14): sides(WOLF, back=MANE), (9, 18): rows((5, MANE), (8, fur((96, 88, 86), 73, .08))),
                                (0, 18): rows((6, WOLF), (8, fur((222, 216, 210), 74, .04)))},
         [((0, 0), "front", 0, 0, "d....d ..dd.. k....k w....w ww..ww", letters("d 98908c k %s w e2dcd6" % eye)), ((16, 14), "front", 0, 0, "dd dp", letters("d 807874 p c99a92")),
          ((0, 10), "front", 0, 0, "kk. ... ...", letters("k 241f20")), ((0, 10), "front", 0, 0, ".k. ... mmm", letters("k 1e1a1c m 5c5250")),
          ((0, 10), "top", 0, 3, ".k.", letters("k 2a2426"))])
skin("wolf/wolf_collar", (64, 32), nothing, {(21, 0): lambda side, x, y, w, h, u, v: (232, 232, 232) if side in ("left", "right", "front", "back") and y == 1 else None}, over="wolf/wolf_tame")
def cat(name, a, b, paw, dark, eye):
    CAT = bands(fur(a, 81, .07), fur(b, 82, .07), 83, 3)
    PAW = fur(paw, 84, .04)
    skin(name, (64, 32), CAT, {(0, 24): PAW, (8, 13): rows((4, CAT), (6, PAW)), (40, 0): rows((7, CAT), (10, PAW)), (4, 15): rows((6, CAT), (8, PAW)), (20, 0): sides(CAT, front=PAW)},
         [((0, 0), "front", 0, 0, "d.d.d .d.d. gk.kg .www.", letters("d %02x%02x%02x g %s k 1f2214 w %02x%02x%02x" % (*dark, eye, *(max(0, q - 8) for q in paw)))),
          ((0, 24), "front", 0, 0, ".p. w.w", letters("p cc7c78 w %02x%02x%02x" % tuple(min(255, q + 12) for q in paw))),
          ((0, 10), "front", 0, 0, "p", letters("p d99a90")), ((6, 10), "front", 0, 0, "p", letters("p d99a90"))])


cat("cat/red", (214, 142, 66), (170, 100, 40), (236, 224, 206), (168, 100, 40), "8cb04c")
cat("cat/tabby", (132, 112, 88), (84, 68, 52), (206, 194, 174), (70, 56, 44), "b8c050")
cat("cat/all_black", (40, 38, 44), (30, 28, 34), (46, 44, 50), (26, 24, 30), "e0b83c")
cat("cat/siamese", (232, 220, 198), (222, 206, 180), (104, 78, 64), (120, 92, 76), "58a4d8")
skin("cat/cat_collar", (64, 32), nothing, {(20, 0): lambda side, x, y, w, h, u, v: (236, 236, 236) if side in ("left", "right", "front", "back") and y == 0 else None}, over="cat/red")
GOAT = tones(hexes("cfc7b8 dbd4c7 e5e0d4 eeeae1"), 91, 4, .3)
HORN = bands(fur((122, 112, 104), 92, .08), fur((82, 74, 70), 93, .06), 94, 2)
skin("goat/goat", (64, 64), GOAT, {(12, 55): HORN, (23, 52): ragged(fur((190, 176, 156), 95, .07), 96, .3), (0, 28): ragged(GOAT, 97, .4), (2, 61): fur((206, 186, 170), 98, .06),
                                   **{uv: rows((h - 2, GOAT), (h, HOOF)) for uv, h in (((36, 29), 6), ((49, 29), 6), ((49, 2), 10), ((35, 2), 10))}},
     [((34, 46), "front", 0, 1, "..... ..... .ddd. .kpk. ..d..", letters("d b4a690 k 3a302c p d4a49a")), ((34, 46), "right", 5, 1, "ky", letters("k 2a2422 y d8b060")),
      ((34, 46), "left", 3, 1, "yk", letters("k 2a2422 y d8b060"))])
# a fox, red or white: bib and tail's tip pale, stockings dark; on its box lying down, "back" is above
for name, c, bib, dark in (("fox/fox", (222, 120, 44), (240, 232, 222), (66, 44, 36)), ("fox/snow_fox", (226, 232, 238), (246, 248, 250), (158, 166, 178))):
    FOX, BIB, SOCK = fur(c, 921, .07), fur(bib, 922, .04), fur(dark, 923, .08)
    skin(name, (48, 32), FOX, {(24, 15): sides(FOX, front=BIB), (1, 5): sides(rows((4, FOX), (6, BIB)), top=FOX, back=FOX, bottom=BIB), (6, 18): sides(BIB, top=FOX), (30, 0): rows((6, FOX), (9, BIB)),
                               (4, 24): rows((2, FOX), (6, SOCK)), (13, 24): rows((2, FOX), (6, SOCK))},
         [((1, 5), "front", 0, 0, "........ ........ .k....k. .w....w.", letters("k 231a18 w %02x%02x%02x" % bib)), ((6, 18), "front", 0, 0, ".kk.", letters("k 1e1818")),
          ((6, 18), "top", 1, 2, "kk", letters("k 1e1818")), ((8, 1), "front", 0, 0, "dd dp", letters("d %02x%02x%02x p d8a08c" % dark)), ((15, 1), "front", 0, 0, "dd pd", letters("d %02x%02x%02x p d8a08c" % dark)),
          ((8, 1), "back", 0, 0, "dd", letters("d %02x%02x%02x" % dark)), ((15, 1), "back", 0, 0, "dd", letters("d %02x%02x%02x" % dark))])
def crest(p):
    comb = "x..x", "x.x.", "xxx.", ".xxx", ".xx."
    return lambda side, x, y, w, h, u, v: p(side, x, y, w, h, u, v) if side in ("left", "right") and comb[y][x if side == "left" else w - 1 - x] == "x" else None


# parrots: a body, wings with two more colours below, a pale cheek, a dark beak, a crest
for name, c, w1, w2, cheek in (("red_blue", (206, 36, 34), (240, 196, 52), (44, 92, 204), (240, 226, 214)), ("blue", (38, 96, 206), (32, 74, 178), (22, 50, 128), (232, 238, 244)),
                               ("green", (92, 184, 44), (58, 150, 40), (206, 54, 40), (214, 234, 176)), ("yellow_blue", (248, 190, 44), (46, 140, 220), (30, 96, 184), (244, 240, 224)),
                               ("grey", (164, 168, 174), (128, 132, 140), (92, 96, 104), (228, 230, 232))):
    P, W1, W2 = fur(c, 931, .07), fur(w1, 932, .07), fur(w2, 933, .08)
    skin("parrot/parrot_" + name, (32, 32), P, {(19, 8): rows((2, P), (3, W1), (5, W2)), (22, 1): rows((2, P), (4, W2)), (14, 18): fur((92, 84, 80), 934, .06), (11, 7): fur((58, 54, 58), 935, .06),
                                                (16, 7): fur((44, 40, 44), 936, .06), (2, 18): crest(P)},
         [((2, 2), "right", 0, 0, "wk ww .w", letters("w %02x%02x%02x k 16161a" % cheek)), ((2, 2), "left", 0, 0, "kw ww w.", letters("w %02x%02x%02x k 16161a" % cheek))])
PLATE = tones(hexes("8a5a4a a06c58 b47e68 c69480"), 941, 2)


def plates(side, x, y, w, h, u, v):
    c = PLATE(side, x, y, w, h, u, v)
    return tuple(round(q * (.62 if y % 3 == 2 or (x + y // 3 * 2) % 4 == 3 else 1.08 if y % 3 == 0 else 1)) for q in c)


skin("equipment/wolf_body/armadillo_scute", (64, 32), nothing, {(18, 14): sides(plates, front=nothing), (21, 0): sides(plates, front=nothing), (0, 0): sides(rows((2, plates), (6, None)), top=plates, back=plates)})
# horses: a coat, a darker (or paler) mane and tail, lower legs like the mane, and the saddle on the same sheet
LEATHER, STRAP = fur((126, 74, 38), 641, .08), fur((92, 54, 30), 642, .06)
DARK_HOOF = fur((54, 48, 46), 643, .1)


def saddled(side, x, y, w, h, u, v):
    """The seat over the back, a flap down each side with a stirrup, the girth under."""
    if side == "top":
        return (LEATHER if 1 <= y <= h - 2 else STRAP)(side, x, y, w, h, u, v)
    if side in ("left", "right"):
        if y < 5 and 1 <= x <= w - 2:
            return (STRAP if y == 4 or x in (1, w - 2) else LEATHER)(side, x, y, w, h, u, v)
        if x == w // 2:
            return (176, 178, 186) if y == h - 1 else STRAP(side, x, y, w, h, u, v)
        return (176, 178, 186) if y == h - 2 and abs(x - w // 2) == 1 else None
    return STRAP(side, x, y, w, h, u, v) if side == "bottom" and y == h // 2 else None


def horse(name, coat, mane, seed, low=None, nose=None, ears=(19, 16)):
    C, M = fur(coat, seed, .06), fur(mane, seed + 1, .1)
    L, N = fur(low or mane, seed + 2, .08), fur(nose or tuple(q * 7 // 10 for q in coat), seed + 3, .06)
    skin(name, (64, 64), C, {(48, 21): rows((6, C), (9, L), (11, DARK_HOOF)), (56, 36): ragged(M, seed, .5), (42, 36): ragged(M, seed + 5, .3), (26, 0): saddled,
                             (0, 25): rows((3, C), (5, N)), (0, 35): C, ears: C, (26, 21): box_of_wood},
         [((0, 13), "right", 1, 1, "wk", letters("k 1c1614 w e8e0d8")), ((0, 13), "left", 4, 1, "kw", letters("k 1c1614 w e8e0d8")),
          ((0, 25), "front", 0, 3, "n..n", letters("n 2e2422"))] +
         ([(ears, "front", 0, 1, ".p .p .p .p .p", letters("p c4a090"))] if ears != (19, 16) else []))


def box_of_wood(side, x, y, w, h, u, v):
    if side == "back" and y == 3 and x in (3, 4):
        return (182, 180, 172)
    rim = x in (0, w - 1) or y in (0, h - 1)
    return (STRAP if rim or y == 3 else fur((158, 106, 58), 644, .07))(side, x, y, w, h, u, v)


for name, coat, mane, seed, low, nose in (("white", (226, 222, 214), (246, 244, 238), 651, (206, 198, 188), (178, 158, 150)), ("creamy", (204, 164, 104), (238, 222, 186), 656, (186, 146, 92), None),
                                          ("chestnut", (150, 84, 44), (176, 104, 56), 661, None, None), ("brown", (112, 72, 44), (44, 32, 28), 666, None, None),
                                          ("black", (44, 40, 44), (28, 26, 30), 671, None, (70, 62, 62)), ("gray", (132, 132, 138), (84, 84, 92), 676, None, None),
                                          ("darkbrown", (74, 48, 34), (34, 26, 24), 681, None, None)):
    horse("horse/horse_" + name, coat, mane, seed, low, nose)
SOCKS = fur((238, 234, 226), 645, .04)
_splash = patches(nothing, SOCKS, 646, .34, 6)
skin("horse/horse_markings_white", (64, 64), nothing, {(48, 21): rows((5, nothing), (9, SOCKS), (11, nothing)),
                                                     (0, 13): sides(nothing, front=lambda s, x, y, w, h, u, v: SOCKS(s, x, y, w, h, u, v) if x in (2, 3) else None),
                                                     (0, 25): sides(nothing, top=lambda s, x, y, w, h, u, v: SOCKS(s, x, y, w, h, u, v) if x in (1, 2) else None)}, over="horse/horse_white")
skin("horse/horse_markings_whitefield", (64, 64), nothing, {(0, 32): _splash, (0, 35): _splash, (48, 21): rows((3, nothing), (9, SOCKS), (11, nothing)),
                                                          (0, 13): sides(nothing, front=SOCKS)}, over="horse/horse_white")
horse("horse/donkey", (134, 118, 106), (70, 60, 56), 691, (196, 186, 174), (212, 204, 194), ears=(0, 12))
for metal, a, b in (("iron", "8f9299 a9adb4 c3c7cd dfe2e6", "5a3c28"), ("gold", "b07c1e d8a42c f0c848 fbe689", "7a2a24"), ("netherite", "4a2c5e 63407c 80579c a67cc0", "2c2434")):
    plate, cloth = tones(hexes(a), 647, 3, .35), fur(hexes(b)[0], 648, .08)

    def barding(side, x, y, w, h, u, v, plate=plate, cloth=cloth):
        """Plates over the chest, back and rump on a cloth. (No holes in it: the coat under it is never drawn.)"""
        if side == "left" or side == "right":       # (lying: across it is up and down)
            up = x if side == "right" else w - 1 - x
            return cloth(side, x, y, w, h, u, v) if up < 2 else cloth(side, x, y, w, h, u, v) if up == 2 or y % 7 == 6 else plate(side, x, y, w, h, u, v)
        return plate(side, x, y, w, h, u, v)
    skin("equipment/horse_body/" + metal, (64, 64), nothing, {(0, 32): barding, (0, 35): sides(plate, back=cloth, left=rows((8, plate), (12, cloth)), right=rows((8, plate), (12, cloth))),
                                                              (0, 13): sides(plate, back=cloth, bottom=cloth)},
         [((0, 13), "right", 1, 1, "wk", letters("k 1c1614 w e8e0d8")), ((0, 13), "left", 4, 1, "kw", letters("k 1c1614 w e8e0d8"))])
SQUID = fur((58, 82, 104), 101, .1)
skin("squid/squid", (64, 32), SQUID, {(48, 0): rows((14, SQUID), (18, fur((92, 116, 136), 102, .08)))},
     [((0, 0), "front", 0, 8, "............ .bbb....bbb. .bwk....kwb. .bkk....kkb. ............ ....dddd....", letters("b 7e9cb4 w eef4f6 k 141c26 d 2c4058")), ((0, 0), "back", 3, 3, "..aaaa.. .aaaaaa. .aaaaaa. ..aaaa..", letters("a 4a6a88"))])
GLOW = tones(hexes("1f7f86 2fa39e 58cfb8 a6f2d2"), 105, 3, .35)
skin("squid/glow_squid", (64, 32), GLOW, {(48, 0): rows((14, GLOW), (18, fur((190, 246, 220), 106, .06)))},
     [((0, 0), "front", 0, 8, "............ .bbb....bbb. .bwk....kwb. .bkk....kkb. ............ ....dddd....", letters("b 1c6a72 w f4fff8 k 10282c d 1c6a72")), ((0, 0), "back", 3, 3, "..aaaa.. .aaaaaa. .aaaaaa. ..aaaa..", letters("a c8ffe6"))])
COD = rows((1, fur((150, 122, 84), 121, .1)), (3, fur((190, 164, 120), 122, .08)), (7, fur((226, 212, 184), 123, .05)))
FIN = fur((168, 138, 92), 124, .1)
skin("fish/cod", (32, 32), COD, {(22, 1): FIN, (22, 4): FIN, (22, 3): ragged(FIN, 125, .3), (20, -6): FIN},
     [((11, 0), "right", 1, 1, "k", letters("k 1c1a1c")), ((11, 0), "left", 1, 1, "k", letters("k 1c1a1c")), ((11, 0), "right", 2, 1, "w", letters("w f0ead8")), ((11, 0), "left", 0, 1, "w", letters("w f0ead8"))])
RED = rows((1, fur((96, 104, 74), 131, .1)), (4, fur((188, 62, 54), 132, .09)), (8, fur((214, 150, 132), 133, .06)))
SNOUT, REDFIN = rows((2, fur((86, 106, 76), 134, .09)), (4, fur((168, 176, 140), 135, .06))), fur((150, 66, 54), 136, .1)
skin("fish/salmon", (32, 32), RED, {(22, 0): SNOUT, (20, 10): ragged(REDFIN, 137, .3), (2, 1): REDFIN, (0, 2): REDFIN, (-4, 0): REDFIN, (0, 0): RED},
     [((22, 0), "right", 1, 1, "k", letters("k 1a181a")), ((22, 0), "left", 1, 1, "k", letters("k 1a181a"))])
ROSE, GILL = fur((240, 176, 192), 107, .05), fur((206, 74, 112), 108, .1)
skin("axolotl/axolotl_lucy", (64, 64), ROSE, {(2, 17): ragged(GILL, 109, .4), (3, 37): GILL, (0, 40): GILL, (11, 40): GILL, (2, 19): GILL},
     [((0, 1), "front", 0, 1, "k......k ........ ..mmmm..", letters("k 2a1c28 m c8748c"))])
BAT = fur((74, 56, 46), 111, .13)
skin("bat", (32, 32), BAT, {(1, 15): sides(BAT, front=fur((116, 78, 72), 112, .08)), (8, 15): sides(BAT, front=fur((116, 78, 72), 112, .08)),
                            (12, 0): bands(fur((50, 38, 36), 113, .1), fur((84, 62, 54), 114, .05), 115, 3), (16, 0): ragged(fur((50, 38, 36), 113, .1), 116, .2)},
     [((0, 7), "front", 0, 0, ".... k..k .pp.", letters("k f0dca0 p c08078"))])
IRON = tones(hexes("b8afa7 c8bfb7 d3cbc3 ded6ce"), 121, 5, .25)


def vined(p, seed, share=.17):
    f, leaf = field(seed, 64, 4, .12), tones(hexes("3f6a28 4e8032 5f963e 74aa4c"), seed + 1, 2)
    return lambda side, x, y, w, h, u, v: (leaf if side not in ("top", "bottom") and f[(v + y) % 64][(u + x * 2) % 64] < share else p)(side, x, y, w, h, u, v)


skin("iron_golem/iron_golem", (128, 128), IRON, {(0, 40): vined(IRON, 122, .14), (60, 21): vined(IRON, 124, .15), (60, 58): vined(IRON, 126, .1), (37, 0): vined(IRON, 128, .1),
                                                 (0, 70): fur((150, 142, 136), 129, .06), (24, 0): fur((192, 170, 158), 130, .05)},
     [((0, 0), "front", 0, 0, "........ ........ ........ ........ dddddddd .kr..rk. ........ ........ ..dddd.. ........",
       letters("d 7d736d k 4a3c38 r c2452e")),
      ((0, 40), "front", 2, 2, "d............d .............. ....r......... .............. .............. d............d", letters("d 8d847d r 9c938b"))])

# --- the village ---
TAN = fur((198, 148, 116), 201, .05)
FOLD = fur((112, 82, 60), 202, .09)
skin("villager/villager", (64, 64), TAN, {(32, 0): nothing, (0, 38): nothing, (30, 47): nothing, (16, 20): FOLD, (44, 22): sides(FOLD), (40, 38): FOLD,
                                          (0, 22): rows((9, fur((84, 66, 54), 203, .09)), (12, fur((56, 44, 38), 204, .1)))},
     [((0, 0), "front", 0, 3, ".bbbbbb. wg....gw ........ ........ ..mmmm..", letters("b 5c3a26 w f4eee4 g 3e7a8c m 9c6450")), ((24, 0), "front", 0, 0, ".. .. .. dd", letters("d a87058")),
      ((44, 22), "bottom", 0, 0, "ssss ssss ssss ssss", letters("s c09070"))])


def robe(c, trim, seed, long=17):
    a, b = fur(c, seed, .09), fur(trim, seed + 1, .08)

    def coat(side, x, y, w, h, u, v):
        if side == "front" and y > 8 and x in (3, 4) and h > 12:
            return None                             # open below the belt
        if h > 12 and y > long:
            return None
        return (b if (h > 12 and y in (long, 9)) or y == 0 else a)(side, x, y, w, h, u, v)
    return a, b, coat


for k, (land, c, trim) in enumerate((("plains", (136, 98, 64), (92, 62, 40)), ("taiga", (92, 104, 72), (158, 130, 92)), ("snow", (96, 128, 146), (222, 226, 228)),
                                     ("desert", (206, 178, 128), (166, 78, 48)), ("savanna", (176, 88, 48), (228, 180, 84)), ("jungle", (74, 122, 74), (206, 168, 72)))):
    a, b, coat = robe(c, trim, 210 + 3 * k)
    skin("villager/type/" + land, (64, 64), nothing, {(16, 20): a, (0, 38): coat, (44, 22): rows((7, a), (8, b)), (40, 38): a}, over="villager/villager")
STRAW = bands(fur((222, 188, 96), 241, .06), fur((186, 148, 66), 242, .06), 243, 3)
APRON = fur((92, 62, 42), 244, .1)


def front(p, top, bottom, x0=1, x1=6):
    return lambda side, x, y, w, h, u, v: p(side, x, y, w, h, u, v) if side == "front" and top <= y < bottom and x0 <= x <= x1 else None


def hat(p, deep, band=None):
    return lambda side, x, y, w, h, u, v: None if side == "bottom" or (side != "top" and y >= deep) else (band if band and side != "top" and y == deep - 1 else p)(side, x, y, w, h, u, v)


VIOLET, LINEN = fur((112, 66, 138), 245, .1), fur((228, 224, 216), 246, .04)
skin("villager/profession/farmer", (64, 64), nothing, {(32, 0): hat(STRAW, 3, fur((156, 60, 44), 247, .08)), (30, 47): STRAW, (0, 38): front(fur((86, 106, 142), 248, .08), 6, 18)}, over="villager/villager")
skin("villager/profession/librarian", (64, 64), nothing, {(32, 0): hat(fur((154, 44, 46), 249, .09), 2), (0, 38): front(LINEN, 1, 8, 2, 5)},
     [((0, 0), "front", 0, 4, "yyy..yyy y.yyyy.y yyy..yyy", letters("y d8b04a"))], over="villager/villager")
skin("villager/profession/cleric", (64, 64), nothing, {(0, 38): lambda side, x, y, w, h, u, v: (VIOLET if x not in (0, 7) or side != "front" else fur((222, 184, 84), 250, .06))(side, x, y, w, h, u, v)
                                                       if y < 19 and not (side == "front" and x in (3, 4) and y > 2) else None}, over="villager/villager")
skin("villager/profession/weaponsmith", (64, 64), nothing, {(0, 38): front(APRON, 2, 17, 0, 7), (32, 0): hat(fur((54, 50, 54), 251, .1), 3)},
     [((0, 0), "front", 0, 6, "s......s .s....s.", letters("s 8a6450"))], over="villager/villager")
skin("villager/profession/butcher", (64, 64), nothing, {(0, 38): front(LINEN, 2, 17, 0, 7), (32, 0): hat(LINEN, 3)},
     [((0, 38), "front", 2, 11, "r.. .r.", letters("r b04a42"))], over="villager/villager")
# who wanders: a blue robe with golden hems, a red hood and scarf
ROBE = fur((46, 84, 148), 259, .09)
HEM = fur((214, 172, 74), 260, .06)
HOOD = fur((150, 50, 62), 261, .08)
skin("wandering_trader", (64, 64), nothing, {(32, 0): lambda side, x, y, w, h, u, v: None if side == "bottom" or (side == "front" and 2 <= y and 1 <= x <= 6) else HOOD(side, x, y, w, h, u, v),
                                             (16, 20): ROBE, (44, 22): rows((6, ROBE), (7, HEM), (8, fur((236, 226, 204), 262, .05))), (40, 38): ROBE,
                                             (0, 38): lambda side, x, y, w, h, u, v: (HOOD if y < 3 else HEM if y in (10, 18) else ROBE)(side, x, y, w, h, u, v)
                                             if y < 19 and not (side == "front" and x in (3, 4) and y > 10) else None}, over="villager/villager")
# the cartographer's round eyeglass, the fletcher's feathered hat, the mason's black apron
skin("villager/profession/cartographer", (64, 64), nothing, {(32, 0): hat(fur((62, 88, 74), 252, .08), 2), (0, 38): front(fur((214, 196, 150), 253, .08), 3, 11, 2, 5)},
     [((0, 0), "front", 4, 3, "yyy. y.y. yyy.", letters("y d8b04a"))], over="villager/villager")
skin("villager/profession/fletcher", (64, 64), nothing, {(32, 0): hat(fur((84, 62, 40), 254, .1), 3, fur((196, 60, 48), 255, .06)), (30, 47): fur((84, 62, 40), 256, .1),
                                                          (0, 38): front(fur((126, 92, 56), 257, .1), 5, 15)}, over="villager/villager")
skin("villager/profession/mason", (64, 64), nothing, {(0, 38): front(fur((44, 42, 46), 258, .12), 1, 18, 0, 7)},
     [((0, 38), "front", 2, 9, "gggg g..g", letters("g 8c8a90"))], over="villager/villager")


# --- on two legs ---
def person(name, flesh, shirt, trousers, seed, face, pal, size=(64, 64), sleeve=5, shoe=(66, 58, 56), own=False, hair=None, extra=(), boxes={}):
    s, t, r, sh = fur(flesh, seed, .09), fur(shirt, seed + 1, .08), fur(trousers, seed + 2, .09), fur(shoe, seed + 3, .1)
    head = s if not hair else rows((2, fur(hair, seed + 4, .1)), (8, s))
    b = {(0, 0): head, (32, 0): nothing, (16, 16): rows((10, t), (12, r)), (40, 16): rows((sleeve, t), (12, s)), (0, 16): rows((10, r), (12, sh)),
         (32, 48): rows((sleeve, t), (12, s)), (16, 48): rows((10, r), (12, sh))}
    b.update(boxes)
    skin(name, size, s, b, [((0, 0), "front", 0, 0, face, letters(pal))] + list(extra))


person("zombie/zombie", (98, 146, 82), (58, 128, 142), (66, 62, 132), 301,
       "........ ........ .dd..dd. dkkddkkd .kr..rk. ...dd... ..mmmm.. ..mtm...", "d 557f45 k 1d2a1a r 7a2f28 m 2f4526 t cfd0b0", hair=(66, 104, 58),
       extra=[((16, 16), "front", 1, 7, ".s..... sf....s", letters("s 2f6a78 f 6f9a58")), ((16, 16), "back", 2, 3, "..s ff. .f.", letters("s 2f6a78 f 6f9a58"))])
person("zombie/husk", (158, 134, 92), (184, 166, 126), (104, 86, 62), 311,
       "wwwwwwww .ww.ww.. dddddddd dkyddykd ........ wwwwwww. ..mmmm.. w......w", "w cbb992 d 7e6844 k 2a2018 y e0a040 m 4a3a28", shoe=(140, 122, 88),
       boxes={(16, 16): bands(fur((186, 168, 128), 312, .06), fur((142, 124, 86), 313, .06), 314, 3), (0, 16): bands(fur((160, 140, 100), 315, .07), fur((112, 94, 66), 316, .06), 317, 3)})
person("zombie/drowned", (86, 146, 134), (102, 118, 84), (72, 84, 66), 321,
       "........ ........ .dd..dd. dkkddkkd dcckkccd ........ .mmmmmm. ..m..m..", "d 4b8278 k 122624 c 9df0e2 m 24453f")
KELP = fur((74, 112, 48), 326, .13)
skin("zombie/drowned_outer_layer", (64, 64), nothing, {(0, 0): patches(nothing, KELP, 327, .24, 3), (16, 16): patches(nothing, KELP, 328, .2, 3), (0, 16): patches(nothing, fur((92, 78, 52), 329, .1), 330, .25, 3),
                                                       (40, 16): patches(nothing, KELP, 331, .12, 2)}, over="zombie/drowned")


def bones(name, c, seed, eyes, glow=None):
    b, dark = fur(c, seed, .075), tuple(q * 2 // 5 for q in c)
    lit_ = letters("k %02x%02x%02x e %s" % (*[q // 5 for q in c], eyes))

    def ribs(side, x, y, w, h, u, v):
        if side in ("top", "bottom"):
            return b(side, x, y, w, h, u, v)
        spine = side in ("front", "back") and x in (3, 4)
        rib = y in (0, 1, 3, 5, 7) and (y < 7 or 1 <= x <= 6)
        return b(side, x, y, w, h, u, v) if spine or rib or y >= 10 else None
    skin(name, (64, 32), b, {(16, 16): ribs, (32, 0): nothing, (0, 16): b, (40, 16): b},
         [((0, 0), "front", 0, 0, "........ ........ ........ .kk..kk. .ke..ek. ...kk... ........ k.k.k.k.", lit_), ((0, 0), "right", 5, 6, "kk", {"k": dark}),
          ((40, 16), "front", 0, 5, "kk", {"k": dark}), ((0, 16), "front", 0, 5, "kk", {"k": dark})])


bones("skeleton/skeleton", (196, 194, 186), 341, "544c48")
bones("skeleton/stray", (166, 184, 190), 346, "8fd4f4")
bones("skeleton/wither_skeleton", (58, 54, 58), 351, "ff8a3c")
FROSTY = patches(fur((84, 106, 118), 356, .09), fur((198, 214, 222), 357, .04), 358, .16, 2)
skin("skeleton/stray_overlay", (64, 32), nothing, {(16, 16): ragged(FROSTY, 359, .35), (40, 16): rows((7, FROSTY), (12, nothing)), (0, 16): rows((6, ragged(FROSTY, 360)), (12, nothing)),
                                                   (0, 0): sides(FROSTY, front=rows((2, FROSTY), (8, nothing)), bottom=nothing)})
SWINE = fur((206, 132, 104), 361, .08)
LEATHER, GILT = fur((98, 64, 42), 362, .1), fur((232, 184, 70), 363, .07)
skin("piglin/piglin", (64, 64), SWINE, {(16, 32): lambda side, x, y, w, h, u, v: (GILT if y == 8 else LEATHER)(side, x, y, w, h, u, v) if y != 0 or side in ("top",) else SWINE(side, x, y, w, h, u, v),
                                        (0, 32): rows((5, LEATHER), (12, nothing)), (0, 48): rows((5, LEATHER), (12, nothing)), (40, 32): rows((3, LEATHER), (9, nothing), (11, GILT), (12, nothing)),
                                        (48, 48): rows((3, LEATHER), (12, nothing)), (0, 16): rows((10, SWINE), (12, HOOF)), (16, 48): rows((10, SWINE), (12, HOOF)),
                                        (2, 4): fur((240, 230, 204), 364, .04), (2, 0): fur((240, 230, 204), 364, .04), (0, 0): rows((2, fur((150, 88, 62), 365, .09)), (8, SWINE))},
     [((0, 0), "front", 0, 3, "bb......bb wk......kw", letters("b 6e3c2a w f6ead8 k 2a1a14")), ((31, 1), "front", 0, 0, ".... .... nddn dddd", letters("d b86c58 n 5c2a22")),
      ((39, 6), "right", 1, 1, "pp pp", letters("p e8a48e")), ((51, 6), "left", 1, 1, "pp pp", letters("p e8a48e"))])
GREYSKIN = fur((142, 150, 148), 371, .06)
NAVY, BLACK = fur((52, 58, 76), 372, .11), fur((40, 36, 40), 373, .12)
skin("illager/pillager", (64, 64), GREYSKIN, {(32, 0): hat(fur((84, 40, 42), 374, .1), 3, BLACK), (0, 38): lambda side, x, y, w, h, u, v: NAVY(side, x, y, w, h, u, v) if y < 14 and not (side == "front" and x in (3, 4) and y > 1) else None,
                                              (16, 20): BLACK, (40, 46): rows((9, NAVY), (12, BLACK)), (0, 22): rows((8, fur((84, 76, 72), 375, .08)), (12, BLACK))},
     [((0, 0), "front", 0, 3, "bbb..bbb wk....kw ........ mmmmmmmm mmmmmmmm .mmmmmm.", letters("b 34363a w e8ecea k 24262a m 6c2c30")), ((24, 0), "front", 0, 0, ".. .. mm mm", letters("m 7c343a")),
      ((0, 38), "front", 0, 9, "yyyyyyyy", letters("y b89048"))])
STEELY, UMBER = fur((78, 98, 110), 376, .1), fur((58, 48, 44), 377, .12)
def coat(p, under, clasp=None):
    """an open coat: p over what is worn under it, which shows down the front"""
    return lambda side, x, y, w, h, u, v: (clasp if clasp and side == "front" and x in (3, 4) and y in (2, 6, 10) else under if side == "front" and x in (3, 4) else p)(side, x, y, w, h, u, v)
skin("illager/vindicator", (64, 64), GREYSKIN, {(32, 0): nothing, (0, 38): lambda side, x, y, w, h, u, v: STEELY(side, x, y, w, h, u, v) if y < 13 and not (side == "front" and 2 <= x <= 5) else None,
                                                (16, 20): fur((186, 178, 160), 378, .07), (40, 46): rows((8, STEELY), (12, GREYSKIN)), (0, 22): rows((7, UMBER), (12, BLACK))},
     [((0, 0), "front", 0, 3, "bb....bb .bb..bb. wk....kw ........ ........ .mmmmmm. .mttttm.", letters("b 2c2e32 w e8ecea k 24262a m 4c3434 t d8d0c0")), ((24, 0), "front", 0, 0, ".. .. mm mm", letters("m 7e8886")),
      ((16, 20), "front", 0, 10, "bbbbbbbb", letters("b 3a3028"))])
SABLE, GILDED = fur((40, 38, 50), 379, .12), fur((214, 178, 78), 380, .08)
skin("illager/evoker", (64, 64), GREYSKIN, {(32, 0): nothing, (0, 38): coat(SABLE, fur((98, 94, 104), 384, .07), GILDED), (16, 20): fur((98, 94, 104), 384, .07),
                                            (40, 46): rows((8, SABLE), (9, GILDED), (12, GREYSKIN)), (0, 22): BLACK},
     [((0, 0), "front", 0, 2, "bbb..bbb .bb..bb. wk....kw ........ ........ ..mmmm.. .m....m.", letters("b 3e4044 w e8ecea k 2c4a36 m 5c4a4a")), ((24, 0), "front", 0, 0, ".. .. mm mm", letters("m 7e8886")),
      ((0, 38), "front", 0, 16, "yyyyyyyy", letters("y d8b04e"))])
MIST, VEIL = fur((132, 156, 176), 385, .09), fur((168, 190, 206), 386, .06)
for charging, eye in (("", "2a3a4c"), ("_charging", "d04038")):
    skin("illager/vex" + charging, (32, 32), MIST, {(16, 14): lambda side, x, y, w, h, u, v: None if x + 2 * y > 13 else VEIL(side, x, y, w, h, u, v), (0, 16): ragged(MIST, 387)},
         [((0, 0), "front", 0, 1, "..... ee.ee .e.e. ..... .mmm.", letters("e %s m 5a7086" % eye))])
SLATY, CRAG = fur((98, 98, 96), 388, .11), fur((66, 64, 62), 389, .13)
STRAP = fur((104, 68, 40), 390, .1)
skin("illager/ravager", (128, 128), SLATY, {(74, 55): fur((196, 190, 172), 391, .07), (0, 55): rows((5, SLATY), (8, STRAP), (13, SLATY), (16, STRAP), (20, SLATY)), (64, 0): rows((30, SLATY), (37, CRAG)), (96, 0): rows((30, SLATY), (37, CRAG)),
                                            (0, 36): CRAG, (68, 73): CRAG},
     [((0, 0), "front", 0, 4, "................ .bbbb......bbbb. ..bbbb....bbbb.. ..wkk......kkw.. ................ ................ ................ ................ ................ ................ ................ ..tt.tt..tt.tt.. ..tt.tt..tt.tt..",
       letters("b 3c3a38 w e4e0d6 k 3a5a78 t dcd4c0"))])
BRISTLE, SNOUT = fur((178, 102, 82), 392, .1), fur((214, 142, 116), 393, .07)
skin("hoglin/hoglin", (128, 64), BRISTLE, {(90, 33): ragged(fur((214, 186, 130), 394, .1), 395), (10, 13): fur((228, 216, 190), 396, .06), (1, 13): fur((228, 216, 190), 396, .06),
                                           (66, 42): rows((11, BRISTLE), (14, HOOF)), (41, 42): rows((11, BRISTLE), (14, HOOF)), (21, 45): rows((9, BRISTLE), (11, HOOF)), (0, 45): rows((9, BRISTLE), (11, HOOF))},
     [((61, 1), "front", 0, 1, "..ssssssssss.. ..snnssssnns.. ..snnssssnns.. ..ssssssssss..", letters("s d69274 n 4a2620")), ((61, 1), "top", 1, 6, "wk........kw", letters("w f2e6d4 k 2c1a16"))])
skin("piglin/piglin_brute", (64, 64), SWINE, {(16, 32): lambda side, x, y, w, h, u, v: (GILT if y in (3, 4) or y == 9 else BLACK)(side, x, y, w, h, u, v) if y != 0 or side in ("top",) else SWINE(side, x, y, w, h, u, v),
                                        (0, 32): rows((5, BLACK), (12, nothing)), (0, 48): rows((5, BLACK), (12, nothing)), (40, 32): rows((3, GILT), (9, nothing), (11, GILT), (12, nothing)),
                                        (48, 48): rows((3, BLACK), (12, nothing)), (0, 16): rows((10, SWINE), (12, HOOF)), (16, 48): rows((10, SWINE), (12, HOOF)),
                                        (2, 4): fur((240, 230, 204), 364, .04), (2, 0): fur((240, 230, 204), 364, .04), (0, 0): rows((2, fur((60, 48, 46), 397, .09)), (8, SWINE))},
     [((0, 0), "front", 0, 3, "bbb....bbb wk......kr", letters("b 3a2420 w f6ead8 k 2a1a14 r a84038")), ((31, 1), "front", 0, 0, ".... .... nddn dddd", letters("d b86c58 n 5c2a22")),
      ((39, 6), "right", 1, 1, "pp pp", letters("p e8a48e")), ((51, 6), "left", 1, 1, "pp pp", letters("p e8a48e"))])
for old, shell, spine, iris in (("", (92, 142, 128), (206, 122, 72), "c44a38"), ("_elder", (176, 170, 146), (132, 122, 150), "a04858")):
    PLATE, SPINE = patches(fur(shell, 398 + len(old), .1), fur(tuple(int(q * .8) for q in shell), 405 + len(old), .1), 412, .35, 4), fur(spine, 413 + len(old), .09)
    skin("guardian" + old, (64, 64), PLATE, {(0, 0): PLATE, (25, 19): ragged(SPINE, 414), (40, 0): PLATE, (0, 54): PLATE, (41, 32): SPINE, (8, 0): fur((60, 20, 24), 415, .1)},
         [((16, 16), None, 2, 3, ".wwwwww. wwwrrwww wwrrrrww wwrrrrww wwwrrwww .wwwwww.", letters("w eee6d6 r %s" % iris))], under=True)
WART, GOWN = fur((176, 160, 132), 381, .06), fur((74, 54, 92), 382, .1)
FELT = fur((44, 38, 54), 383, .12)
BUCKLE = fur((92, 148, 76), 384, .07)
skin("witch", (64, 128), WART, {(32, 0): nothing, (0, 38): lambda side, x, y, w, h, u, v: (fur((58, 42, 74), 385, .1) if y > 8 else GOWN)(side, x, y, w, h, u, v) if y < 19 else None, (16, 20): GOWN,
                                (44, 22): rows((7, GOWN), (8, BUCKLE)), (40, 38): GOWN, (0, 22): BLACK, (0, 64): FELT, (0, 76): rows((3, FELT), (4, BUCKLE)), (0, 87): FELT, (0, 95): FELT},
     [((0, 0), "front", 0, 3, "bb....bb wv....vw ........ ........ ..mmmm.. ....k...", letters("b 4c4450 w eceadc v 7a3ca0 m 6a4438 k c8b898")), ((24, 0), "front", 0, 0, ".. .. .w ..", letters("w 7c6a48")),
      ((0, 0), "right", 0, 1, "hhhhh... hhhh.... hhh..... hhh..... hhh..... hh......", letters("h 8c8894")), ((0, 0), "left", 3, 1, "hhhhh .hhhh ..hhh ..hhh ..hhh ...hh", letters("h 8c8894")),
      ((0, 0), "back", 0, 1, "hhhhhhhh hhhhhhhh hhhhhhhh hhhhhhhh hhhhhhhh h.hh.hhh", letters("h 86828e"))])

# --- the other monsters ---
for name, c, seed, mark in (("spider/spider", (64, 54, 50), 401, (98, 78, 66)), ("spider/cave_spider", (38, 62, 72), 411, (70, 112, 116))):
    F = fur(c, seed, .15)
    skin(name, (64, 32), F, {(18, 0): bands(F, fur(mark, seed + 1, .06), seed + 2, 40)},
         [((32, 4), "front", 1, 5, ".f..f. .f..f.", letters("f d8ccb0")), ((0, 12), "back", 3, 1, "..mm mmmm .mm. ..mm", {"m": mark}), ((0, 12), "top", 3, 3, ".mm. mmmm .mm. ..m. .mm. mmmm .mm.", {"m": mark})] +
         [((18, 0), side, x, 0, "m m", {"m": mark}) for side in ("front", "back") for x in (3, 4, 9, 10)])
skin("spider_eyes", (64, 32), nothing, {}, [((32, 4), "front", 1, 1, "r....r .rrrr. .ryyr. r....r", letters("r b02820 y ff7a4a"))], over="spider/spider")
JELLY = [(98, 184, 86), (112, 198, 98), (126, 210, 110), (150, 226, 132)]
skin("slime/slime", (64, 32), tones(JELLY, 421, 3, .3), {(0, 0): lambda side, x, y, w, h, u, v: tones(JELLY, 422, 3, .2)(side, x, y, w, h, u, v) + (120,),
                                                         (32, 0): fur((36, 62, 34), 423, .05), (32, 4): fur((36, 62, 34), 423, .05), (32, 8): fur((36, 62, 34), 423, .05)},
     [((32, 0), "front", 0, 0, "w. ..", letters("w e8f8dc")), ((32, 4), "front", 0, 0, "w. ..", letters("w e8f8dc"))])
CRUST = tones(hexes("2e1410 401a14 562218 8c3418"), 431, 3, .35, (.3, .34, .24, .12))
skin("slime/magmacube", (64, 32), CRUST, {}, [((0, 0), None, 32, 18, "oy....yo", letters("o e8701c y ffc84a")),
                                              ((0, 0), None, 32, 27, "yw....wy", letters("y ffc84a w fff0b0")), ((0, 0), None, 8, 14, "..oyyo..", letters("o c84e18 y f49a30"))], whole=True)
DUSK, VANE = fur((70, 78, 118), 441, .1), fur((112, 122, 162), 442, .08)
MOTH = patches(DUSK, VANE, 443, .3, 3)
skin("phantom", (64, 64), DUSK, {(23, 12): MOTH, (16, 24): MOTH, (0, 8): bands(DUSK, VANE, 444, 3)}, [((0, 0), "front", 0, 1, "....... .m.m.m.", letters("m d8d4c4"))])
skin("phantom_eyes", (64, 64), nothing, {}, [((0, 0), "front", 0, 0, "gy...yg .g...g.", letters("g b8e25c y f4ffb0"))], over="phantom")
HOT = tones(hexes("d86a14 f0901e fcb838 ffe07a"), 451, 2, .5)
SOOT = fur((74, 58, 56), 452, .12)


def cage(side, x, y, w, h, u, v):
    return (SOOT if y in (0, 7) or x in (0, 7) else HOT)(side, x, y, w, h, u, v)


skin("blaze", (64, 32), HOT, {(0, 0): cage, (0, 16): rows((2, SOOT), (6, HOT), (8, SOOT))}, [((0, 0), "front", 1, 2, "r....r kk..kk ...... .kkkk.", letters("r b84010 k 4a1a10"))], light=.5)
PALE = tones(hexes("cdc8cc dcd8da e9e6e7 f4f2f2"), 461, 4, .35)
for name, eyes, mouth in (("ghast/ghast", ("ddd......ddd", ".kk......kk.", "..t......t.."), ("....kkkk....", "............")),
                          ("ghast/ghast_shooting", ("kkk......kkk", "krk......krk", "..t......t.."), ("....kkkk....", "....krrk....", "....kkkk...."))):
    skin(name, (64, 32), PALE, under=True, marks=[((0, 0), "front", 2, 5, " ".join(eyes), letters("d a49aa2 k 4c3e48 t b8a8c4 r d83a2c")), ((0, 0), "front", 2, 10, " ".join(mouth), letters("k 6a5862 r e8502c"))])
GRIM, SLAB = tones(hexes("4c4852 5c5764 6a6572 7c7786"), 471, 4, .35), fur((46, 86, 90), 472, .13)


def cracked(p, seed, share=.05):
    f = field(seed, 64, 5, .05)
    glow = tones(hexes("3fbcae 58d8c6 7eeedc b4fff0"), seed + 1, 2)
    return lambda side, x, y, w, h, u, v: (glow if side not in ("top", "bottom") and abs(f[(v + y) % 64][(u + x) % 64] - .5) < share * .6 else p)(side, x, y, w, h, u, v)


skin("warden/warden", (128, 128), GRIM, {(0, 0): cracked(GRIM, 473, .06), (44, 50): rows((9, SLAB), (28, cracked(GRIM, 475, .04))), (0, 58): rows((9, SLAB), (28, cracked(GRIM, 477, .04))),
                                         (0, 32): rows((3, SLAB), (16, GRIM)), (52, 32): nothing, (58, 0): nothing},
     [((0, 32), "front", 2, 6, "kkk......kkk kgw......wgk .kk......kk. ............ ............ ..kkkkkkkk.. ..k.kk.kk.k.", letters("k 262430 g 58d8c6 w d8fff6")),
      ((0, 0), "front", 6, 7, "..kk.. .kggk. kgwwgk kgwwgk .kggk. ..kk..", letters("k 2c2a36 g 48ccba w c8fff2"))])
# the puffcap's: a toadstool on four feet; the wraith's: a hood, a cloak with nobody in it
CAP = patches(fur((168, 62, 48), 481, .1), fur((238, 224, 196), 482, .04), 483, .17, 3)
STEM = fur((222, 206, 174), 484, .06)
skin("creeper/creeper", (64, 80), STEM, {(0, 0): STEM, (0, 34): CAP, (0, 53): CAP, (0, 16): fur((152, 124, 92), 485, .1)},
     [((0, 0), "front", 0, 2, "........ .kk..kk. .kr..rk. ........ .kkkkkk. ..k..k..", letters("k 3a2620 r c43c2a")),
      ((0, 34), "bottom", 0, 0, " ".join("gd" * 7 for _ in range(14)), letters("g d8c4a0 d b89c74"))])
CLOAK = tones(hexes("2c3040 363b4e 42485e 535a72"), 491, 3, .4)
skin("wraith", (64, 64), CLOAK, {(0, 0): sides(CLOAK, front=lambda side, x, y, w, h, u, v: (CLOAK if x in (0, 7) or y < 2 else fur((16, 16, 24), 492, .1))(side, x, y, w, h, u, v)),
                                 (32, 0): ragged(CLOAK, 493, .25), (0, 34): ragged(CLOAK, 494, .4), (44, 34): rows((9, CLOAK), (13, fur((128, 140, 160), 495, .08)))},
     [((0, 0), "front", 2, 4, "g..g w..w", letters("g 78c8ff w e4f8ff"))])

# the dragon of the World's End: coal-black scales in rows, a pale crest, lilac eyes; its wings thin
# and grey between long bones, torn at the back; the crystal: clear panes in a frame, a rose heart
def scaled(c, seed, every=4):
    f = fur(c, seed, .13)
    def paint(side, x, y, w, h, u, v):
        q, k = f(side, x, y, w, h, u, v), (x + (y // every % 2) * 2) % 4
        up = 1.35 if y % every == 0 and k in (1, 2) else .62 if y % every == every - 1 else 1
        return tuple(min(255, round(i * up)) for i in q)
    return paint


def web(side, x, y, w, h, u, v):
    # (a wing's skin: x along the bone, y from it to its back edge)
    rib = min(abs(x - r - y * (r - 14) * .012) for r in (1, 9, 18, 27))
    edge = 27 - 3.2 * abs(math.sin((x + 1) * math.pi / 9))
    if y > edge:
        return None
    base = 46 - y * .55 + 5 * math.sin(x * 1.7 + y * .9)
    c = (62, 58, 70) if rib < .7 else (base, base * .93, base * 1.12)
    return tuple(max(8, round(q)) for q in c)


COAL, CREST, SHADE = scaled((34, 31, 40), 601), fur((112, 108, 122), 602, .1), scaled((27, 25, 32), 603, 3)
skin("enderdragon/dragon", (128, 128), COAL,
     {(110, 26): CREST, (0, 0): COAL, (24, 0): CREST, (56, 44): fur((58, 54, 66), 604, .1), (56, 68): fur((64, 60, 72), 605, .1), (-28, 44): web, (-28, 72): web,
      (56, 15): SHADE, (88, 22): SHADE, (88, 32): sides(SHADE, top=fur((92, 40, 66), 606, .1)), (56, 0): rows((1, SHADE), (3, CREST)), (72, 52): rows((1, SHADE), (2, CREST))},
     [((56, 15), "front", 0, 3, "PPp..pPP .PP..PP.", letters("P e07cfa p 9a34c8")), ((56, 15), "right", 5, 3, "pPP .pP", letters("P e07cfa p 9a34c8")), ((56, 15), "left", 0, 3, "PPp Pp.", letters("P e07cfa p 9a34c8")),
      ((88, 22), "front", 0, 0, ".n..n. t.tt.t", letters("n 0c0a10 t d8d4c8")), ((88, 22), "right", 0, 1, "t.t.t.t.", letters("t c4c0b4")), ((88, 22), "left", 0, 1, ".t.t.t.t", letters("t c4c0b4"))], light=.7)


SHELL, RIM, DEEP = fur((150, 104, 156), 621, .07), fur((186, 142, 188), 622, .06), fur((74, 46, 84), 623, .08)


def shell(side, x, y, w, h, u, v):
    """Plates with a pale rim, a seam down the middle of each side; the lid's last rows are teeth over the lower half."""
    if side in ("top", "bottom"):
        if side == "bottom":
            return DEEP(side, x, y, w, h, u, v)
        ring = min(x, y, w - 1 - x, h - 1 - y)
        return (RIM if ring in (0, 4) else DEEP if ring == 5 and (x + y) % 3 == 0 else SHELL)(side, x, y, w, h, u, v)
    if h == 12 and y >= 8:
        return None if (x // 2 % 2) or y > 9 else DEEP(side, x, y, w, h, u, v) if y == 9 else RIM(side, x, y, w, h, u, v)
    if x in (0, w - 1) or y == 0 or (h == 8 and y == h - 1):
        return RIM(side, x, y, w, h, u, v)
    return (DEEP if x in (7, 8) and 2 <= y <= 5 or (y == 6 and h == 12 and 3 <= x <= 12) else SHELL)(side, x, y, w, h, u, v)


skin("shulker/shulker", (64, 64), shell, {(0, 52): fur((214, 206, 160), 624, .07)}, [((0, 52), "front", 0, 1, "kw..wk kw..wk ...... ..mm..", letters("k 2a2030 w f6f2dc m 9a8c62"))])


def pane(side, x, y, w, h, u, v):
    rim = x in (0, w - 1) or y in (0, h - 1)
    return (226, 214, 236) if rim and (x + y) % 5 else (250, 246, 255) if rim else (206, 190, 222) if x + y == 5 and x in (2, 3) else None


skin("end_crystal/end_crystal", (64, 32), nothing, {(0, 0): pane, (32, 0): sides(tones(hexes("a03c9c c95cc4 ea8ae2 ffd0fa"), 607, 2, .5))}, light=.3)


# the Blight: three heads of soot with cinders behind the eyes, and bones like burnt wood under them
SOOT, CHAR = patches(fur((38, 35, 42), 631, .16), fur((62, 58, 66), 632, .12), 633, .22, 3), bands(fur((52, 48, 56), 634, .14), fur((28, 26, 32), 635, .1), 636, 3)
EYES = letters("w fff4d8 o ffb25c d 0e0c12 t b4acb0 g 7c747c")
skin("wither/wither", (64, 64), SOOT, {(0, 16): CHAR, (0, 22): CHAR, (24, 22): fur((74, 68, 76), 637, .12), (12, 22): CHAR},
     [((0, 0), "front", 0, 2, "..d..d.. .owddwo. .dddddd. ..g..g.. .t.tt.t. .dddddd.", EYES), ((32, 0), "front", 0, 2, ".d..d. owddwo .d..d. .tttt.", EYES),
      ((0, 35), "front", 0, 2, "..d..d.. .owddwo. .dddddd. ..g..g.. .t.tt.t. .dddddd.", EYES)], light=.8)


# the gale: a cloud's head over rods of slate blue, and three rings of wind, mostly holes
MIST = bands(fur((196, 214, 224), 641, .1), fur((128, 158, 186), 642, .12), 643, 4)
skin("breeze/breeze", (32, 32), MIST, {(0, 17): bands(fur((122, 138, 176), 644, .12), fur((78, 92, 128), 645, .12), 646, 2), (4, 24): nothing},
     [((0, 0), "front", 0, 3, "dd....dd .ddccdd. ........ ..dddd..", letters("c 8fb4d2 d 34465e")),
      ((4, 24), "front", 0, 0, "ww......ww .www..www. ..........", letters("w f4fdff"))], light=.5)


def breath(seed, thick):
    def at(side, x, y, w, h, u, v):
        row = (y * 7 + seed) % 5
        if row > thick or (x + y * 5 + seed * 3 + "xxyyzz".find(side[:1]) * 4) % 11 > 6:
            return None
        return (232, 242, 248) if row == 0 else (186, 208, 224)
    return at


skin("breeze/breeze_wind", (128, 128), nothing, {(1, 83): breath(1, 2), (74, 28): breath(2, 1), (0, 0): breath(3, 1)}, light=.3)


# the gnarl: grey bark with long cracks, pale wood where it broke off, moss on its lower half, three eyes like embers
BARK = tones(hexes("3c3430 544a44 6a5f58 7e736b"), 661, 2, .5, (.16, .36, .32, .16))


def cracked(side, x, y, w, h, u, v):
    """Bark that runs up and down; the broken ends are pale rings."""
    if side in ("top", "bottom"):
        edge = min(x, y, w - 1 - x, d_of(h) - 1 - y)
        return (196, 182, 166) if edge == 1 else (164, 148, 134) if edge > 1 else BARK(side, x, y, w, h, u, v)
    n = _fields.setdefault((662, 2, .4), field(662, 64, 2, .4))[(v + y // 5) % 64][(u + x) % 64]
    return (48, 42, 40) if n < .17 else BARK(side, x, y, w, h, u, v)


def d_of(h):
    return h


def mossy(side, x, y, w, h, u, v):
    grown = _fields.setdefault((663, 2, .5), field(663, 64, 2, .5))[(v + y) % 64][(u + x) % 64]
    if side not in ("top", "bottom") and grown < .62 * (y / h) ** 1.4:
        return (124, 138, 118) if grown < .2 else (100, 114, 98)
    return cracked(side, x, y, w, h, u, v)


def twigs(mirror):
    """Bare branches, from the head's side up and out."""
    rows = "........#. .#......#. .##....##. ..#....#.. ..##..##.. #..#..#... ##.##.#... .####.#... ...####... .....##... ......##.. .......##. ........## ........##".split()
    def at(side, x, y, w, h, u, v):
        if side not in ("front", "back") or y >= len(rows) or w != 9:
            return None
        left = (side == "front") == mirror
        c = rows[y][1 + (x if left else 8 - x)]
        return (98, 88, 80) if c == "#" and (x + y) % 3 else (70, 62, 58) if c == "#" else None
    return at


skin("creaking/creaking", (64, 64), cracked, {(22, 13): mossy, (30, 40): mossy, (42, 40): mossy, (0, 34): mossy, (12, 40): twigs(False), (34, 12): twigs(True),
                                             (46, 0): ragged(cracked, 664, .4), (52, 19): ragged(mossy, 665, .4)},
     [((0, 0), "front", 0, 1, "...... .oe... ....oe ...... ..eo.. ......", letters("o e0641c e ffb04a"))], light=.8)


class Creatures(pc.Shapes):
    """A pack's shapes, but for those that are the game's own."""
    def __init__(self, find):
        super().__init__(find)
        t = self.tex("creeper/creeper")
        if t:
            boxes, *rest = self.out["PUFFCAP"]
            on = (0, 6, 0)
            boxes += [pc.bake(t, (0, 34), (-7, -10, -7), (14, 4, 14), on, part="HEAD"), pc.bake(t, (0, 53), (-5, -13, -5), (10, 3, 10), on, part="HEAD")]
            self.put("PUFFCAP", boxes, *rest)
        t = self.tex("warden/warden")
        if t:
            self.out["STONEGRIM"] = ([b for b in self.out["STONEGRIM"][0] if any(f and f.getextrema()[3][1] > 127 for f in b.faces)], *self.out["STONEGRIM"][1:])
        t = self.tex("wraith")
        if t:
            on = (0, -6, 0)
            self.put("WRAITH", [pc.bake(t, (32, 0), (-5, 0, -3), (10, 13, 6), on), pc.bake(t, (0, 34), (-6, 11, -4), (12, 13, 8), on), pc.bake(t, (0, 0), (-4, -8, -4), (8, 8, 8), on, part="HEAD"),
                                pc.bake(t, (44, 34), (-2, -1, -2), (3, 13, 3), (-6, -5, 0), part="ARM_R"), pc.bake(t, (44, 34), (-1, -1, -2), (3, 13, 3), (6, -5, 0), mirror=True, part="ARM_L")], 0, 28, 0)


def shapes():
    return Creatures(Sheets(SKINS)).out


def enums(path, start):
    """The names of the enum in a header that begins with `start`, in order."""
    t = open(os.path.join(HERE, "src", path), encoding="utf-8").read()
    t = re.sub(r"/\*.*?\*/", "", t[t.index("enum { " + start) + 6:], flags=re.S)
    return [n.strip() for n in t[:t.index("}")].split(",")][:-1]


def as_c():
    """src/creatures.c: the same tables as a pack's file has (textures.h), ready made."""
    data = pc.as_part(shapes())
    nf, nm, np, nd = struct.unpack_from("<4I", data)
    at = 16
    faces = [struct.unpack_from("<6BHI", data, at + 12 * i) for i in range(nf)]
    at += 12 * nf
    mods = [struct.unpack_from("<32sBBBbI", data, at + 40 * i) for i in range(nm)]
    at += 40 * nm
    parts = [struct.unpack_from("<7hBB6H", data, at + 28 * i) for i in range(np)]
    at += 28 * np
    dots = struct.unpack("<%dH" % (nd // 2), data[at:at + nd])
    text = lambda p: open(os.path.join(HERE, "src", p), encoding="utf-8").read()
    beasts = re.search(r"NAME\[A_KINDS\] = \{(.*?)\}", text("animals.c"), re.S).group(1)
    ids = dict(zip(re.findall(r'"([^"]+)"', beasts.upper()), enums("animals.h", "A_")))
    ids.update({n.upper(): i for i, n in re.findall(r'\[(F_\w+)\] = \{"([^"]+)"', text("foes.c"))})
    looks = {}
    for i, m in enumerate(mods):
        name, _, look = m[0].rstrip(b"\0").decode().partition("/")
        looks.setdefault(ids[name], {})[int(look or 0)] = i + 1
    missing = (set(enums("animals.h", "A_")) | set(enums("foes.h", "F_"))) - set(looks)
    assert not missing, missing
    table = lambda c: "".join("    [%s] = {%s},\n" % (k, ", ".join("[%d] = %d" % q for q in sorted(v.items()))) for k, v in looks.items() if k[:2] == c)
    lines = lambda v, n: "".join("    " + " ".join(q + "," for q in v[i:i + n]) + "\n" for i in range(0, len(v), n))
    head = "/* Made by art/make_creatures.py: the creatures' shapes and skins. Change them there. */\n"
    c = head + """#include "creatures.h"
#include "animals.h"
#include "foes.h"

/* each side's colours, then a byte a dot, low byte first */
static const uint16_t D[] = {
""" + lines(["0x%04X" % d for d in dots], 16) + """};

const PicFace OWN_FACES[OWN_FACE_COUNT] = {
""" + lines(["{%d, %d, %d, %d, %d, %d, %d, D + %d, (const uint8_t *)(D + %d)}" % (*q[:7], q[7] // 2, q[7] // 2 + q[4]) for q in faces], 2) + """};

static const PicPart P[] = {
""" + lines(["{%s, {%s}}" % (", ".join(map(str, q[:9])), ", ".join(map(str, q[9:]))) for q in parts], 1) + """};

const PicModel OWN_MODELS[] = {
""" + lines(["{P + %d, %d, %d, %d, %d}" % (m[5], *m[1:5]) for m in mods], 4) + """};

const uint8_t OWN_OF_ANIMAL[A_KINDS][PIC_LOOKS] = {
""" + table("A_") + """};
const uint8_t OWN_OF_FOE[F_KINDS][PIC_LOOKS] = {
""" + table("F_") + "};\n"
    h = head + """#ifndef TERRANE_CREATURES_H
#define TERRANE_CREATURES_H
#include "animals.h"
#include "foes.h"
#include "textures.h"

#define OWN_FACE_COUNT %d
extern const PicFace OWN_FACES[OWN_FACE_COUNT];
extern const PicModel OWN_MODELS[];
/* which model a creature's look is, from 1 (0: as look 0) */
extern const uint8_t OWN_OF_ANIMAL[A_KINDS][PIC_LOOKS], OWN_OF_FOE[F_KINDS][PIC_LOOKS];

#endif
""" % nf
    for name, t in (("creatures.c", c), ("creatures.h", h)):
        open(os.path.join(HERE, "src", name), "w", encoding="utf-8", newline="\n").write(t)
    print("wrote src/creatures.c, .h: %d looks, %d boxes, %d sides, %d KB" % (nm, np, nf, nd >> 10))


def main():
    a = sys.argv[1:]
    if not a:
        as_c()
    if a[:1] == ["--sheets"]:
        os.makedirs(a[1], exist_ok=True)
        s = Sheets(SKINS)
        for n in SKINS:
            s(n).save(os.path.join(a[1], n.replace("/", "_") + ".png"))
    elif a[:1] == ["--file"]:
        import make_textures as mt
        open(a[1], "wb").write(mt.as_file([], shapes()))
        print(len(shapes()), "looks,", os.path.getsize(a[1]), "bytes")


if __name__ == "__main__":
    main()
