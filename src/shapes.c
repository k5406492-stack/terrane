#include "shapes.h"
#include "assets.h"
#include "sprites.h"
#include "world.h"

const int8_t SIDE_STEP[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

_Static_assert(TEX_COUNT <= SPRITE && SPRITE + SPRITES <= 256, "more pictures than bytes for them");
_Static_assert(B_COUNT <= RAW_WART, "a cube and a shape in the making would share a number");
/* 1: a shape, 2: one you bump into */
const uint8_t BLOCK_SHAPED[S_END] = {
    [B_REEDS] = 1, [B_BERRY_BUSH] = 1, [B_WHEAT] = 1,
    [B_GLASS] = 2, [B_LANTERN] = 2, [B_CHEST] = 2, [B_BELL] = 2, [B_RUNE_TABLE] = 2,
    [S_PANE] = 2, [S_LAYER ... S_LOW_END - 1] = 1,
    [B_SHAPED ... S_BED - 1] = 1, [S_BED ... S_WHEAT - 1] = 2, [S_WHEAT ... S_PISTON - 1] = 1,
    [S_PISTON ... S_PLANT - 1] = 2, [S_PLANT ... S_DRIP - 1] = 1,
    [S_DRIP ... S_DRIP + 3] = 2, [S_VINE ... S_FRAME - 1] = 1,
    [S_FRAME] = 2, [S_FRAME + 1] = 2, [S_GATE] = 1, [S_EGG] = 2,
    [S_WART ... S_WART + WART_STAGES - 1] = 1, [S_BREWER ... S_BREWER + 7] = 2
};

static const uint8_t MAT_TEX[MATS] = {TEX_PLANKS, TEX_COBBLE, TEX_BRICKS};
static const uint8_t MAT_BLOCK[MATS] = {B_PLANKS, B_COBBLE, B_BRICKS};

const char *shape_name(Block b)
{
    static const char *const SLABS[MATS] = {"Plank Slab", "Cobble Slab", "Brick Slab"};
    static const char *const STAIRS[MATS] = {"Plank Stairs", "Cobble Stairs", "Brick Stairs"};
    static const char *const SAPS[SAPLINGS] = {"Sapling", "Pine Sapling", "Pale Sapling", "Savanna Sapling",
                                               "Rainforest Sapling", "Blossom Sapling", "Dark Sapling"};
    static const char *const PLANT[PLANTS] = {"Red Flower", "Yellow Flower", "Grass Tuft", "Brown Toadstool", "Red Toadstool",
                                              "Dead Bush"};
    static const char *const WILD[WILDS] = {"Fern", "Blue Flower", "White Flower", "Tall Grass", "Tall Grass"};
    if (shape_block(b))
        return BLOCK_NAMES[b];
    if (b == S_PANE || b == S_LAYER)
        return b == S_PANE ? "Glass Pane" : "Snow Layer";
    if (shape_wild(b))
        return WILD[b - S_WILD];
    if (b >= S_FRAME)
        return shape_brewer(b) ? "Brewing Stand" : shape_wart(b) ? "Ember Wart" : b == S_EGG ? "Dragon Egg" : b == S_GATE ? "Gate" : "Gate Frame";
    if (b >= S_DRIP)
        return shape_drip(b) ? "Pointed Dripstone" : shape_vine(b) ? "Cave Vine" : b == S_CARPET ? "Moss Carpet"
             : shape_cluster(b) ? "Crystal Cluster" : shape_lichen(b) ? "Glow Lichen" : b == S_WEB ? "Cobweb"
             : shape_flow(b) ? BLOCK_NAMES[liquid_source(liquid_kind(b))] : shape_power_rail(b) ? "Powered Rail" : shape_rail(b) ? "Rail" : b == S_BROADLEAF ? "Broadleaf" : "Hanging Roots";
    return shape_torch(b) ? "Torch" : shape_ladder(b) ? "Ladder" : shape_door(b) ? "Door" : shape_bed(b) ? "Bed"
         : b == S_FENCE ? "Fence" : shape_slab(b) ? SLABS[(b - S_SLAB) % MATS]
         : shape_stairs(b) ? STAIRS[(b - S_STAIRS) / 4] : shape_wheat(b) ? "Young Wheat"
         : shape_sapling(b) ? SAPS[b - S_SAPLING] : shape_wire(b) ? "Spark Wire" : shape_lever(b) ? "Lever"
         : shape_button(b) ? "Button" : shape_plate(b) ? "Plate" : shape_spark_torch(b) ? "Spark Torch"
         : shape_repeater(b) ? "Repeater" : shape_piston(b) ? piston_sticky(b) ? "Sticky Piston" : "Piston"
         : shape_head(b) ? "Piston" : shape_plant(b) ? PLANT[b - S_PLANT] : shape_portal(b) ? "Portal" : "";
}

Block shape_like(Block b)
{
    return !shape_only(b) ? b : shape_flow(b) ? liquid_source(liquid_kind(b))
         : b == S_PANE ? B_GLASS : b == S_LAYER ? B_SNOW : shape_wild(b) ? B_LEAVES
         : shape_slab(b) ? MAT_BLOCK[(b - S_SLAB) % MATS]
         : shape_stairs(b) ? MAT_BLOCK[(b - S_STAIRS) / 4]
         : shape_bed(b) || b == S_WEB ? B_WOOL
         : shape_drip(b) ? B_DRIPSTONE : shape_cluster(b) ? B_GEODE : b == S_CARPET ? B_MOSS : shape_rail(b) ? B_IRON_BLOCK
         : b >= S_FRAME ? shape_brewer(b) ? B_COBBLE : shape_wart(b) ? B_EMBER_CAP : b == S_EGG ? B_OBSIDIAN : b == S_GATE ? B_CRYSTAL_BLOCK : B_PALE_STONE
         : b >= S_VINE ? B_LEAVES
         : shape_wire(b) ? B_SPARK_BLOCK : shape_portal(b) ? B_CRYSTAL_BLOCK
         : shape_wheat(b) || shape_sapling(b) || shape_plant(b) ? B_LEAVES : B_PLANKS;
}

RailWay rail_way(Block b)
{
    if (b >= S_RAIL_BEND && b < S_RAIL_UP)
        return (RailWay){{(int8_t)((b - S_RAIL_BEND) & 1 ? SIDE_E : SIDE_W), (int8_t)((b - S_RAIL_BEND) & 2 ? SIDE_S : SIDE_N)}, -1};
    int form = b >= S_POWER_RAIL ? (b - S_POWER_RAIL) % 6 : b >= S_RAIL_UP ? 2 + b - S_RAIL_UP : b - S_RAIL;
    if (form < 2)
        return (RailWay){{(int8_t)(form ? SIDE_N : SIDE_W), (int8_t)(form ? SIDE_S : SIDE_E)}, -1};
    form -= 2;
    return (RailWay){{(int8_t)(form & 2), (int8_t)(form | 1)}, (int8_t)form};
}

static ShapePart box(int x0, int y0, int z0, int x1, int y1, int z1, int top, int side, int bottom)
{
    const ShapePart p = {PART_BOX, {(int8_t)x0, (int8_t)y0, (int8_t)z0}, {(int8_t)x1, (int8_t)y1, (int8_t)z1},
                    {(uint8_t)top, (uint8_t)side, (uint8_t)bottom}, {0, 0, 0}, SIDE_N, 0};
    return p;
}

static ShapePart sheet(int kind, int at, int sprite)
{
    ShapePart p = {(uint8_t)kind, {0, 0, 0}, {16, 16, 16}, {0, (uint8_t)(SPRITE + sprite), 0}, {0, 0, 0}, SIDE_N, 0};
    if (kind == PART_X)
        p.lo[0] = p.hi[0] = (int8_t)at;
    else if (kind == PART_Z)
        p.lo[2] = p.hi[2] = (int8_t)at;
    return p;
}

/* a box against a side of the cell: deep that way, from a to b across, y0 to y1 up */
static ShapePart against(int side, int deep, int a, int b, int y0, int y1, int tex)
{
    const int lo = side & 1 ? 16 - deep : 0;
    return side < SIDE_N ? box(lo, y0, a, lo + deep, y1, b, tex, tex, tex)
                         : box(a, y0, lo, b, y1, lo + deep, tex, tex, tex);
}

static int crossed(int sprite, ShapePart *out)
{
    out[0] = sheet(PART_D1, 0, sprite), out[1] = sheet(PART_D2, 0, sprite);
    return 2;
}

/* The shapes of the blocks that have their own place in the tables. */
static int block_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    switch (b) {
    case B_REEDS: return crossed(SPR_REEDS, out);
    case B_BERRY_BUSH: return crossed(SPR_BERRY_BUSH, out);
    case B_WHEAT:
        out[n++] = sheet(PART_X, 4, SPR_WHEAT_RIPE), out[n++] = sheet(PART_X, 12, SPR_WHEAT_RIPE);
        out[n++] = sheet(PART_Z, 4, SPR_WHEAT_RIPE), out[n++] = sheet(PART_Z, 12, SPR_WHEAT_RIPE);
        break;
    case B_GLASS: {
        const int t = SPRITE + SPR_GLASS;
        out[n] = box(0, 0, 0, 16, 16, 16, t, t, t);
        out[n++].hide = (uint8_t)((joins & 3) | (joins >> 4 & 3) << 2 | (joins >> 2 & 3) << 4);
        break;
    }
    case B_LANTERN: {
        const int t = SPRITE + SPR_LANTERN, top = SPRITE + SPR_LANTERN_TOP, up = joins ? 1 : 0;
        out[n++] = box(5, up, 5, 11, 7 + up, 11, top, t, top);
        out[n++] = box(6, 7 + up, 6, 10, 9 + up, 10, top, t, top);
        out[0].shift[1] = out[1].shift[1] = (int8_t)up;
        if (up)                                       /* its chain, else the ring it is carried by */
            out[n++] = box(7, 10, 7, 9, 16, 9, top, t, top);
        else
            out[n++] = box(7, 9, 7, 9, 11, 9, top, t, top);
        break;
    }
    case B_CHEST: {
        out[n++] = box(1, 0, 1, 15, 14, 15, TEX_CHEST_TOP, TEX_CHEST_SIDE, TEX_CHEST_TOP);
        ShapePart lock = against(joins & 3, 1, 7, 9, 7, 11, TEX_IRON_BLOCK);
        out[n++] = lock;
        break;
    }
    case B_BELL:                                      /* on a beam between two stone posts */
        out[n++] = box(0, 0, 6, 2, 16, 10, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = box(14, 0, 6, 16, 16, 10, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = box(2, 13, 7, 14, 15, 9, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
        out[n++] = box(5, 6, 5, 11, 13, 11, TEX_BELL, TEX_BELL, TEX_BELL);
        out[n++] = box(4, 4, 4, 12, 6, 12, TEX_BELL, TEX_BELL, TEX_BELL);
        break;
    case B_RUNE_TABLE:
        out[n++] = box(0, 0, 0, 16, 12, 16, TEX_RUNE_TOP, TEX_RUNE_SIDE, TEX_GLOAM);
        out[n++] = box(4, 14, 5, 12, 15, 11, TEX_WOOL, TEX_WOOL, TEX_RED_WOOL);    /* the book over it */
        break;
    default: break;
    }
    return n;
}

/* A pane: from the middle to each side it runs on to; alone, both ways across. */
static int pane_parts(int joins, ShapePart *out)
{
    const int t = SPRITE + SPR_GLASS, edge = TEX_IRON_BLOCK;
    int n = 0;
    joins &= 15;
    if (!joins)
        joins = 15;
    if (joins & 3) {
        out[n] = box(joins & 1 ? 0 : 7, 0, 7, joins & 2 ? 16 : 9, 16, 9, edge, t, edge);
        out[n++].hide = (uint8_t)(joins & 3);
    }
    if (joins & 12) {
        out[n] = box(7, 0, joins & 4 ? 0 : 7, 9, 16, joins & 8 ? 16 : 9, edge, t, edge);
        out[n++].hide = (uint8_t)((joins >> 2 & 3) << 4);
    }
    return n;
}

int shape_parts(Block b, int joins, ShapePart *out)
{
    int n = 0;
    if (shape_block(b))
        return block_parts(b, joins, out);
    if (b == S_PANE)
        return pane_parts(joins, out);
    if (b == S_LAYER) {
        out[0] = box(0, 0, 0, 16, 2, 16, TEX_SNOW, TEX_SNOW, TEX_SNOW);
        return 1;
    }
    if (shape_wild(b))
        return crossed(SPR_FERN + b - S_WILD, out);
    if (shape_torch(b)) {
        const int t = SPRITE + SPR_TORCH;
        if (b == S_TORCH) {
            out[n++] = box(7, 0, 7, 9, 10, 9, t, t, t);
            out[n++] = sheet(PART_X, 8, SPR_FLAME), out[n++] = sheet(PART_Z, 8, SPR_FLAME);
        } else {                                      /* on a wall: out from it, and higher */
            const int side = b - S_TORCH - 1, dx = SIDE_STEP[side][0], dz = SIDE_STEP[side][1];
            const int x = 7 + 5 * dx, z = 7 + 5 * dz;
            ShapePart p = box(x, 3, z, x + 2, 13, z + 2, t, t, t);
            p.shift[0] = (int8_t)(-5 * dx), p.shift[1] = -3, p.shift[2] = (int8_t)(-5 * dz);
            out[n++] = p;
            for (int k = PART_X; k <= PART_Z; k++) {
                ShapePart f = sheet(k, k == PART_X ? x + 1 : z + 1, SPR_FLAME);
                f.lo[1] = 3, f.hi[1] = 16;
                f.shift[0] = p.shift[0], f.shift[1] = p.shift[1], f.shift[2] = p.shift[2];
                if (k == PART_X)
                    f.lo[2] = (int8_t)(z - 4), f.hi[2] = (int8_t)(z + 6);
                else
                    f.lo[0] = (int8_t)(x - 4), f.hi[0] = (int8_t)(x + 6);
                out[n++] = f;
            }
            out[n++] = against(side, 2, 7, 9, 4, 6, TEX_DARK_PLANKS);        /* what holds it */
        }
    } else if (shape_ladder(b)) {
        const int side = b - S_LADDER;
        out[n++] = sheet(side < SIDE_N ? PART_X : PART_Z, side & 1 ? 15 : 1, SPR_LADDER);
    } else if (shape_door(b)) {
        out[n] = against((b - S_DOOR) & 3, 3, 0, 16, 0, 16, (b - S_DOOR) & 4 ? TEX_DOOR_TOP : TEX_DOOR);
        out[n].tex[0] = out[n].tex[2] = TEX_PLANKS;
        n++;
    } else if (shape_bed(b)) {
        const int dir = (b - S_BED) & 3, head = (b - S_BED) & 4;
        out[n] = box(0, 3, 0, 16, 9, 16, SPRITE + (head ? SPR_BED_HEAD : SPR_BED_FOOT),
                     SPRITE + (head ? SPR_BED_SIDE_HEAD : SPR_BED_SIDE), TEX_PLANKS);
        out[n++].turn = (uint8_t)dir;
        /* two legs, at its end */
        const int end = head ? dir : side_across(dir);
        for (int k = 0; k < 2; k++) {
            const int a = k ? 13 : 0;
            out[n++] = against(end, 3, a, a + 3, 0, 3, TEX_DARK_PLANKS);
        }
    } else if (b == S_FENCE) {
        out[n++] = box(6, 0, 6, 10, 16, 10, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS);
        for (int side = 0; side < 4; side++)
            if (joins >> side & 1)
                for (int y = 6; y <= 12; y += 6) {
                    const int lo = side & 1 ? 10 : 0;
                    out[n++] = side < SIDE_N ? box(lo, y, 7, lo + 6, y + 3, 9, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS)
                                             : box(7, y, lo, 9, y + 3, lo + 6, TEX_PLANKS, TEX_PLANKS, TEX_PLANKS);
                }
    } else if (shape_slab(b)) {
        const int t = MAT_TEX[(b - S_SLAB) % MATS], up = b - S_SLAB >= MATS ? 8 : 0;
        out[n++] = box(0, up, 0, 16, up + 8, 16, t, t, t);
    } else if (shape_stairs(b)) {
        const int t = MAT_TEX[(b - S_STAIRS) / 4], side = (b - S_STAIRS) & 3;
        out[n++] = box(0, 0, 0, 16, 8, 16, t, t, t);
        out[n++] = against(side, 8, 0, 16, 8, 16, t);
    } else if (shape_wheat(b)) {
        const int s = SPR_WHEAT_0 + b - S_WHEAT;
        out[n++] = sheet(PART_X, 4, s), out[n++] = sheet(PART_X, 12, s);
        out[n++] = sheet(PART_Z, 4, s), out[n++] = sheet(PART_Z, 12, s);
    } else if (shape_sapling(b)) {
        const int s = SPR_SAPLING_BROAD + b - S_SAPLING;
        out[n++] = sheet(PART_D1, 0, s), out[n++] = sheet(PART_D2, 0, s);
    } else if (shape_plant(b)) {
        const int s = SPR_FLOWER_RED + b - S_PLANT;
        out[n++] = sheet(PART_D1, 0, s), out[n++] = sheet(PART_D2, 0, s);
    } else if (shape_wire(b)) {
        const int t = b > S_WIRE ? TEX_SPARK_BLOCK : TEX_WIRE_OFF;
        if (joins == 3)                               /* straight on */
            out[n++] = box(0, 0, 7, 16, 1, 9, t, t, t);
        else if (joins == 12)
            out[n++] = box(7, 0, 0, 9, 1, 16, t, t, t);
        else {
            out[n++] = box(6, 0, 6, 10, 1, 10, t, t, t);
            for (int side = 0; side < 4; side++)
                if (joins >> side & 1) {
                    const int lo = side & 1 ? 10 : 0;
                    out[n++] = side < SIDE_N ? box(lo, 0, 7, lo + 6, 1, 9, t, t, t) : box(7, 0, lo, 9, 1, lo + 6, t, t, t);
                }
        }
    } else if (shape_lever(b)) {
        const int at = (b - S_LEVER) % 5, on = b - S_LEVER >= 5;
        if (!at) {
            out[n++] = box(5, 0, 4, 11, 3, 12, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
            out[n++] = box(7, 3, on ? 9 : 5, 9, 9, on ? 11 : 7, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
            out[n++] = box(7, 9, on ? 11 : 3, 9, 11, on ? 13 : 5, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK);
        } else {
            out[n++] = against(at - 1, 3, 5, 11, 4, 12, TEX_COBBLE);
            const int y = on ? 4 : 10, dx = SIDE_STEP[at - 1][0], dz = SIDE_STEP[at - 1][1], x = 7 + 2 * dx, z = 7 + 2 * dz;
            out[n++] = box(x, y, z, x + 2, y + 3, z + 2, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
            out[n++] = box(x - 2 * dx, on ? 2 : 13, z - 2 * dz, x - 2 * dx + 2, on ? 4 : 15, z - 2 * dz + 2,
                           TEX_SPARK_BLOCK, TEX_SPARK_BLOCK, TEX_SPARK_BLOCK);
        }
    } else if (shape_button(b)) {
        out[n++] = against((b - S_BUTTON) & 3, (b - S_BUTTON) & 4 ? 1 : 2, 5, 11, 6, 10, TEX_STONE);
    } else if (shape_plate(b)) {
        out[n++] = box(1, 0, 1, 15, b > S_PLATE ? 1 : 2, 15, TEX_STONE, TEX_STONE, TEX_STONE);
    } else if (shape_spark_torch(b)) {
        const int at = (b - S_SPARK_TORCH) % 5, t = SPRITE + (b - S_SPARK_TORCH >= 5 ? SPR_SPARK_TORCH_OFF : SPR_SPARK_TORCH);
        const int dx = at ? SIDE_STEP[at - 1][0] : 0, dz = at ? SIDE_STEP[at - 1][1] : 0, y = at ? 3 : 0;
        out[n] = box(7 + 5 * dx, y, 7 + 5 * dz, 9 + 5 * dx, y + 10, 9 + 5 * dz, t, t, t);
        out[n].shift[0] = (int8_t)(-5 * dx), out[n].shift[1] = (int8_t)-y, out[n].shift[2] = (int8_t)(-5 * dz);
        n++;
    } else if (shape_repeater(b)) {
        const int side = (b - S_REPEATER) & 3, t = SPRITE + (b - S_REPEATER >= 4 ? SPR_SPARK_TORCH : SPR_SPARK_TORCH_OFF);
        const int l = b - S_REPEATER >= 4 ? TEX_SPARK_BLOCK : TEX_WIRE_OFF;
        out[n++] = box(0, 0, 0, 16, 2, 16, TEX_POLISHED, TEX_POLISHED, TEX_POLISHED);
        out[n++] = side < SIDE_N ? box(5, 2, 7, 11, 3, 9, l, l, l) : box(7, 2, 5, 9, 3, 11, l, l, l);
        for (int k = -4; k <= 4; k += 8) {            /* two little torches; the shift keeps their heads on */
            const int x = 7 + k * SIDE_STEP[side][0], z = 7 + k * SIDE_STEP[side][1];
            out[n] = box(x, 2, z, x + 2, 7, z + 2, t, t, t);
            out[n].shift[0] = (int8_t)(7 - x), out[n].shift[1] = 3, out[n].shift[2] = (int8_t)(7 - z);
            n++;
        }
    } else if (shape_piston(b)) {
        const int way = piston_way(b), out_ = piston_out(b), face = piston_sticky(b) ? TEX_STICKY_FACE : TEX_PISTON_FACE;
        if (way == DIR_UP) {
            out[n++] = box(0, 0, 0, 16, 12, 16, TEX_COBBLE, TEX_PISTON_SIDE, TEX_COBBLE);
            if (!out_)
                out[n++] = box(0, 12, 0, 16, 16, 16, face, TEX_PISTON_SIDE, TEX_COBBLE);
        } else {
            out[n++] = against(side_across(way), 12, 0, 16, 0, 16, TEX_COBBLE);
            if (!out_)
                out[n++] = against(way, 4, 0, 16, 0, 16, face);
        }
    } else if (shape_head(b)) {
        const int way = piston_way(b);
        if (way == DIR_UP) {
            out[n++] = box(0, 12, 0, 16, 16, 16, TEX_PISTON_FACE, TEX_PISTON_SIDE, TEX_PISTON_FACE);
            out[n++] = box(6, 0, 6, 10, 12, 10, TEX_DARK_PLANKS, TEX_DARK_PLANKS, TEX_DARK_PLANKS);
        } else {
            out[n++] = against(way, 4, 0, 16, 0, 16, TEX_PISTON_FACE);
            out[n++] = against(side_across(way), 12, 6, 10, 6, 10, TEX_DARK_PLANKS);
        }
    } else if (shape_drip(b)) {
        return crossed(SPR_DRIP_TIP + b - S_DRIP, out);
    } else if (shape_vine(b)) {
        return crossed(SPR_VINE + b - S_VINE, out);
    } else if (b == S_ROOTS || b == S_WEB) {
        return crossed(b == S_WEB ? SPR_WEB : SPR_ROOTS, out);
    } else if (b == S_CARPET) {
        out[n++] = box(0, 0, 0, 16, 1, 16, TEX_MOSS, TEX_MOSS, TEX_MOSS);
    } else if (shape_flow(b)) {                       /* (render.c draws them its own way) */
        const int t = BLOCK_TEX[liquid_source(liquid_kind(b))][0];
        out[n++] = box(0, 0, 0, 16, 2 * liquid_high(b), 16, t, t, t);
    } else if (shape_rail(b)) {
        const RailWay a = rail_way(b);
        static const uint8_t BEND[4] = {SIDE_N, SIDE_E, SIDE_W, SIDE_S};     /* (drawn from west to north) */
        const int bend = a.end[1] != side_across(a.end[0]);
        const int t = SPRITE + (shape_power_rail(b) ? b >= S_POWER_RAIL + 6 ? SPR_RAIL_POWER_ON : SPR_RAIL_POWER : bend ? SPR_RAIL_BEND : SPR_RAIL);
        out[n] = box(0, 0, 0, 16, a.up < 0 ? 1 : 16, 16, t, t, t);
        out[n].turn = bend ? BEND[b - S_RAIL_BEND] : a.end[0] == SIDE_N ? SIDE_N : SIDE_E;
        if (a.up >= 0)
            out[n].kind = PART_UP, out[n].turn = (uint8_t)a.up;
        out[n++].hide = 0x3f & ~(1 << 3);             /* its top alone */
    } else if (b == S_BROADLEAF) {
        const int t = SPRITE + SPR_BROADLEAF;
        out[n++] = box(7, 0, 9, 9, 13, 11, TEX_MOSS, TEX_MOSS, TEX_MOSS);
        out[n] = box(0, 13, 0, 16, 14, 16, t, t, t);
        out[n++].hide = 0x33;
    } else if (shape_lichen(b)) {
        const int at = b - S_LICHEN, t = SPRITE + SPR_LICHEN;
        if (at && at < 5) {
            out[n++] = sheet(at - 1 < SIDE_N ? PART_X : PART_Z, (at - 1) & 1 ? 15 : 1, SPR_LICHEN);
        } else {
            out[n] = at ? box(0, 15, 0, 16, 16, 16, t, t, t) : box(0, 0, 0, 16, 1, 16, t, t, t);
            out[n++].hide = 0x3f & ~(1 << (at ? 2 : 3));
        }
    } else if (shape_cluster(b)) {                    /* six crystals out of the rock: where, how thick, how long */
        static const int8_t C[6][4] = {{6, 6, 4, 12}, {2, 8, 3, 8}, {11, 4, 3, 9}, {9, 11, 3, 7}, {4, 2, 3, 6}, {4, 12, 2, 5}};
        const int at = b - S_CLUSTER;
        for (int k = 0; k < 6; k++) {
            const int p = C[k][0], q = C[k][1], s = C[k][2], l = C[k][3];
            out[n++] = !at ? box(p, 0, q, p + s, l, q + s, TEX_GEODE, TEX_GEODE, TEX_GEODE)
                     : at == 5 ? box(p, 16 - l, q, p + s, 16, q + s, TEX_GEODE, TEX_GEODE, TEX_GEODE)
                     : against(at - 1, l, p, p + s, q, q + s, TEX_GEODE);
        }
    } else if (shape_frame(b)) {
        out[n++] = box(0, 0, 0, 16, 13, 16, SPRITE + SPR_FRAME_TOP, SPRITE + SPR_FRAME_SIDE, TEX_PALE_STONE);
        if (b > S_FRAME)
            out[n++] = box(4, 13, 4, 12, 16, 12, SPRITE + SPR_FRAME_EYE, SPRITE + SPR_FRAME_EYE, SPRITE + SPR_FRAME_EYE);
    } else if (b == S_GATE) {
        const int t = SPRITE + SPR_GATE;
        out[n] = box(0, 11, 0, 16, 12, 16, t, t, t);
        out[n++].hide = 0x33;
    } else if (b == S_EGG) {
        static const int8_t E[5][3] = {{3, 0, 2}, {1, 2, 8}, {2, 8, 12}, {4, 12, 15}, {6, 15, 16}};
        const int t = SPRITE + SPR_EGG;
        for (int k = 0; k < 5; k++)
            out[n++] = box(E[k][0], E[k][1], E[k][0], 16 - E[k][0], E[k][2], 16 - E[k][0], t, t, t);
    } else if (shape_wart(b)) {
        const int s = SPR_WART_0 + b - S_WART;
        out[n++] = sheet(PART_X, 4, s), out[n++] = sheet(PART_X, 12, s), out[n++] = sheet(PART_Z, 4, s), out[n++] = sheet(PART_Z, 12, s);
    } else if (shape_brewer(b)) {                  /* a rod on three stones, and an arm out from it for each bottle */
        const int rod = SPRITE + SPR_BREWER;
        out[n++] = box(7, 0, 7, 9, 14, 9, rod, rod, rod);
        out[n++] = box(9, 0, 5, 15, 2, 11, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        out[n++] = box(1, 0, 1, 7, 2, 7, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        out[n++] = box(1, 0, 9, 7, 2, 15, TEX_COBBLE, TEX_COBBLE, TEX_COBBLE);
        for (int k = 0; k < 3; k++) {
            const int s = (b - S_BREWER) >> k & 1 ? SPR_BREWER_FULL : SPR_BREWER;
            out[n] = sheet(k ? PART_X : PART_Z, k ? 4 : 8, s);
            if (!k)
                out[n].lo[0] = 9;
            else if (k == 1)
                out[n].hi[2] = 7;
            else
                out[n].lo[2] = 9;
            n++;
        }
    } else if (shape_portal(b)) {
        out[n++] = sheet(b > S_PORTAL ? PART_X : PART_Z, 8, SPR_PORTAL);
    }
    return n;
}

static ShapeBox sixteenths(int x0, int y0, int z0, int x1, int y1, int z1)
{
    const ShapeBox s = {{(int8_t)x0, (int8_t)y0, (int8_t)z0}, {(int8_t)x1, (int8_t)y1, (int8_t)z1}};
    return s;
}

static ShapeBox side_box(int side, int deep, int y0, int y1)
{
    const ShapePart p = against(side, deep, 0, 16, y0, y1, 0);
    return sixteenths(p.lo[0], p.lo[1], p.lo[2], p.hi[0], p.hi[1], p.hi[2]);
}

int shape_bumps(Block b, int joins, ShapeBox *out)
{
    int n = 0;
    if (b == B_GLASS || b == B_BELL) {
        out[n++] = sixteenths(0, 0, b == B_BELL ? 4 : 0, 16, 16, b == B_BELL ? 12 : 16);
    } else if (b == B_CHEST) {
        out[n++] = sixteenths(1, 0, 1, 15, 14, 15);
    } else if (b == B_LANTERN) {
        out[n++] = sixteenths(5, 0, 5, 11, 9, 11);
    } else if (b == B_RUNE_TABLE) {
        out[n++] = sixteenths(0, 0, 0, 16, 12, 16);
    } else if (b == S_PANE) {
        ShapePart p[SHAPE_PARTS];
        const int m = pane_parts(joins, p);
        for (int i = 0; i < m; i++)
            out[n++] = sixteenths(p[i].lo[0], 0, p[i].lo[2], p[i].hi[0], 16, p[i].hi[2]);
    } else if (shape_door(b)) {
        out[n++] = side_box((b - S_DOOR) & 3, 3, 0, 16);
    } else if (shape_frame(b) || b == S_EGG) {
        const int e = b == S_EGG;
        out[n++] = sixteenths(e, 0, e, 16 - e, e ? 16 : 13, 16 - e);
    } else if (shape_brewer(b)) {
        out[n++] = sixteenths(1, 0, 1, 15, 2, 15), out[n++] = sixteenths(7, 0, 7, 9, 14, 9);
    } else if (shape_bed(b)) {
        out[n++] = sixteenths(0, 0, 0, 16, 9, 16);
    } else if (b == S_FENCE) {
        out[n++] = sixteenths(6, 0, 6, 10, 24, 10);
        for (int side = 0; side < 4; side++)
            if (joins >> side & 1)
                out[n++] = side < SIDE_N ? sixteenths(side & 1 ? 10 : 0, 0, 6, side & 1 ? 16 : 6, 24, 10)
                                         : sixteenths(6, 0, side & 1 ? 10 : 0, 10, 24, side & 1 ? 16 : 6);
    } else if (shape_slab(b)) {
        const int up = b - S_SLAB >= MATS ? 8 : 0;
        out[n++] = sixteenths(0, up, 0, 16, up + 8, 16);
    } else if (shape_stairs(b)) {
        out[n++] = sixteenths(0, 0, 0, 16, 8, 16);
        out[n++] = side_box((b - S_STAIRS) & 3, 8, 8, 16);
    } else if (shape_drip(b)) {
        const int thin = b == S_DRIP + DRIP_TIP || b == S_DRIP + DRIP_DOWN_TIP;
        out[n++] = sixteenths(thin ? 5 : 3, 0, thin ? 5 : 3, thin ? 11 : 13, 16, thin ? 11 : 13);
    } else if (shape_piston(b) && !piston_out(b)) {
        out[n++] = sixteenths(0, 0, 0, 16, 16, 16);
    } else if (shape_piston(b) || shape_head(b)) {
        ShapePart p[SHAPE_PARTS];
        const int m = shape_parts(b, 0, p);
        for (int i = 0; i < m; i++)
            out[n++] = sixteenths(p[i].lo[0], p[i].lo[1], p[i].lo[2], p[i].hi[0], p[i].hi[1], p[i].hi[2]);
    }
    return n;
}

void shape_bounds(Block b, int joins, ShapeBox *out)
{
    if (b == B_REEDS || b == B_BERRY_BUSH || b == B_WHEAT || shape_wild(b)) {
        const int low = b == S_WILD + WILD_BLUE || b == S_WILD + WILD_WHITE;
        *out = b == B_WHEAT ? sixteenths(1, 0, 1, 15, 15, 15) : sixteenths(2, 0, 2, 14, low ? 11 : b == B_BERRY_BUSH ? 14 : 16, 14);
        return;
    }
    if (shape_ladder(b)) {
        *out = side_box(b - S_LADDER, 2, 0, 16);
        return;
    }
    if (shape_wheat(b) || shape_wart(b)) {
        *out = sixteenths(1, 0, 1, 15, shape_wart(b) ? 5 + 3 * (b - S_WART) : 5 + 4 * (b - S_WHEAT), 15);
        return;
    }
    if (shape_brewer(b)) {
        *out = sixteenths(1, 0, 1, 15, 14, 15);
        return;
    }
    if (shape_drip(b) || shape_vine(b) || b == S_WEB || b == S_ROOTS) {
        *out = b == S_WEB ? sixteenths(0, 0, 0, 16, 16, 16) : sixteenths(3, b == S_ROOTS ? 6 : 0, 3, 13, 16, 13);
        return;
    }
    if (shape_rail(b) && rail_way(b).up >= 0) {
        *out = sixteenths(0, 0, 0, 16, 16, 16);
        return;
    }
    if (shape_lichen(b) || shape_rail(b) || b == S_CARPET) {
        const int at = shape_lichen(b) ? b - S_LICHEN : 0;
        *out = !at ? sixteenths(0, 0, 0, 16, 2, 16) : at == 5 ? sixteenths(0, 14, 0, 16, 16, 16) : side_box(at - 1, 2, 0, 16);
        return;
    }
    if (shape_sapling(b) || shape_plant(b)) {
        *out = sixteenths(3, 0, 3, 13, shape_plant(b) ? 11 : 13, 13);
        return;
    }
    ShapePart p[SHAPE_PARTS];
    const int n = shape_parts(b, joins, p);
    *out = sixteenths(16, 16, 16, 0, 0, 0);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) {
            out->lo[k] = p[i].lo[k] < out->lo[k] ? p[i].lo[k] : out->lo[k];
            out->hi[k] = p[i].hi[k] > out->hi[k] ? p[i].hi[k] : out->hi[k];
        }
    if (shape_wire(b)) {
        *out = sixteenths(1, 0, 1, 15, 2, 15);
        return;
    }
    if (shape_torch(b) || shape_spark_torch(b))       /* (a thin thing is hard to aim at) */
        for (int k = 0; k < 3; k += 2)
            out->lo[k] = (int8_t)(out->lo[k] - (out->lo[k] > 1)), out->hi[k] = (int8_t)(out->hi[k] + (out->hi[k] < 15));
}
