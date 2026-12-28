"""The texture pack tool (tools/make_textures.py) on the game's own pictures and on a made-up pack.
    py -3.13 tests/test_textures.py"""
import importlib.util, os, re, struct, sys, tempfile, zipfile, io
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("mt", os.path.join(here, "..", "tools", "make_textures.py"))
mt = importlib.util.module_from_spec(spec); spec.loader.exec_module(mt)
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print("ok  " if ok else "FAIL", what)


def png(im):
    b = io.BytesIO(); im.save(b, "PNG"); return b.getvalue()


game = mt.ours()
with tempfile.TemporaryDirectory() as d:
    for (kind, name), v in game.items():
        os.makedirs(os.path.join(d, mt.FOLDERS[kind]), exist_ok=True)
        mt.picture(v).save(os.path.join(d, mt.FOLDERS[kind], name + ".png"))
    back = {(k, n): list(v) for k, n, v in mt.read(mt.as_file(mt.make(mt.Pack(d))))}
    check(back == game, "the game's own pictures come back the same (%d)" % len(back))
    unknown = [n for t, k in ((mt.BLOCKS, 0), (mt.SPRITES, 1), (mt.ITEMS, 2), (mt.FLAT, 2)) for n in t if (k, n) not in game]
    check(not unknown, "every name in the tool's lists is one of the game's %s" % unknown)

    z = os.path.join(d, "made_up.zip")
    red = Image.new("RGBA", (32, 32), (200, 30, 20, 255))
    strip = Image.new("RGBA", (32, 96), (0, 0, 255, 255)); strip.paste((10, 200, 30, 255), (0, 0, 32, 32))
    plain = Image.new("RGBA", (16, 16), (150, 150, 150, 255))
    holes = plain.copy(); holes.paste((0, 0, 0, 0), (0, 0, 8, 16))
    with zipfile.ZipFile(z, "w") as f:
        root = "assets/some_pack/textures/"
        for name, im in (("block/stone", red), ("block/lava_still", strip), ("block/grass_block_top", plain), ("block/oak_leaves", holes),
                         ("block/short_grass", holes), ("item/bucket", red.resize((64, 64))), ("block/torch", holes)):
            f.writestr(root + name + ".png", png(im))
        f.writestr(root + "block/dirt.txt", "not a picture"); f.writestr("pack.mcmeta", "{}")
    pics = {(k, n): v for k, n, v in mt.make(mt.Pack(z))}
    of = lambda r, g, b: (r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255
    check(pics[0, "STONE"] == [of(200, 30, 20)] * 256, "32 x 32 made 16 x 16")
    check(pics[0, "LAVA"] == [of(10, 200, 30)] * 256, "a moving one: its first picture")
    check(pics[0, "GRASS TOP"] == [of(*(150 * c // 255 for c in mt.GRASS))] * 256, "grey grass is made green")
    check(mt.KEY not in pics[0, "LEAVES"] and pics[0, "LEAVES"][0] != pics[0, "LEAVES"][15], "leaves have no holes, but dark places")
    check(pics[1, "TUFT"][0] == mt.KEY and pics[1, "TUFT"][15] != mt.KEY, "a plant keeps its see-through parts")
    check(pics[2, "BUCKET"] == [of(200, 30, 20)] * 256 and (2, "TORCH") in pics, "items, and a torch by its block's picture")
    check((0, "DIRT") not in pics, "what the pack hasn't stays the game's own")

    # creatures: every side of a box in a colour of its own, w 8, h 8, d 6 unfolded at 0, 0 (a cow's head)
    pc = mt.pack_creatures
    cow = Image.new("RGBA", (64, 32), (90, 90, 90, 255))
    at = {"top": (6, 0, 8, 6), "bottom": (14, 0, 8, 6), "right": (0, 6, 6, 8), "front": (6, 6, 8, 8), "left": (14, 6, 6, 8), "back": (20, 6, 8, 8)}
    col = {n: (40 * i + 20, 250 - 40 * i, 7 * i, 255) for i, n in enumerate(at)}
    for n, (x, y, w, h) in at.items():
        cow.paste(col[n], (x, y, x + w, y + h))
    cow.putpixel((6, 6), (255, 255, 255, 255))                      # the front's top left: its right eye's side
    for n, x in (("a", 18 + 10), ("b", 18 + 10 + 12 + 10)):         # the body's sides 'n' (its belly) and 's' (its back)
        cow.paste((255, 0, 0, 255) if n == "a" else (0, 0, 255, 255), (x, 4 + 10, x + 12, 32))
    shapes = pc.Shapes(lambda name: cow.copy() if name == "cow/cow" else None).out
    check(list(shapes) == ["COW"], "a pack with a cow alone gives a cow alone")
    boxes, hip, _, _ = shapes["COW"]
    head = next(b for b in boxes if b.part == "HEAD" and b.half[0] == 4)
    sides = dict(zip(("left", "right", "bottom", "top", "back", "front"), head.faces))      # -x +x -y +y -z +z: x to its right
    check(all(sides[n].getpixel((3, 3)) == col[n] for n in at), "each side of its head where it belongs")
    check(sides["front"].getpixel((7, 0)) == (255, 255, 255, 255), "the front the right way round")
    check(head.mid == [0, 20, 11] and head.half == [4, 4, 3], "the head's place %s %s" % (head.mid, head.half))
    body = boxes[0]
    check(body.mid == [0, 17, -1] and body.half == [6, 5, 9], "the body laid down %s %s" % (body.mid, body.half))
    check(body.faces[2].getpixel((5, 9)) == (255, 0, 0, 255) and body.faces[3].getpixel((5, 9)) == (0, 0, 255, 255), "its belly below, its back above")
    data = mt.as_file([], shapes)
    nf, nm, np, nd = struct.unpack_from("<4I", data, 24)
    check(data[:16] == mt.MAGIC2 and len(data) == 24 + 16 + nf * 12 + nm * 40 + np * 28 + nd and np == len(boxes), "a file of the size it says")
    check(mt.as_file([], {})[:16] == mt.MAGIC, "without creatures it is one older games read")
    many = Image.new("RGBA", (16, 16)); many.putdata([(i, 255 - i, i * 7 % 256, 255 if i % 5 else 0) for i in range(256)])
    f = pc.File(); f.face(many)
    w, h, su, sv, n, holes, mean, off = struct.unpack("<6BHI", f.faces[0])
    check((w, h, su, sv, holes) == (16, 16, 4, 4, 1) and 20 < n <= 32 and all((f.dots[2 * n + i] == 0) == (i % 5 == 0) for i in range(256)), "at most 32 colours, holes kept")
    names = set(n.upper() for n in re.findall(r'"([A-Za-z ]+)"', open(os.path.join(here, "..", "src", "animals.c"), encoding="utf-8").read() + open(os.path.join(here, "..", "src", "foes.c"), encoding="utf-8").read()))
    every = pc.Shapes(lambda name: Image.new("RGBA", {"witch": (64, 128), "bat": (32, 32)}.get(name, (64, 64)), (9, 9, 9, 255))).out
    check(len({n.split("/")[0] for n in every}) == 32 and not {n.split("/")[0] for n in every} - names, "32 creatures, every name one of the game's")
print("%d failed" % failed)
sys.exit(failed > 0)
