"""The creatures of a texture pack, for tools/make_textures.py: which boxes each of the game's
creatures is made of when it wears a pack's pictures, and where on them every side of a box is.
Packs keep a creature's picture (textures/entity/...) unfolded: round a box w across, h high and
d deep at (u, v), its top and bottom stand in a row d high and its sides in a row h high under it.

Places here are as packs' makers count them: x across, y DOWN from 24 over the ground, z to the
BACK, in dots; at() moves and turns a box with the part it hangs on. bake() turns that into the
game's way (x across, y up from the feet, z forward) and cuts a picture for each side."""
import math, os, re, struct
from PIL import Image

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NONE, COLOURS, MOST = 0xFFFF, 32, 15


def kinds(path):
    """The P_* numbers of animals.c or foes.c."""
    text = open(os.path.join(HERE, "src", path), encoding="utf-8").read()
    text = re.sub(r"/\*.*?\*/", "", text[text.index("enum { P_BODY"):], flags=re.S)
    return {n.strip()[2:]: i for i, n in enumerate(text[text.index("{") + 1:text.index("}")].split(","))}


class Box:
    """In the game's way: middle and half sizes in dots, a picture (or None) for each side
    (-x +x -y +y -z +z), what it moves with, how it leans (degrees, forward ends up)."""
    def __init__(self, mid, half, faces, part="BODY", tilt=0, glow=0):
        self.mid, self.half, self.faces, self.part, self.tilt, self.glow = list(mid), list(half), faces, part, tilt, glow

    def but(self, **k):
        b = Box(self.mid, self.half, list(self.faces), self.part, self.tilt, self.glow)
        for n, v in k.items():
            setattr(b, n, v)
        return b


def bake(tex, uv, at, size, on=(0, 0, 0), turn=0, lean=0, mirror=False, grow=0, part="BODY", glow=0):
    """The box of `size` with its first corner `at` (from the joint `on`), unfolded at uv on tex;
    turned about the joint by `turn` (0, 90 or -90 degrees round x), then leaning `lean` more."""
    (u, v), (w, h, d) = uv, size
    c, s = {0: (1, 0), 90: (0, 1), -90: (0, -1)}[turn]
    px = tex.load()

    def dot(face, i, j):
        """texel (i, j) of the picture's side: 'e' x least, 'n' z least, 'w' x most, 's' z most, 't' top, 'b' bottom"""
        x, y = {"e": (u, v + d), "n": (u + d, v + d), "w": (u + d + w, v + d), "s": (u + 2 * d + w, v + d), "t": (u + d, v), "b": (u + d + w, v)}[face]
        x, y = x + i, y + j
        return px[x, y] if 0 <= x < tex.width and 0 <= y < tex.height else (0, 0, 0, 0)

    def look(x, y, z, nx, ny, nz):
        """the colour at (x, y, z) in the box's own way (from its first corner), on the side facing n"""
        if mirror:
            x, nx = w - x, -nx
        i, j, k = min(w - 1, int(x)), min(h - 1, int(y)), min(d - 1, int(z))
        if nx:
            return dot("e", d - 1 - k, j) if nx < 0 else dot("w", k, j)
        if nz:
            return dot("n", i, j) if nz < 0 else dot("s", w - 1 - i, j)
        return dot("t", i, d - 1 - k) if ny < 0 else dot("b", i, d - 1 - k)

    # the box's size and middle, turned
    mx, my, mz = at[0] + w / 2, at[1] + h / 2, at[2] + d / 2
    ty, tz = my * c - mz * s, my * s + mz * c
    W, H, D = w, (h if c else d), (d if c else h)
    faces = []
    for f in range(6):
        across, down = (D if f < 2 else W), (D if f >> 1 == 1 else H)
        if not across or not down:
            faces.append(None)
            continue
        im = Image.new("RGBA", (across, down))
        out = im.load()
        for i in range(across):
            for j in range(down):
                # a point of the side, in the game's way from the middle; then the model's; then unturned
                sign = 1 if f & 1 else -1
                gx, gy, gz = [(sign * W / 2, H / 2 - j - .5, i + .5 - D / 2), (i + .5 - W / 2, sign * H / 2, j + .5 - D / 2),
                              (i + .5 - W / 2, H / 2 - j - .5, sign * D / 2)][f >> 1]
                n = [0, 0, 0]
                n[f >> 1] = sign
                (x, y, z), (nx, ny, nz) = (-gx, -gy, -gz), (-n[0], -n[1], -n[2])
                y, z, ny, nz = y * c + z * s, z * c - y * s, ny * c + nz * s, nz * c - ny * s
                e = 1e-6
                out[i, j] = look(max(0, x + w / 2 - e), max(0, y + h / 2 - e), max(0, z + d / 2 - e), round(nx), round(ny), round(nz))
        faces.append(im)
    if lean:
        a = math.radians(lean)
        ty, tz = ty * math.cos(a) - tz * math.sin(a), ty * math.sin(a) + tz * math.cos(a)
    return Box((-(on[0] + mx), 24 - (on[1] + ty), -(on[2] + tz)), (W / 2 + grow, H / 2 + grow, D / 2 + grow), faces, part, -lean, glow)


def plain(mid, size, colour, part, glow=0):
    """A box of one colour, in the game's way (what they hold)."""
    return Box(mid, [q / 2 for q in size], [Image.new("RGBA", (1, 1), colour + (255,))] * 6, part, 0, glow)


def over(under, upper):
    """The two in one: upper's pictures over under's, middle on middle where they differ in size."""
    faces = []
    for a, b in zip(under.faces, upper.faces):
        if a and b:
            w, h = max(a.width, b.width), max(a.height, b.height)
            im = Image.new("RGBA", (w, h))
            im.paste(a, ((w - a.width) // 2, 0))
            top = Image.new("RGBA", (w, h))
            top.paste(b, ((w - b.width) // 2, 0))
            im = Image.alpha_composite(im, top)
        faces.append(im if a and b else a or b)
    return upper.but(faces=faces)


def aside(b):
    """For what the game turns a quarter round itself (wings, spiders' legs): its sides as seen then."""
    l, r, bottom, top, back, front = b.faces
    flip = lambda im: im and im.transpose(Image.FLIP_LEFT_RIGHT)
    round_ = lambda im: im and im.transpose(Image.ROTATE_90)
    return b.but(faces=[front, back, round_(bottom), round_(top), flip(l), flip(r)])


def sized(boxes, k):
    return [b.but(mid=[q * k for q in b.mid], half=[q * k for q in b.half]) for b in boxes]


def tinted(im, c):
    r, g, b, a = im.split()
    return Image.merge("RGBA", [ch.point(lambda v, k=k: v * k // 255) for ch, k in zip((r, g, b), c)] + [a])


# collars, banners, beds: the colours of wool (animals.h WOOL_*)
WOOLS = (232, 234, 236), (176, 46, 38), (246, 198, 48), (62, 78, 172), (94, 124, 32), (34, 34, 40)


class Shapes:
    """The creatures a pack has pictures for: {name: (boxes, hip, shoulder, neck)}."""
    def __init__(self, find):
        self.find, self.out = find, {}
        for make in (self.folk, self.beasts, self.others, self.undead, self.monsters):
            make()

    def tex(self, *names):
        """The first of the names the pack has, at the size the unfolding is counted in."""
        for n in names:
            im = self.find(n.split(":")[0])
            if im:
                wide = int(n.split(":")[1]) if ":" in n else 64
                if im.width != wide:
                    im = im.resize((wide, max(1, im.height * wide // im.width)), Image.NEAREST if im.width < wide else Image.BOX)
                return im
        return None

    def worn(self, base, *upper):
        for n in upper:
            im = self.tex(n)
            if base and im and im.size == base.size:
                base = Image.alpha_composite(base, im)
        return base

    def put(self, name, boxes, hip=0, shoulder=0, neck=0):
        assert len(boxes) <= MOST, (name, len(boxes))
        self.out[name] = (boxes, hip, shoulder, neck)

    def wilds(self):
        """Bees (/1 with pollen, /2 cross), the white bear, frogs (/1 of the warm forests), waders (/1 cold, /2 the saddle)."""
        for k, pic in enumerate(("bee/bee", "bee/bee_nectar", "bee/bee_angry")):
            t = self.tex(pic)
            if t:
                on = (0, 19, 0)
                self.put("BEE" + ("/%d" % k if k else ""), [
                    bake(t, (0, 0), (-3.5, -4, -5), (7, 7, 10), on), bake(t, (26, 7), (0, -1, 5), (0, 1, 2), on),
                    bake(t, (2, 0), (1.5, -4, -8), (1, 2, 3), on), bake(t, (2, 3), (-2.5, -4, -8), (1, 2, 3), on), bake(t, (26, 1), (-3.5, 3, -2), (7, 2, 0), on),
                    bake(t, (0, 18), (-9, 0, 0), (9, 0, 6), (-1.5, 15, -3), part="WING"), bake(t, (0, 18), (0, 0, 0), (9, 0, 6), (1.5, 15, -3), mirror=True, part="WING")], 0, 0, 0)
        t = self.tex("bear/polarbear:128")
        if t:
            on = (0, 10, -16)
            legs = [bake(t, uv, (-2, 0, -2), size, (x, 14, z), part=p) for uv, size, x, z, p in (
                ((50, 22), (4, 10, 8), -4.5, 6, "LEFT"), ((50, 22), (4, 10, 8), 4.5, 6, "RIGHT"), ((50, 40), (4, 10, 6), -3.5, -8, "RIGHT"), ((50, 40), (4, 10, 6), 3.5, -8, "LEFT"))]
            self.put("POLAR BEAR", [bake(t, (0, 19), (-5, -13, -7), (14, 14, 11), (-2, 9, 12), 90), bake(t, (39, 0), (-4, -25, -7), (12, 12, 10), (-2, 9, 12), 90),
                                    bake(t, (0, 0), (-3.5, -3, -3), (7, 7, 7), on, part="HEAD"), bake(t, (0, 44), (-2.5, 1, -6), (5, 3, 3), on, part="HEAD"),
                                    bake(t, (26, 0), (-4.5, -4, -1), (2, 2, 1), on, part="EARS"), bake(t, (26, 0), (2.5, -4, -1), (2, 2, 1), on, mirror=True, part="EARS")] + legs, 10, 0, 13)
        for k, pic in enumerate(("frog/temperate_frog:48", "frog/warm_frog:48")):
            t = self.tex(pic)
            if t:
                feet = [bake(t, uv, (-4, 0, -4), (8, 0, 8), j, part=p) for uv, j, p in (((2, 32), (5.5, 23.9, 4), "LEFT"), ((18, 32), (-5.5, 23.9, 4), "RIGHT"),
                                                                                       ((18, 40), (4, 23.9, -3.5), "RIGHT"), ((2, 40), (-4, 23.9, -3.5), "LEFT"))]
                legs = [bake(t, uv, (-1, 0, z), size, j, part=p) for uv, z, size, j, p in (((14, 25), -2, (3, 3, 4), (3.5, 21, 4), "LEFT"), ((0, 25), -2, (3, 3, 4), (-4.5, 21, 4), "RIGHT"),
                                                                                          ((0, 32), -1, (2, 3, 3), (4, 21, -2.5), "RIGHT"), ((0, 38), -1, (2, 3, 3), (-4, 21, -2.5), "LEFT"))]
                self.put("FROG" + ("/%d" % k if k else ""), [bake(t, (3, 1), (-3.5, 0, 0), (7, 3, 9), (0, 20, -4)), bake(t, (0, 13), (-3.5, 0, 0), (7, 3, 9), (0, 17, -4)),
                                                             bake(t, (0, 0), (-1.5, 0, 0), (3, 2, 3), (-2, 15, -3)), bake(t, (0, 5), (-1.5, 0, 0), (3, 2, 3), (2, 15, -3))] + legs + feet, 0, 0, 0)
        for k, pic in enumerate(("strider/strider", "strider/strider_cold", "strider/strider_saddle")):
            t = self.tex(pic)
            if not t:
                continue
            body = bake(t, (0, 0), (-8, -6, -8), (16, 14, 16), (0, 1, 0), grow=.4 if k == 2 else 0)
            hair = []
            for v, high, out in ((33, 27.5, 8.2), (65, 20, 8.7)) if k < 2 else ():      # strands that hang down its sides
                im = t.crop((32, v, 44, v + 16)).transpose(Image.ROTATE_90)
                if im.getextrema()[3][1] > 127:
                    hair += [Box([x * out, high - 6, 0], [.05, 6, 8], [im, im, None, None, None, None]) for x in (-1, 1)]
            self.put("WADER" + ("/%d" % k if k else ""), [body] + hair + ([] if k == 2 else [
                bake(t, (0, 32), (-2, 0, -2), (4, 16, 4), (-4, 8, 0), part="RIGHT"), bake(t, (0, 55), (-2, 0, -2), (4, 16, 4), (4, 8, 0), part="LEFT")]), 16, 0, 0)

    # ---- the village: work (animals.h JOB_*) and kind of land (village.c STYLE) ----
    def folk(self):
        base = self.tex("villager/villager")
        lands = "plains taiga snow plains desert savanna jungle taiga".split()
        for land, kind in enumerate(lands):
            for job, work in enumerate("farmer librarian cleric weaponsmith butcher cartographer fletcher mason".split()):
                if not base:
                    return
                t = self.worn(base, "villager/type/" + kind, "villager/profession/" + work)
                self.put("HEARTHLING/%d" % (job + land * 5 if job < 5 else 35 + job + land * 3), self.villager(t, rim=1), 12, 0, 0)

            self.put("HEARTHLING/%d" % (64 + land), self.villager(self.worn(base, "villager/type/" + kind)), 12, 0, 0)     # no work
        t = self.tex("wandering_trader", "wandering_trader/wandering_trader")
        if t:
            if base and not t.getpixel((10, 12))[3]:       # (ours is only its clothes)
                t = Image.alpha_composite(base, t)
            self.put("TRADER", self.villager(t), 12, 0, 0)

    def villager(self, t, rim=0, arms=1):
        head = over(bake(t, (0, 0), (-4, -10, -4), (8, 10, 8), part="HEAD"), bake(t, (32, 0), (-4, -10, -4), (8, 10, 8), grow=.5, part="HEAD"))
        out = [over(self.long(bake(t, (16, 20), (-4, 0, -3), (8, 12, 6)), 20), bake(t, (0, 38), (-4, 0, -3), (8, 20, 6), grow=.25)), head,
               bake(t, (24, 0), (-1, -1, -6), (2, 4, 2), (0, -2, 0), part="HEAD"),
               bake(t, (0, 22), (-2, 0, -2), (4, 12, 4), (-2, 12, 0), part=self.right), bake(t, (0, 22), (-2, 0, -2), (4, 12, 4), (2, 12, 0), mirror=True, part=self.left)]
        if arms:
            for uv, a, size, m in (((44, 22), (-8, -2, -2), (4, 8, 4), 0), ((44, 22), (4, -2, -2), (4, 8, 4), 1), ((40, 38), (-4, 2, -2), (8, 4, 4), 0)):
                out.append(bake(t, uv, a, size, (0, 3, -1), lean=-43, mirror=bool(m)))
        if rim:
            r = bake(t, (30, 47), (-8, -8, -6), (16, 16, 1), turn=-90, part="HEAD")
            if any(f and f.getextrema()[3][1] > 127 for f in r.faces):
                out.append(r)
        return out
    left, right = "LEFT", "RIGHT"

    @staticmethod
    def long(b, h):
        """b with its sides made h long, with nothing on the new part."""
        faces = list(b.faces)
        for f in (0, 1, 4, 5):
            im = Image.new("RGBA", (faces[f].width, h))
            im.paste(faces[f], (0, 0))
            faces[f] = im
        return b.but(faces=faces)

    def four(self, t, uv, at, size, x, y, front, back, grow=0, mirror=True):
        """Four legs, in the game's order of steps."""
        return [bake(t, uv, at, size, (sx * x, y, z), mirror=mirror and sx > 0, grow=grow, part=self.left if (sx > 0) == (z == front) else self.right)
                for z in (front, back) for sx in (1, -1)]

    # ---- those of the fields ----
    def beasts(self):
        t = self.tex("cow/cow", "cow/temperate_cow")
        if t:
            on = (0, 4, -8)
            self.put("COW", [bake(t, (18, 4), (-6, -10, -7), (12, 18, 10), (0, 5, 2), 90), bake(t, (52, 0), (-2, 2, -8), (4, 6, 1), (0, 5, 2), 90),
                             bake(t, (0, 0), (-4, -4, -6), (8, 8, 6), on, part="HEAD"), bake(t, (22, 0), (-5, -5, -4), (1, 3, 1), on, part="HEAD"),
                             bake(t, (22, 0), (4, -5, -4), (1, 3, 1), on, part="HEAD")] + self.four(t, (0, 16), (-2, 0, -2), (4, 12, 4), 4, 12, -6, 7), 12, 0, 8)
        t = self.tex("pig/pig", "pig/temperate_pig")
        if t:
            on = (0, 12, -6)
            self.put("PIG", [bake(t, (28, 8), (-5, -10, -7), (10, 16, 8), (0, 11, 2), 90), bake(t, (0, 0), (-4, -4, -8), (8, 8, 8), on, part="HEAD"),
                             bake(t, (16, 16), (-2, 0, -9), (4, 3, 1), on, part="HEAD")] + self.four(t, (0, 16), (-2, 0, -2), (4, 6, 4), 3, 18, -5, 7), 6, 0, 6)
        t, wool = self.tex("sheep/sheep"), self.tex("sheep/sheep_fur", "sheep/sheep_wool")
        if t:
            on = (0, 6, -8)
            head = bake(t, (0, 0), (-3, -4, -6), (6, 6, 8), on, part="HEAD")
            bare = [bake(t, (28, 8), (-4, -10, -7), (8, 16, 6), (0, 5, 2), 90), head] + self.four(t, (0, 16), (-2, 0, -2), (4, 12, 4), 3, 12, -5, 7)
            self.put("SHEEP/1", bare, 12, 0, 8)
            if wool:
                self.put("SHEEP", [bake(wool, (28, 8), (-4, -10, -7), (8, 16, 6), (0, 5, 2), 90, grow=1.75)] + bare[1:] +
                         [bake(wool, (0, 0), (-3, -4, -4), (6, 6, 6), on, grow=.6, part="HEAD")] +
                         self.four(wool, (0, 16), (-2, 0, -2), (4, 6, 4), 3, 12, -5, 7, grow=.5), 12, 0, 8)
            else:
                self.put("SHEEP", bare, 12, 0, 8)
        t = self.tex("chicken", "chicken/temperate_chicken", "chicken/chicken")
        if t:
            on = (0, 15, -4)
            self.put("CHICKEN", [bake(t, (0, 9), (-3, -4, -3), (6, 8, 6), (0, 16, 0), 90), bake(t, (0, 0), (-2, -6, -2), (4, 6, 3), on, part="HEAD"),
                                 bake(t, (14, 0), (-2, -4, -4), (4, 2, 2), on, part="HEAD"), bake(t, (14, 4), (-1, -2, -3), (2, 2, 2), on, part="HEAD"),
                                 bake(t, (24, 13), (0, 0, -3), (1, 4, 6), (-4, 13, 0)), bake(t, (24, 13), (-1, 0, -3), (1, 4, 6), (4, 13, 0), mirror=True),
                                 bake(t, (26, 0), (-1, 0, -3), (3, 5, 3), (-2, 19, 1), part="RIGHT"), bake(t, (26, 0), (-1, 0, -3), (3, 5, 3), (1, 19, 1), part="LEFT")], 5, 0, 4)
        for k, names in enumerate((("brown", "rabbit_brown"), ("white", "rabbit_white"), ("gold", "rabbit_gold"))):      # (by the land they live in)
            t = self.tex(*["rabbit/" + n for n in names])
            if not t:
                continue
            on = (0, 16, -1)
            self.put("TUMBLER" + ("/%d" % k if k else ""), [bake(t, (0, 0), (-3, -2, -10), (6, 5, 10), (0, 19, 8), lean=-20), bake(t, (32, 0), (-2.5, -4, -5), (5, 4, 5), on, part="HEAD"),
                                 bake(t, (52, 0), (-2.5, -9, -1), (2, 5, 1), on, part="EARS"), bake(t, (58, 0), (.5, -9, -1), (2, 5, 1), on, part="EARS"),
                                 bake(t, (32, 9), (-.5, -2.5, -5.5), (1, 1, 1), on, part="HEAD"), bake(t, (52, 6), (-1.5, -1.5, 0), (3, 3, 2), (0, 20, 7), lean=-20, part="TAIL"),
                                 bake(t, (30, 15), (-1, 0, 0), (2, 4, 5), (3, 17.5, 3.7), lean=-20, part="LEFT"), bake(t, (16, 15), (-1, 0, 0), (2, 4, 5), (-3, 17.5, 3.7), lean=-20, part="RIGHT"),
                                 bake(t, (26, 24), (-1, 5.5, -3.7), (2, 1, 7), (3, 17.5, 3.7), part="LEFT"), bake(t, (8, 24), (-1, 5.5, -3.7), (2, 1, 7), (-3, 17.5, 3.7), part="RIGHT"),
                                 bake(t, (8, 15), (-1, 0, -1), (2, 7, 2), (3, 17, -1), lean=-11, part="RIGHT"), bake(t, (0, 15), (-1, 0, -1), (2, 7, 2), (-3, 17, -1), lean=-11, part="LEFT")], 0, 0, 1)
        t = self.tex("turtle/big_sea_turtle:128")
        if t:
            on = (0, 11, -10)
            self.put("SHELLBACK", sized([bake(t, (7, 37), (-9.5, 3, -10), (19, 20, 6), on, 90), bake(t, (31, 1), (-5.5, 3, -13), (11, 18, 3), on, 90),
                                         bake(t, (3, 0), (-3, -1, -3), (6, 5, 6), (0, 19, -10), part="HEAD"),
                                         bake(t, (1, 23), (-2, 0, 0), (4, 1, 10), (-3.5, 22, 11), part="RIGHT"), bake(t, (1, 12), (-2, 0, 0), (4, 1, 10), (3.5, 22, 11), part="LEFT"),
                                         bake(t, (27, 30), (-13, 0, -2), (13, 1, 5), (-5, 21, -4), part="LEFT"), bake(t, (27, 24), (0, 0, -2), (13, 1, 5), (5, 21, -4), part="RIGHT")], .8), 0, 0, 8)

    # ---- those you win over, and the rest ----
    def others(self):
        for name, wild, ring in (("WOLF", ("wolf/wolf",), None), ("WOLF/1", ("wolf/wolf_tame", "wolf/wolf"), "wolf/wolf_collar")):
            t, collar = self.tex(*wild), ring and self.tex(ring)
            if not t:
                break
            if collar and collar.size == t.size:
                t = Image.alpha_composite(t, tinted(collar, (176, 46, 38)))
            on = (-1, 13.5, -7)
            legs = [bake(t, (0, 18), (0, 0, -1), (2, 8, 2), (x, 16, z), part=p) for x, z, p in ((-2.5, 7, "LEFT"), (.5, 7, "RIGHT"), (-2.5, -4, "RIGHT"), (.5, -4, "LEFT"))]
            self.put(name, [bake(t, (18, 14), (-3, -2, -3), (6, 9, 6), (0, 14, 2), 90), bake(t, (21, 0), (-3, -3, -3), (8, 6, 7), (-1, 14, -3), 90),
                            bake(t, (0, 0), (-2, -3, -2), (6, 6, 4), on, part="HEAD"), bake(t, (0, 10), (-.5, 0, -5), (3, 3, 4), on, part="HEAD"),
                            bake(t, (16, 14), (-2, -5, 0), (2, 2, 1), on, part="EARS"), bake(t, (16, 14), (2, -5, 0), (2, 2, 1), on, part="EARS"),
                            bake(t, (9, 18), (0, 0, -1), (2, 8, 2), (-1, 12, 8), lean=55, part="TAIL")] + legs, 8, 0, 7)
        # yours: a collar in each colour of wool (WOLF/2 to /7, CAT/8 to /13), and a wolf's armour (WOLF/8), each alone
        for k, c in enumerate(WOOLS):
            ring = [Image.new("RGBA", (1, 1), c + (255,))] * 6
            if "WOLF" in self.out:
                self.put("WOLF/%d" % (2 + k), [bake(Image.new("RGBA", (64, 32)), (0, 0), (-3, -2, -3), (8, 1, 7), (-1, 14, -3), 90, grow=.25).but(faces=ring)], 8, 0, 7)
            if self.tex("cat/red", "cat/tabby"):
                self.put("CAT/%d" % (8 + k), sized([bake(Image.new("RGBA", (64, 32)), (0, 0), (-2, 3, -8), (4, 1, 6), (0, 12, -10), 90, grow=.25).but(faces=ring)], .85), 7, 0, 7)
        t = self.tex("equipment/wolf_body/armadillo_scute", "wolf/wolf_armor")
        if t:
            self.put("WOLF/8", [bake(t, (18, 14), (-3, -2, -3), (6, 9, 6), (0, 14, 2), 90, grow=.3), bake(t, (21, 0), (-3, -3, -3), (8, 6, 7), (-1, 14, -3), 90, grow=.35),
                                bake(t, (0, 0), (-2, -3, -2), (6, 6, 4), (-1, 13.5, -7), grow=.3, part="HEAD")], 8, 0, 7)
        for k, names in enumerate((("parrot_red_blue",), ("parrot_blue",), ("parrot_green",), ("parrot_yellow_blue",), ("parrot_grey",))):
            t = self.tex(*["parrot/" + n + ":32" for n in names])
            if t:
                on = (0, 15.69, -2.76)
                self.put("PARROT" + ("/%d" % k if k else ""), [
                    bake(t, (2, 8), (-1.5, 0, -1.5), (3, 6, 3), (0, 16.5, -3), lean=28), bake(t, (22, 1), (-1.5, -1, -1), (3, 4, 1), (0, 21.07, 1.16), lean=58),
                    bake(t, (19, 8), (-.5, 0, -1.5), (1, 5, 3), (1.5, 16.94, -2.76), lean=40, part="WING"), bake(t, (19, 8), (-.5, 0, -1.5), (1, 5, 3), (-1.5, 16.94, -2.76), lean=40, part="WING"),
                    bake(t, (2, 2), (-1, -1.5, -1), (2, 3, 2), on, part="HEAD"), bake(t, (10, 0), (-1, -2.5, -3), (2, 1, 4), on, part="HEAD"),
                    bake(t, (11, 7), (-.5, -1.5, -2), (1, 2, 1), on, part="HEAD"), bake(t, (16, 7), (-.5, -1.75, -2.95), (1, 2, 1), on, part="HEAD"),
                    bake(t, (2, 18), (0, -6.15, -1.85), (0, 5, 4), on, part="EARS"), bake(t, (14, 18), (-.5, 0, -.5), (1, 2, 1), (1, 22, -1.05)), bake(t, (14, 18), (-.5, 0, -.5), (1, 2, 1), (-1, 22, -1.05))], 0, 0, 3)
        for k, names in enumerate((("fox",), ("snow_fox", "fox_snow"))):
            t = self.tex(*["fox/" + n + ":48" for n in names])
            if t:
                on = (-1, 16.5, -3)
                legs = [bake(t, uv, (2, .5, -1), (2, 6, 2), (x, 17.5, z), part=p) for uv, x, z, p in (((4, 24), -5, 7, "LEFT"), ((13, 24), -1, 7, "RIGHT"), ((4, 24), -5, 0, "RIGHT"), ((13, 24), -1, 0, "LEFT"))]
                self.put("FOX" + ("/%d" % k if k else ""), sized([
                    bake(t, (24, 15), (-3, 4, -3.5), (6, 11, 6), (0, 16, -6), 90), bake(t, (1, 5), (-3, -2, -5), (8, 6, 6), on, part="HEAD"),
                    bake(t, (6, 18), (-1, 2.01, -8), (4, 2, 3), on, part="HEAD"), bake(t, (8, 1), (-3, -4, -4), (2, 2, 1), on, part="EARS"), bake(t, (15, 1), (3, -4, -4), (2, 2, 1), on, part="EARS"),
                    bake(t, (30, 0), (2, 0, -1), (4, 9, 5), (-4, 17, 9), 90, part="TAIL")] + legs, .9), 6, 0, 3)
        coats = ("cat/red", "cat/tabby"), ("cat/tabby",), ("cat/all_black", "cat/black"), ("cat/siamese",)
        for name, ring, coat in [("CAT" + ("/%d" % (2 * k + own) if k or own else ""), own and "cat/cat_collar", c) for k, c in enumerate(coats) for own in (0, 1)]:
            t, collar = self.tex(*coat), ring and self.tex(ring)
            if not t:
                continue
            if collar and collar.size == t.size:
                t = Image.alpha_composite(t, tinted(collar, (60, 110, 190)))
            on = (0, 15, -9)
            legs = [bake(t, (8, 13), (-1, 0, 1), (2, 6, 2), (x, 18, 5), part=p) for x, p in ((1.1, "RIGHT"), (-1.1, "LEFT"))] + \
                   [bake(t, (40, 0), (-1, 0, 0), (2, 10, 2), (x, 14.1, -5), part=p) for x, p in ((1.2, "LEFT"), (-1.2, "RIGHT"))]
            self.put(name, sized([bake(t, (20, 0), (-2, 3, -8), (4, 16, 6), (0, 12, -10), 90), bake(t, (0, 0), (-2.5, -2, -3), (5, 4, 5), on, part="HEAD"),
                                  bake(t, (0, 24), (-1.5, 0, -4), (3, 2, 2), on, part="HEAD"), bake(t, (0, 10), (-2, -3, 0), (1, 1, 2), on, part="EARS"),
                                  bake(t, (6, 10), (1, -3, 0), (1, 1, 2), on, part="EARS"), bake(t, (0, 15), (-.5, 0, 0), (1, 8, 1), (0, 15, 8), lean=52, part="TAIL"),
                                  bake(t, (4, 15), (-.5, 0, 0), (1, 8, 1), (0, 19.5, 14), lean=80, part="TAIL")] + legs, .85), 7, 0, 7)
        t = self.tex("goat/goat")
        if t:
            on = (1, 14, 0)
            head = [bake(t, (34, 46), (-3, -4, -8), (5, 7, 10), (1, 6, -8), lean=55, part="HEAD"), bake(t, (2, 61), (-6, -11, -10), (3, 2, 1), on, part="HEAD"),
                    bake(t, (2, 61), (2, -11, -10), (3, 2, 1), on, mirror=True, part="HEAD"), bake(t, (23, 52), (-.5, -3, -14), (0, 7, 5), on, part="HEAD"),
                    bake(t, (12, 55), (0, -16, -10), (2, 7, 2), on, part="HEAD"), bake(t, (12, 55), (-3, -16, -10), (2, 7, 2), on, part="HEAD")]
            legs = [bake(t, uv, at, size, j, part=p) for uv, at, size, j, p in (
                ((36, 29), (0, 4, 0), (3, 6, 3), (1, 14, 4), "RIGHT"), ((49, 29), (0, 4, 0), (3, 6, 3), (-3, 14, 4), "LEFT"),
                ((49, 2), (0, 0, 0), (3, 10, 3), (1, 14, -6), "LEFT"), ((35, 2), (0, 0, 0), (3, 10, 3), (-3, 14, -6), "RIGHT"))]
            self.put("GOAT", [bake(t, (1, 1), (-4, -17, -7), (9, 11, 16), (0, 24, 0)), bake(t, (0, 28), (-5, -18, -8), (11, 14, 11), (0, 24, 0))] + head + legs, 10, 0, 8)
        self.horses()
        self.wilds()
        for name, pic, glow in (("SQUID", "squid/squid", 0), ("SQUID/1", "squid/glow_squid", 1)):
            t = self.tex(pic)
            if not t:
                continue
            legs = [bake(t, (48, 0), (-1, 0, -1), (2, 18, 2), (round(5 * math.cos(k * math.pi / 4), 1), 15 - 2, round(5 * math.sin(k * math.pi / 4), 1)), part=self.left if k & 1 else self.right, glow=glow)
                    for k in range(8)]
            self.put(name, [b.but(mid=[b.mid[0], b.mid[1] + 6, b.mid[2]]) for b in sized([bake(t, (0, 0), (-6, -8, -6), (12, 16, 12), (0, 5, 0), glow=glow)] + legs, .6)], 13, 0, 0)
        t = self.tex("fish/cod:32")
        if t:
            on = (0, 22, 0)
            self.put("COD", sized([bake(t, (0, 0), (-1, -2, 0), (2, 4, 7), on), bake(t, (11, 0), (-1, -2, -3), (2, 4, 3), on),
                                   bake(t, (22, 3), (0, -2, 0), (0, 4, 4), (0, 22, 7), part="TAIL"), bake(t, (20, -6), (0, -1, -1), (0, 1, 6), (0, 20, 0))], .9), 0, 0, 0)
        t = self.tex("fish/salmon:32")
        if t:
            on = (0, 20, 0)
            self.put("SALMON", sized([bake(t, (0, 0), (-1.5, -2.5, 0), (3, 5, 8), on), bake(t, (0, 13), (-1.5, -2.5, 0), (3, 5, 8), (0, 20, 8)), bake(t, (22, 0), (-1, -2, -3), (2, 4, 3), on),
                                      bake(t, (20, 10), (0, -2.5, 0), (0, 5, 6), (0, 20, 16), part="TAIL"), bake(t, (2, 1), (0, 0, 0), (0, 2, 3), (0, 15.5, 5)),
                                      bake(t, (0, 2), (0, 0, 0), (0, 2, 4), (0, 15.5, 7))], .8), 0, 0, 0)
        t = self.tex("axolotl/axolotl_lucy:64")
        if t:
            on, head = (0, 20, 5), (0, 20, -4)
            self.put("NEWT", [bake(t, (0, 11), (-4, -2, -9), (8, 4, 10), on), bake(t, (2, 17), (0, -3, -8), (0, 5, 9), on),
                              bake(t, (0, 1), (-4, -3, -5), (8, 5, 5), head, part="HEAD"), bake(t, (3, 37), (-4, -6, -1), (8, 3, 0), head, part="HEAD"),
                              bake(t, (0, 40), (-7, -5, -1), (3, 7, 0), head, part="HEAD"), bake(t, (11, 40), (4, -5, -1), (3, 7, 0), head, part="HEAD"),
                              bake(t, (2, 19), (0, -3, 0), (0, 5, 12), (0, 20, 6), part="TAIL")] +
                     [bake(t, (2, 13), (x, 0, -1), (3, 5, 0), (q, 21, z), part=p) for x, q, z, p in ((-2, -3.5, 4, self.left), (-1, 3.5, 4, self.right), (-2, -3.5, -3, self.right), (-1, 3.5, -3, self.left))], 0, 0, 4)
        t = self.tex("bat:32")
        if t and t.height == 32:
            def wing(near, tip, side):
                """both halves of a wing in one, 8 dots each way"""
                b = bake(t, near, (-2, -2, 0), (2, 7, 0)), bake(t, tip, (-6, -2, 0), (6, 8, 0))
                faces = [None] * 6
                for f in (4, 5):
                    im = Image.new("RGBA", (8, 8))
                    for q, x in ((b[0], 2), (b[1], 8)):
                        im.paste(q.faces[f], ((8 - x) if f == 4 and 0 else {(2, 5): 0, (8, 5): 2, (2, 4): 0, (8, 4): 2}[x, f], 0))
                    faces[f] = im if side > 0 else im.transpose(Image.FLIP_LEFT_RIGHT)
                return Box((side * 5, 6, 0), (4.5, 4, .12), faces, "WING")
            on = (0, 17, 0)
            self.put("BAT", [bake(t, (0, 0), (-1.5, 0, -1), (3, 5, 2), on), bake(t, (0, 7), (-2, -3, -1), (4, 3, 2), on, part="HEAD"),
                             bake(t, (1, 15), (-4, -6, 0), (3, 5, 0), on, part="EARS"), bake(t, (8, 15), (1, -6, 0), (3, 5, 0), on, part="EARS"),
                             wing((12, 0), (16, 0), 1), wing((12, 0), (16, 0), -1), bake(t, (16, 16), (-1.5, 5, 0), (3, 2, 0), on)], 0, 0, 0)
        t = self.tex("iron_golem/iron_golem:128", "iron_golem:128")
        if t:
            on = (0, -7, -2)
            self.put("IRON GUARD", [bake(t, (0, 40), (-9, -2, -6), (18, 12, 11), (0, -7, 0)), bake(t, (0, 70), (-4.5, 10, -3), (9, 5, 6), (0, -7, 0), grow=.5),
                                    bake(t, (0, 0), (-4, -12, -5.5), (8, 10, 8), on, part="HEAD"), bake(t, (24, 0), (-1, -5, -7.5), (2, 4, 2), on, part="HEAD"),
                                    bake(t, (60, 21), (-13, -2.5, -3), (4, 30, 6), (0, -7, 0), part="ARM_R"), bake(t, (60, 58), (9, -2.5, -3), (4, 30, 6), (0, -7, 0), part="ARM_L"),
                                    bake(t, (37, 0), (-3.5, -3, -3), (6, 16, 5), (-4, 11, 0), part="RIGHT"), bake(t, (60, 0), (-3.5, -3, -3), (6, 16, 5), (5, 11, 0), mirror=True, part="LEFT")], 13, 31, 2)

    COATS = "white creamy chestnut brown black gray darkbrown".split()
    CLAD = (("iron",), ("gold",), ("netherite", "diamond"))

    def horses(self):
        """Seven coats, plain or with one of two markings (HORSE/coat + 7 * marking), then what they wear, each alone:
        a saddle (/21) and armour (/22 to /24). Donkeys: /1 their chests, /2 the saddle."""
        body, on = (0, 11, 5), (0, 4, -12)

        def trunk(t, grow=0):
            return [bake(t, (0, 32), (-5, -8, -17), (10, 10, 22), body, grow=grow), bake(t, (0, 35), (-2, -6, -2), (4, 12, 7), on, lean=30, grow=grow, part="HEAD"),
                    bake(t, (0, 13), (-3, -11, -2), (6, 5, 7), on, lean=30, grow=grow, part="HEAD")]

        def whole(t, ears):
            uv, at, size = ears
            legs = [bake(t, (48, 21), (-3 if x > 0 else -1, -1, z0), (4, 11, 4), (x, 14, z), mirror=x > 0, part=self.left if (x > 0) == (z < 0) else self.right)
                    for x, z, z0 in ((4, 7, -1), (-4, 7, -1), (4, -12, -1.9), (-4, -12, -1.9))]
            return trunk(t) + [bake(t, (0, 25), (-2, -11, -7), (4, 5, 5), on, lean=30, part="HEAD"), bake(t, (56, 36), (-1, -11, 5), (2, 16, 2), on, lean=30, part="HEAD"),
                               bake(t, uv, at, size, on, lean=30, part="EARS"), bake(t, uv, (-at[0] - size[0], *at[1:]), size, on, lean=30, mirror=True, part="EARS"),
                               bake(t, (42, 36), (-1.5, 0, 0), (3, 14, 4), (0, 6, 7), lean=30, part="TAIL")] + legs

        def saddle(t):
            return [bake(t, (26, 0), (-5, -8, -9), (10, 9, 9), body, grow=.6)]
        for mark, names in enumerate(((), ("horse/horse_markings_white",), ("horse/horse_markings_whitefield",))):
            for c, coat in enumerate(self.COATS):
                t = self.tex("horse/horse_" + coat)
                if t:
                    self.put("HORSE" + ("/%d" % (c + 7 * mark) if c + mark else ""), sized(whole(self.worn(t, *names), ((19, 16), (.5, -13, 4), (2, 3, 1))), 1.1), 11, 0, 13)
        t = self.tex("horse/horse_white")
        if t:
            self.put("HORSE/21", sized(saddle(t), 1.1), 11, 0, 13)
        for k, metals in enumerate(self.CLAD):
            t = self.tex(*["equipment/horse_body/" + m for m in metals], *["horse/armor/horse_armor_" + m for m in metals])
            if t:
                self.put("HORSE/%d" % (22 + k), sized(trunk(t, .3), 1.1), 11, 0, 13)
        t = self.tex("horse/donkey")
        if t:
            chest = lambda side: aside(bake(t, (26, 21), (-4, 0, -2), (8, 8, 3))).but(mid=[side * 6.5, 17, -5], half=[1.5, 4, 4])
            self.put("DONKEY", sized(whole(t, ((0, 12), (.5, -17, 4), (2, 7, 1))), .87), 9, 0, 10)
            self.put("DONKEY/1", sized([chest(1), chest(-1)], .87), 9, 0, 10)
            self.put("DONKEY/2", sized(saddle(t), .87), 9, 0, 10)

    # ---- on two legs ----
    def body(self, t, thin=0, own_left=False, cap=True):
        """Head, body, arms, legs; thin: as bones."""
        head = bake(t, (0, 0), (-4, -8, -4), (8, 8, 8), part="HEAD")
        if cap:
            head = over(head, bake(t, (32, 0), (-4, -8, -4), (8, 8, 8), grow=.3, part="HEAD"))
        arm, w = ((-1, -2, -1), (2, 12, 2)) if thin else ((-2, -2, -2), (4, 12, 4))
        x, leg, lx = 5 if thin else 6, ((-1, 0, -1), (2, 12, 2)) if thin else ((-2, 0, -2), (4, 12, 4)), 2
        return [bake(t, (16, 16), (-4, 0, -2), (8, 12, 4)), head,
                bake(t, (40, 16), arm, w, (-x, 2, 0), part="ARM_R"), bake(t, (32, 48) if own_left else (40, 16), arm, w, (x, 2, 0), mirror=not own_left, part="ARM_L"),
                bake(t, (0, 16), leg[0], leg[1], (-lx, 12, 0), part="LEG_R"), bake(t, (16, 48) if own_left else (0, 16), leg[0], leg[1], (lx, 12, 0), mirror=not own_left, part="LEG_L")]

    BOW = [plain((-5, 12, 0), (1, 2, 9), (124, 84, 44), "ARM_L"), plain((-5, 14, 6), (1, 2, 5), (106, 70, 36), "ARM_L"),
           plain((-5, 14, -6), (1, 2, 5), (106, 70, 36), "ARM_L"), plain((-4, 13, 0), (1, 12, 1), (214, 206, 188), "LOAD")]

    def undead(self):
        for name, pic in (("ZOMBIE", "zombie/zombie"), ("MUMMY", "zombie/husk")):
            t = self.tex(pic)
            if t:
                self.put(name, self.body(t), 12, 22, 0)
        t = self.worn(self.tex("zombie/drowned"), "zombie/drowned_outer_layer")
        if t:
            self.put("SEA ZOMBIE", self.body(t, own_left=True), 12, 22, 0)
        t = self.tex("skeleton/skeleton")
        if t:
            self.put("SKELETON", self.body(t, 1) + self.BOW, 12, 22, 0)
        t, cloth = self.tex("skeleton/stray"), self.tex("skeleton/stray_overlay")
        if t:
            bones = self.body(t, 1)
            if cloth:
                bones = [over(a, b) for a, b in zip(bones, self.body(cloth, cap=False))]
            self.put("FROST SKELETON", bones + self.BOW, 12, 22, 0)
        t = self.tex("skeleton/wither_skeleton")
        if t:
            self.put("BONE KNIGHT", self.body(t, 1) + [plain((5, 12, 8), (1, 2, 14), (118, 118, 118), "ARM_R"), plain((5, 12, 2), (2, 5, 1), (92, 92, 92), "ARM_R"),
                                                      plain((5, 12, -1), (1, 2, 5), (104, 78, 40), "ARM_R")], 12, 22, 0)
        for beast, pic, metal, edge in (("TUSKER", "piglin/piglin", (246, 202, 76), (206, 160, 50)), ("BRUTE", "piglin/piglin_brute", (250, 214, 96), (214, 170, 60))):
            t = self.tex(pic)
            if not t:
                continue
            on = (0, 0, 0)
            b = self.body(t, own_left=True, cap=False)
            coat = [bake(t, uv, at, size, j) for uv, at, size, j in (((16, 32), (-4, 0, -2), (8, 12, 4), on), None or ((0, 0), (-5, -8, -4), (10, 8, 8), on),
                    ((40, 32), (-2, -2, -2), (4, 12, 4), (-6, 2, 0)), ((48, 48), (-2, -2, -2), (4, 12, 4), (6, 2, 0)),
                    ((0, 32), (-2, 0, -2), (4, 12, 4), (-2, 12, 0)), ((0, 48), (-2, 0, -2), (4, 12, 4), (2, 12, 0)))]
            b = [coat[1].but(part="HEAD") if k == 1 else over(a, c.but(half=a.half, part=a.part)) for k, (a, c) in enumerate(zip(b, coat))]
            self.put(beast, b + [bake(t, (31, 1), (-2, -4, -5), (4, 4, 1), on, part="HEAD"), bake(t, (2, 4), (2, -2, -5), (1, 2, 1), on, part="HEAD"),
                                    bake(t, (2, 0), (-3, -2, -5), (1, 2, 1), on, part="HEAD"), bake(t, (51, 6), (5, -6, -2), (1, 5, 4), on, part="HEAD"),
                                    bake(t, (39, 6), (-6, -6, -2), (1, 5, 4), on, part="HEAD"),
                                    plain((6, 12, 8), (1, 2, 13), metal, "ARM_R"), plain((6, 12, 2), (2, 5, 1), edge, "ARM_R")], 12, 22, 0)
        t = self.tex("enderman/enderman")
        if t:
            eyes = self.tex("enderman/enderman_eyes")
            t = self.worn(t, "enderman/enderman_eyes") if eyes else t
            limb = lambda x, y, p, m: bake(t, (56, 0), (-1, 0, -1), (2, 30, 2), (x, y, 0), mirror=m, part=p)
            k = .8
            self.put("WRAITH", sized([bake(t, (32, 16), (-4, 0, -2), (8, 12, 4), (0, -18, 0)), bake(t, (0, 0), (-4, -8, -4), (8, 8, 8), (0, -18, 0), part="HEAD"),
                                      bake(t, (0, 16), (-4, -8, -4), (8, 8, 8), (0, -18, 0), grow=-.5, part="HEAD"),
                                      limb(-5, -18, "ARM_R", False), limb(5, -18, "ARM_L", True), limb(-2, -6, "LEG_R", False), limb(2, -6, "LEG_L", True)], k), 24, 32, 0)
        self.left, self.right = "LEG_L", "LEG_R"
        t = self.tex("illager/pillager")
        if t:
            b = self.villager(t, arms=0)
            self.put("RAIDER", b + [bake(t, (40, 46), (-2, -2, -2), (4, 12, 4), (-6, 2, 0), part="ARM_R"), bake(t, (40, 46), (-2, -2, -2), (4, 12, 4), (6, 2, 0), mirror=True, part="ARM_L"),
                                    plain((-6, 12, 4), (2, 2, 10), (124, 88, 54), "ARM_L"), plain((-6, 12, 8), (10, 1, 2), (92, 66, 42), "ARM_L"),
                                    plain((-6, 13, 5), (1, 1, 9), (214, 206, 188), "LOAD")], 12, 22, 0)
        limbs = lambda t: [bake(t, (40, 46), (-2, -2, -2), (4, 12, 4), (-6, 2, 0), part="ARM_R"), bake(t, (40, 46), (-2, -2, -2), (4, 12, 4), (6, 2, 0), mirror=True, part="ARM_L")]
        t = self.tex("illager/vindicator")
        if t:                                   # an axe in the right hand
            self.put("AXE RAIDER", self.villager(t, arms=0) + limbs(t) + [plain((6, 12, 6), (1, 1.5, 13), (112, 80, 48), "ARM_R"), plain((6, 14.5, 10.5), (1, 6, 4.5), (196, 200, 206), "ARM_R")], 12, 22, 0)
        t = self.tex("illager/evoker")
        if t:                                   # light in both hands while it calls
            self.put("SPELLCASTER", self.villager(t, arms=0) + limbs(t) + [plain((6, 11, 0), (3, 3, 3), (196, 224, 120), "LOAD", 1), plain((-6, 11, 0), (3, 3, 3), (196, 224, 120), "LOAD", 1)], 12, 22, 0)
        for name, pic in (("IMP", "illager/vex:32"), ("IMP/1", "illager/vex_charging:32")):
            t = self.tex(pic, "illager/vex:32")
            if t:
                wing = lambda m: bake(t, (16, 14), (0, 0, 0), (0, 5, 8), (.5 if m else -.5, 17, 1), mirror=m)
                self.put(name, sized([bake(t, (0, 10), (-1.5, 0, -1), (3, 4, 2), (0, 16, 0)), bake(t, (0, 16), (-1.5, 1, -1), (3, 5, 2), (0, 16, 0), grow=-.2, lean=12), bake(t, (0, 0), (-2.5, -5, -2.5), (5, 5, 5), (0, 16, 0), part="HEAD"),
                                bake(t, (23, 0), (-1.25, -.5, -1), (2, 4, 2), (-1.75, 16.25, 0), part="ARM_R"), bake(t, (23, 6), (-.75, -.5, -1), (2, 4, 2), (1.75, 16.25, 0), part="ARM_L"),
                                wing(False).but(mid=[1.6, 5.5, -4.5]), wing(True).but(mid=[-1.6, 5.5, -4.5]), plain((1.8, 4.5, 4), (.5, 1.5, 7), (186, 196, 206), "ARM_R")], 1.25), 0, 9, 0)
        t = self.tex("illager/ravager:128")
        if t:
            head, k = (0, 9, -11.5), 1
            horn = lambda x, m: bake(t, (74, 55), (0, -14, -2), (2, 14, 4), (x, -5, -19.5), lean=63, mirror=m, part="HEAD")
            self.put("RAM", [bake(t, (0, 55), (-7, -10, -7), (14, 16, 20), (0, 1, 2), 90), bake(t, (0, 91), (-6, 6, -7), (12, 13, 18), (0, 1, 2), 90),
                             bake(t, (68, 73), (-5, -1, -18), (10, 10, 18), (0, -7, 5.5)), bake(t, (0, 0), (-8, -20, -14), (16, 20, 16), head, part="HEAD"),
                             bake(t, (0, 0), (-2, -6, -18), (4, 8, 4), head, part="HEAD"), bake(t, (0, 36), (-8, 0, -16), (16, 3, 16), (0, 7, -9.5), part="HEAD"), horn(-10, False), horn(8, True)] +
                     [bake(t, (uv[0], uv[1] + 5), (-4, 5, -4), (8, 32, 8), (x, -13, z), mirror=x > 0, part=p) for uv, z, ps in (((96, 0), 18, ("LEG_L", "LEG_R")), ((64, 0), -5, ("LEG_R", "LEG_L"))) for x, p in zip((8, -8), ps)], 37, 30, 14)
        t = self.tex("hoglin/hoglin:128")
        if t:
            on = (0, 2, -12)
            head = lambda uv, at, size, m=False: bake(t, uv, at, size, on, lean=50, mirror=m, part="HEAD")
            tusk = lambda x: bake(t, (10, 13) if x < 0 else (1, 13), (-1, -11, -1), (2, 11, 2), (x, 11.5, -26), part="HEAD")
            self.put("BOAR BEAST", [bake(t, (1, 1), (-8, -7, -13), (16, 14, 26), (0, 7, 0)), bake(t, (90, 33), (0, -14, -7), (0, 10, 19), (0, 7, 0)), head((61, 1), (-7, -3, -19), (14, 6, 19)),
                                    bake(t, (1, 1), (-6, -1, -2), (6, 1, 4), (-6, 2, -14), part="HEAD"), bake(t, (1, 6), (0, -1, -2), (6, 1, 4), (6, 2, -14), part="HEAD"), tusk(-8), tusk(8)] +
                     [bake(t, uv, (-size[0] / 2, 0, -size[0] / 2), size, (x, y, z), part=p) for uv, size, x, y, z, p in
                      (((66, 42), (6, 14, 6), -4, 10, -8.5, "LEG_R"), ((41, 42), (6, 14, 6), 4, 10, -8.5, "LEG_L"), ((21, 45), (5, 11, 5), -5, 13, 10, "LEG_L"), ((0, 45), (5, 11, 5), 5, 13, 10, "LEG_R"))], 13, 20, 12)
        for name, pic, k in (("SENTINEL", "guardian", 1), ("ELDER SENTINEL", "guardian_elder", 1)):
            t = self.tex(pic)
            if not t:
                continue
            c = (0, 0, 0)
            spines = []                         # six: along the edges, out and in with its breath
            for x, y, z, lean in ((0, 8, -8, 45), (0, 8, 8, -45), (8, 8, 0, 0), (-8, 8, 0, 0), (0, 24, -8, 135), (0, 24, 8, -135)):
                spines.append(bake(t, (0, 0), (-1, -4.5, -1), (2, 9, 2), (0, 0, 0), lean=lean, part="SPIKE").but(mid=[-x, 24 - y, -z]))
            whole = bake(t, (0, 0), (-6, 10, -8), (12, 12, 16), c)
            tail = [bake(t, (40, 0), (-2, 14, 7), (4, 4, 8), c, part="TAIL"), bake(t, (0, 54), (-1.5, 14.5, 14), (3, 3, 7), c, part="TAIL"), bake(t, (25, 19), (-.5, 11.5, 22), (1, 9, 9), c, part="TAIL")]
            self.put(name, [whole, bake(t, (0, 28), (-8, 10, -6), (2, 12, 12), c), bake(t, (0, 28), (6, 10, -6), (2, 12, 12), c, mirror=True), bake(t, (16, 40), (-6, 8, -6), (12, 2, 12), c),
                            bake(t, (16, 40), (-6, 22, -6), (12, 2, 12), c), bake(t, (8, 0), (-1, 15, -8.3), (2, 2, 1), c)] + tail + spines, 0, 0, 0)
        t = self.tex("shulker/shulker")
        if t:                                       # the lid a hair wider: its rim goes over the lower half
            self.put("LURKER", [bake(t, (0, 28), (-8, -8, -8), (16, 8, 16), (0, 24, 0)), bake(t, (0, 0), (-8, -16, -8), (16, 12, 16), (0, 24, 0), grow=.12, part="LID"),
                                bake(t, (0, 52), (-3, 0, -3), (6, 6, 6), (0, 12, 0), part="HEAD")], 0, 0, 0)
        t = self.tex("witch")
        if t and t.height == 128:
            b = self.villager(t)
            j, k = (-5, -10, -5), (-3.25, -14, -3)
            self.put("WITCH", b + [bake(t, (0, 64), (0, 0, 0), (10, 2, 10), j, part="HEAD"), bake(t, (0, 76), (0, 0, 0), (7, 4, 7), k, part="HEAD", lean=-3),
                                   bake(t, (0, 87), (0, 0, 0), (4, 4, 4), (-1.5, -18, -1), part="HEAD", lean=-6), bake(t, (0, 95), (0, 0, 0), (1, 2, 1), (.25, -20, 1), grow=.25, part="HEAD"),
                                   plain((3, 15, 6), (3, 4, 3), (150, 90, 190), "LOAD", 1)], 12, 20, 0)

    # ---- the other monsters ----
    def monsters(self):
        t = self.tex("creeper/creeper")
        if t:
            legs = [bake(t, (0, 16), (-2, 0, -2), (4, 6, 4), (x, 18, z), part="SIDE_L" if (x > 0) == (z < 0) else "SIDE_R") for z in (-4, 4) for x in (-2, 2)]
            self.put("PUFFCAP", [bake(t, (16, 16), (-4, 0, -2), (8, 12, 4), (0, 6, 0)), bake(t, (0, 0), (-4, -8, -4), (8, 8, 8), (0, 6, 0), part="HEAD")] + legs, 0, 0, 0)
        for name, pic in (("SPIDER", "spider/spider"), ("CAVE SPIDER", "spider/cave_spider")):
            t = self.worn(self.tex(pic), "spider_eyes")
            if t:
                leg = aside(bake(t, (18, 0), (-15, -1, -1), (16, 2, 2), part="SPLAY")).but(half=[1, 1, 8])
                self.put(name, [bake(t, (0, 12), (-5, -4, -6), (10, 8, 12), (0, 15, 9)), bake(t, (0, 0), (-3, -3, -3), (6, 6, 6), (0, 15, 0)),
                                bake(t, (32, 4), (-4, -4, -8), (8, 8, 8), (0, 15, -3), part="HEAD")] +
                         [leg.but(mid=[x, 9, z]) for z in (3, 1, -1, -3) for x in (-3, 3)], 0, 0, 3)
        t = self.tex("slime/slime")
        if t:
            inner = bake(t, (0, 16), (-3, 17, -3), (6, 6, 6))
            jelly = bake(t, (0, 0), (-4, 16, -4), (8, 8, 8))
            faces = []
            for f in range(6):
                im = Image.new("RGBA", (8, 8), inner.faces[f].getpixel((0, 0))[:3] + (255,))
                im.paste(inner.faces[f], (1, 1))
                if f == 5:
                    for uv, size, xy in (((32, 0), 2, (5, 2)), ((32, 4), 2, (1, 2)), ((32, 8), 1, (3, 5))):
                        im.paste(t.crop((uv[0] + size, uv[1] + size, uv[0] + 2 * size, uv[1] + 2 * size)), xy)
                veil = jelly.faces[f].copy()
                veil.putalpha(veil.getchannel("A").point(lambda a: min(a, 120)))
                faces.append(Image.alpha_composite(im, veil))
            self.put("SLIME", sized([jelly.but(faces=faces)], 2), 0, 0, 0)
        t = self.tex("slime/magmacube")
        if t:
            tall = t.height * 64 // t.width >= 64
            place = lambda i: ((0, 9 * i) if i < 4 else (32, 9 * (i - 4))) if tall else (24, 10) if i == 2 else (24, 19) if i == 3 else (0, i)
            rows = [bake(t, place(i), (-4, 16 + i, -4), (8, 1, 8)) for i in range(8)]
            faces = [Image.new("RGBA", (8, 8)) for _ in range(6)]
            for i, r in enumerate(rows):
                for f in (0, 1, 4, 5):
                    faces[f].paste(r.faces[f], (0, i))
            faces[2], faces[3] = rows[7].faces[2], rows[0].faces[3]
            self.put("MAGMA SLIME", sized([bake(t, (0, 0), (-4, 16, -4), (8, 8, 8)).but(faces=faces)], 2), 0, 0, 0)
        t = self.tex("phantom")
        if t and t.height == 64:
            def wing(side):
                m = side < 0
                near = bake(t, (23, 12), (0, 0, 0), (6, 2, 9), (2, -2, -8), part="WING")
                tip = bake(t, (16, 24), (0, 0, 0), (13, 1, 9), (8, -2, -8), part="WING")
                out = []
                for b in (near, tip):
                    if not m:                   # (as unfolded it is the left one: x of ours less than 0)
                        l, r, bo, to, ba, fr = b.faces
                        f = lambda im: im.transpose(Image.FLIP_LEFT_RIGHT)
                        b = b.but(faces=[r, l, f(bo), f(to), f(ba), f(fr)], mid=[-b.mid[0], b.mid[1], b.mid[2]])
                    out.append(aside(b))
                return out
            eyes = self.worn(t, "phantom_eyes")
            boxes = [bake(t, (0, 8), (-3, -2, -8), (5, 3, 9)), bake(eyes, (0, 0), (-4, -2, -5), (7, 3, 5), (0, 1, -7), part="HEAD"),
                     bake(t, (3, 20), (-2, 0, 0), (3, 2, 6), (0, -2, 1), part="TAIL"), bake(t, (4, 29), (-1, 0, 0), (1, 1, 6), (0, -1.5, 7), part="TAIL")] + wing(1) + wing(-1)
            self.put("GLOOMWING", sized([b.but(mid=[b.mid[0], b.mid[1] - 17, b.mid[2]]) for b in boxes], .8), 0, 0, 5)
        t = self.tex("blaze")
        if t:
            rods = []
            for ring, (r, y, a0) in enumerate(((9, -2, 0), (7, 2, 45), (5, 11, 20))):
                for k in range(4):
                    a = math.radians(a0 + 90 * k)
                    b = bake(t, (0, 16), (-1, 0, -1), (2, 8, 2), (0, 0, 0), part="SPIN", glow=1)
                    rods.append(b.but(mid=[r * math.cos(a), 24 - y - 4, r * math.sin(a)]))
            self.put("CINDER WISP", [bake(t, (0, 0), (-4, -4, -4), (8, 8, 8), (0, 0, 0), part="HEAD", glow=1)] + rods, 0, 0, 0)
        for name, pic in (("DRIFTER", "ghast/ghast"), ("DRIFTER/1", "ghast/ghast_shooting")):
            t = self.tex(pic)
            if t:
                long = (9, 13, 9, 11, 11, 10, 12, 9, 12)
                arms = [bake(t, (0, 0), (-1, 0, -1), (2, n, 2), (((k % 3) - (k // 3 % 2) * .5 + .25) / 2 * 10 - 5, 15.6, ((k // 3) / 2) * 10 - 5), part="TAIL") for k, n in enumerate(long)]
                self.put(name, sized([b.but(mid=[b.mid[0], b.mid[1] + 3, b.mid[2]]) for b in [bake(t, (0, 0), (-8, -8, -8), (16, 16, 16), (0, 8.6, 0))] + arms], .8), 0, 0, 0)
        # the World's End (dragon.c hangs these together itself, by their order here; each is from its joint)
        t = self.worn(self.tex("enderdragon/dragon:128"), "enderdragon/dragon_eyes:128")
        if t:
            j = (0, 24, 0)
            self.put("DRAGON", sized([bake(t, (0, 0), (-6, -6, -16), (12, 12, 32), j), bake(t, (110, 26), (-.5, -9, -3), (1, 3, 6), j),
                                      bake(t, (56, 15), (-4, -4, -5), (8, 8, 8), j), bake(t, (88, 22), (-3, 0, -12), (6, 2, 8), j), bake(t, (88, 32), (-3, 2, -12), (6, 2, 8), j),
                                      bake(t, (0, 0), (-2.5, -6, -2), (1, 2, 3), j), bake(t, (96, 52), (-2.5, -2.5, -2.5), (5, 5, 5), j), bake(t, (24, 0), (-.5, -4.5, -1.5), (1, 2, 3), j)], 2))
            wing = []
            for m in (False, True):
                for uv, at, size in (((56, 44), (0, -2, -2), (28, 4, 4)), ((-28, 44), (0, 0, 1), (28, 0, 28)), ((56, 68), (0, -1, -1), (28, 2, 2)), ((-28, 72), (0, 0, 1), (28, 0, 28))):
                    wing.append(aside(bake(t, uv, (-size[0], *at[1:]) if m else at, size, j, mirror=m)))
            self.put("DRAGON/1", sized(wing + [bake(t, (56, 52), (-2, -1, -2), (4, 12, 4), j), bake(t, (113, 69), (-1.5, 0, -1.5), (3, 12, 3), j), bake(t, (72, 52), (-2, 0, -6), (4, 2, 8), j),
                                               bake(t, (0, 0), (-4, -1, -4), (8, 16, 8), j), bake(t, (98, 0), (-3, 0, -3), (6, 16, 6), j), bake(t, (56, 0), (-4.5, 0, -8), (9, 3, 12), j)], 2))
        # the second boss (blight.c, the same way): head, side head, shoulders, spine, a rib, tail; a skull it shoots
        t = self.tex("wither/wither")
        if t:
            j = (0, 24, 0)
            self.put("BLIGHT", sized([bake(t, (0, 0), (-4, -4, -4), (8, 8, 8), j), bake(t, (32, 0), (-3, -3, -3), (6, 6, 6), j), bake(t, (0, 16), (-10, -1.5, -1.5), (20, 3, 3), j),
                                      bake(t, (0, 22), (-1.5, 0, -1.5), (3, 10, 3), j), bake(t, (24, 22), (-5.5, -1, -1), (11, 2, 2), j), bake(t, (12, 22), (-1.5, 0, -1.5), (3, 6, 3), j)], 2) +
                               [bake(t, (0, 35), (-4, -4, -4), (8, 8, 8), j)])
        t, wind = self.tex("breeze/breeze:32"), self.tex("breeze/breeze_wind:128")
        if t and wind:
            on = (0, 4, 0)
            rods = [bake(t, (0, 17), (x - 1, 5, z - 1), (2, 8, 2), (0, 0, 0)) for x, z in ((0, -4), (3.5, 2.2), (-3.5, 2.2))]
            self.put("GALE", [bake(t, (0, 0), (-4, -8, -4), (8, 8, 8), on, part="HEAD"), bake(t, (4, 24), (-5, -5, -4.2), (10, 3, 4), on, part="HEAD")] + rods +
                             [bake(wind, (1, 83), (-2.5, -7, -2.5), (5, 7, 5), (0, 24, 0)), bake(wind, (74, 28), (-6, -6, -6), (12, 6, 12), (0, 17, 0)),
                              bake(wind, (0, 0), (-9, -8, -9), (18, 8, 18), (0, 11, 0))], 0, 20, 0)
        # the gnarl: a trunk with a crown of bare twigs, one arm longer than the other
        t = self.worn(self.tex("creaking/creaking"), "creaking/creaking_eyes")
        if t:
            on, up = (-4, -6, 0), (-1, -5, 0)                 # (its head; its body)
            self.put("GNARL", [bake(t, (0, 0), (-3, -10, -3), (6, 10, 6), on, part="HEAD"), bake(t, (28, 31), (-3, -13, -3), (6, 3, 6), on, part="HEAD"),
                               bake(t, (12, 40), (3, -13, 0), (9, 14, 0), on, part="HEAD"), bake(t, (34, 12), (-12, -14, 0), (9, 14, 0), on, part="HEAD"),
                               bake(t, (0, 16), (0, -3, -3), (6, 13, 5), (-1, -2, 1)), bake(t, (24, 0), (-6, -4, -3), (6, 7, 5), (-1, -2, 1)),
                               bake(t, (22, 13), (-2, -1.5, -1.5), (3, 21, 3), (-8, -4.5, 1.5), part="ARM_R"), bake(t, (46, 0), (-2, 19.5, -1.5), (3, 4, 3), (-8, -4.5, 1.5), part="ARM_R"),
                               bake(t, (30, 40), (0, -1, -1.5), (3, 16, 3), (5, -4, .5), part="ARM_L"), bake(t, (52, 12), (0, -5, -1.5), (3, 4, 3), (5, -4, .5), part="ARM_L"),
                               bake(t, (52, 19), (0, 15, -1.5), (3, 4, 3), (5, -4, .5), part="ARM_L"),
                               bake(t, (42, 40), (-1.5, 0, -1.5), (3, 16, 3), (1.5, 8, .5), part="LEG_L"), bake(t, (0, 34), (-3, -1.5, -1.5), (3, 19, 3), (-1, 6.5, .5), part="LEG_R")], 16, 28, 29)
        t = self.tex("end_crystal/end_crystal")
        if t:
            j = (0, 24, 0)
            self.put("CRYSTAL", [bake(t, (0, 0), (-4, -4, -4), (8, 8, 8), j).but(half=[8, 8, 8]), bake(t, (32, 0), (-4, -4, -4), (8, 8, 8), j, glow=1).but(half=[5, 5, 5])])
        t = self.worn(self.tex("warden/warden:128"), "warden/warden_bioluminescent_layer:128")
        if t:
            on = (0, -10, 0)
            self.put("STONEGRIM", sized([bake(t, (0, 0), (-9, -13, -4), (18, 21, 11), (0, 3, 0)), bake(t, (0, 32), (-8, -16, -5), (16, 16, 10), on, part="HEAD"),
                                         bake(t, (52, 32), (-24, -16, 0), (16, 16, 0), on, part="HEAD"), bake(t, (58, 0), (8, -16, 0), (16, 16, 0), on, part="HEAD"),
                                         bake(t, (44, 50), (-4, 0, -4), (8, 28, 8), (-13, -10, 1), part="ARM_R"), bake(t, (0, 58), (-4, 0, -4), (8, 28, 8), (13, -10, 1), part="ARM_L"),
                                         bake(t, (76, 48), (-3, 0, -3), (6, 13, 6), (-6, 11, 0), part="LEG_R"), bake(t, (76, 76), (-3, 0, -3), (6, 13, 6), (6, 11, 0), part="LEG_L")], .8), 10, 27, 0)


# ---- the file's part (src/textures.h) ----

def number(p):
    return (p[0] * 31 + 127) // 255 << 11 | (p[1] * 63 + 127) // 255 << 5 | (p[2] * 31 + 127) // 255


class File:
    def __init__(self):
        self.faces, self.seen, self.dots = [], {}, bytearray()

    def face(self, im):
        """Its number, as the file keeps it: up to 32 colours, and the dots; NONE if it is empty."""
        if im is None:
            return NONE, 0
        solid = [p[3] > 127 for p in list(im.getdata())]
        if not any(solid):
            return NONE, 1
        key = (im.size, im.tobytes())
        if key in self.seen:
            return self.seen[key]
        holes = int(not all(solid))
        px = [p[:3] for p in im.getdata()]
        used = [p for p, s in zip(px, solid) if s]
        if len({number(p) for p in used}) > COLOURS - holes:
            strip = Image.new("RGB", (len(used), 1))
            strip.putdata(used)
            few = iter(strip.quantize(COLOURS - holes, Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE).convert("RGB").getdata())
            px = [next(few) if s else p for p, s in zip(px, solid)]
        nums = [number(p) if s else None for p, s in zip(px, solid)]
        pal = ([None] if holes else []) + sorted({n for n in nums if n is not None})
        at = {n: i for i, n in enumerate(pal)}
        w, h = im.size
        su, sv = (next(k for k in range(6) if 1 << k >= q) for q in (w, h))
        mean = number([sum(p[k] for p in used) // len(used) for k in range(3)])
        self.faces.append(struct.pack("<6BHI", w, h, su, sv, len(pal), holes, mean, len(self.dots)))
        self.dots += b"".join(struct.pack("<H", n or 0) for n in pal)
        for y in range(1 << sv):
            for x in range(1 << su):
                self.dots.append(at[nums[min(y, h - 1) * w + min(x, w - 1)]])
        if len(self.dots) & 1:
            self.dots.append(0)
        self.seen[key] = len(self.faces) - 1, holes
        return self.seen[key]


def as_part(shapes):
    """The bytes after the pictures, from {name: (boxes, hip, shoulder, neck)}."""
    animals, foes = kinds("animals.c"), kinds("foes.c")
    foe_names = set(n.upper() for n in re.findall(r'\[F_\w+\] = \{"([^"]+)"', open(os.path.join(HERE, "src", "foes.c"), encoding="utf-8").read()))
    f, mods, parts = File(), [], []
    for name, (boxes, hip, shoulder, neck) in shapes.items():
        of = foes if name.split("/")[0] in foe_names else animals
        mods.append(struct.pack("<32sBBBbI", name.encode(), len(boxes), hip, shoulder, neck, len(parts)))
        for b in boxes:
            got = [f.face(im) for im in b.faces]
            v = [round(q * 16) for q in b.mid] + [max(1, round(q * 16)) for q in b.half] + [round(b.tilt * 4096 / 360)]
            parts.append(struct.pack("<7hBB6H", *v, of[b.part], (1 if b.glow else 0) | (2 if any(h for _, h in got) else 0), *(n for n, _ in got)))
    return struct.pack("<4I", len(f.faces), len(mods), len(parts), len(f.dots)) + b"".join(f.faces) + b"".join(mods) + b"".join(parts) + bytes(f.dots)
