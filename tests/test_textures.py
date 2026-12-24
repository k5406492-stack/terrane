"""The texture pack tool (tools/make_textures.py) on the game's own pictures and on a made-up pack.
    py -3.13 tests/test_textures.py"""
import importlib.util, os, sys, tempfile, zipfile, io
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
print("%d failed" % failed)
sys.exit(failed > 0)
