#include "spark.h"
#include "cart.h"
#include <string.h>

/* the six neighbours: the four sides (SIDE_*), up, down */
static const int8_t SIX[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, -1, 0}};
enum { UP = 4, DOWN = 5 };

void spark_reset(Spark *s)
{
    memset(s, 0, sizeof *s);
    s->dirty = 1;                       /* (a world just loaded: look once) */
}

void spark_poke(Spark *s, int x, int y, int z)
{
    s->dirty = 1;
    if (s->pokes < (int)(sizeof s->poke / sizeof *s->poke))
        s->poke[s->pokes++] = (SparkCell){x, y, z};
}

/* A whole block that takes a spark in and hands it on to what touches it. */
static int conducts(Block b)
{
    return block_solid(b) && !block_shaped(b) && b != B_GLASS && b != B_SPARK_BLOCK && b != B_KEG;
}

/* The side a lever, button or torch is fixed to (0 .. 3, or DOWN), -1 for anything else. */
static int fixed_to(Block b)
{
    const int at = shape_lever(b) ? (b - S_LEVER) % 5 : shape_spark_torch(b) ? (b - S_SPARK_TORCH) % 5 : shape_button(b) ? 1 + ((b - S_BUTTON) & 3) : -1;
    return at < 0 ? -1 : at ? at - 1 : DOWN;
}

static int switch_on(Block b)
{
    return (shape_lever(b) && b - S_LEVER >= 5) || (shape_button(b) && (b - S_BUTTON) & 4) || b == S_PLATE + 1;
}
static int torch_on(Block b) { return shape_spark_torch(b) && b - S_SPARK_TORCH < 5; }
static int repeater_on(Block b) { return shape_repeater(b) && b - S_REPEATER >= 4; }

/* Does b give a spark to its neighbour on side d by itself? */
static int gives(Block b, int d)
{
    return b == B_SPARK_BLOCK || switch_on(b) || (torch_on(b) && fixed_to(b) != d) || (repeater_on(b) && ((b - S_REPEATER) & 3) == d);
}

/* Is the wire at (x, y, z) laid towards side d? One with nothing on that side goes straight on. */
static int wire_points(const World *w, int x, int y, int z, int d)
{
    const int joins = world_joins(w, x, y, z, S_WIRE);
    return joins >> d & 1 || !joins || joins == 1 << side_across(d);
}

/* Does the whole block at (x, y, z) hold a spark? strong: from a switch, a torch under it or a
 * repeater (it hands that on to wires too), not only from a wire. */
static int held(const World *w, int x, int y, int z, int strong)
{
    for (int d = 0; d < 6; d++) {
        const int nx = x + SIX[d][0], ny = y + SIX[d][1], nz = z + SIX[d][2];
        const Block b = world_get(w, nx, ny, nz);
        if (!block_shaped(b))
            continue;
        const int back = d ^ 1;                         /* from it to us */
        if ((switch_on(b) && (b == S_PLATE + 1 ? d == UP : fixed_to(b) == back)) || (torch_on(b) && d == DOWN) ||
            (repeater_on(b) && ((b - S_REPEATER) & 3) == back))
            return 1;
        if (!strong && b == S_WIRE + 1 && (d == UP || (d < 4 && wire_points(w, nx, ny, nz, back))))
            return 1;
    }
    return 0;
}

/* Does the cell (x, y, z) get a spark over side d? */
static int over_side(const World *w, int x, int y, int z, int d)
{
    const int nx = x + SIX[d][0], ny = y + SIX[d][1], nz = z + SIX[d][2];
    const Block b = world_get(w, nx, ny, nz);
    if (gives(b, d ^ 1))
        return 1;
    if (b == S_WIRE + 1)
        return d == UP || (d < 4 && wire_points(w, nx, ny, nz, d ^ 1));
    return conducts(b) && held(w, nx, ny, nz, 0);
}

int spark_at(const World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    for (int d = 0; d < 6; d++)
        if (!(shape_piston(b) && d == piston_way(b)) && over_side(w, x, y, z, d))
            return 1;
    return 0;
}

/* ---- the parts near you, and a way to find a wire among them ------------------------------- */
typedef struct { int32_t x, z; Block b; uint8_t y, level; } Part;
static Part part[SPARK_PARTS];
static int parts;
#define HASH 1024
static int16_t at_hash[HASH];

static unsigned hash_of(int x, int y, int z) { return ((unsigned)x * 73u + (unsigned)y * 1237u + (unsigned)z * 419u) % HASH; }

static int part_at(int x, int y, int z)
{
    for (unsigned h = hash_of(x, y, z); at_hash[h] >= 0; h = (h + 1) % HASH) {
        const Part *p = &part[at_hash[h]];
        if (p->x == x && p->z == z && p->y == y)
            return at_hash[h];
    }
    return -1;
}

static void collect(const World *w, int px, int pz)
{
    parts = 0;
    memset(at_hash, 0xFF, sizeof at_hash);
    for (int cx = chunk_of(px) - SPARK_NEAR; cx <= chunk_of(px) + SPARK_NEAR; cx++)
        for (int cz = chunk_of(pz) - SPARK_NEAR; cz <= chunk_of(pz) + SPARK_NEAR; cz++) {
            const ShapeSlot *s = &w->shapes[cx & (SLOTS - 1)][cz & (SLOTS - 1)];
            if (!s->n || !world_loaded(w, cx * CHUNK, cz * CHUNK))
                continue;
            for (int i = 0; i < s->n && parts < SPARK_PARTS; i++) {
                const Block b = s->id[i];
                if (!IN_RANGE(b, S_WIRE, S_HEAD - S_WIRE))
                    continue;
                Part *p = &part[parts];
                p->x = cx * CHUNK + (s->at[i] >> 10), p->z = cz * CHUNK + (s->at[i] >> 6 & 15), p->y = s->at[i] & 63;
                p->b = b, p->level = 0;
                unsigned h = hash_of(p->x, p->y, p->z);
                while (at_hash[h] >= 0)
                    h = (h + 1) % HASH;
                at_hash[h] = (int16_t)parts++;
            }
        }
}

/* The wires' levels, flooding out from what gives a spark; those that changed are changed. */
static int wires(World *w)
{
    static int16_t queue[SPARK_PARTS];
    int n = 0, changed = 0;
    for (int i = 0; i < parts; i++) {
        Part *p = &part[i];
        if (!shape_wire(p->b))
            continue;
        for (int d = 0; d < 6 && !p->level; d++) {
            const int nx = p->x + SIX[d][0], ny = p->y + SIX[d][1], nz = p->z + SIX[d][2];
            const Block b = world_get(w, nx, ny, nz);
            if (gives(b, d ^ 1) || (conducts(b) && held(w, nx, ny, nz, 1)))
                p->level = SPARK_REACH, queue[n++] = (int16_t)i;
        }
    }
    for (int at = 0; at < n; at++) {                    /* (levels only go down along the queue) */
        const Part *p = &part[queue[at]];
        if (p->level <= 1)
            continue;
        const int roof = conducts(world_get(w, p->x, p->y + 1, p->z));
        for (int d = 0; d < 4; d++) {
            const int nx = p->x + SIX[d][0], nz = p->z + SIX[d][2], wall = conducts(world_get(w, nx, p->y, nz));
            const int next = !wall && part_at(nx, p->y, nz) >= 0 && shape_wire(part[part_at(nx, p->y, nz)].b) ? part_at(nx, p->y, nz)
                           : wall ? (roof ? -1 : part_at(nx, p->y + 1, nz)) : part_at(nx, p->y - 1, nz);
            if (next < 0 || !shape_wire(part[next].b) || part[next].level)
                continue;
            part[next].level = (uint8_t)(p->level - 1);
            queue[n++] = (int16_t)next;
        }
    }
    for (int i = 0; i < parts; i++) {
        Part *p = &part[i];
        const Block be = (Block)(S_WIRE + (p->level > 0));
        if (shape_wire(p->b) && p->b != be)
            world_edit(w, p->x, p->y, p->z, p->b = be), changed++;
    }
    return changed;
}

/* ---- pistons ------------------------------------------------------------------------------- */
enum { FREE, BREAKS, MOVES, STOPS };
static int in_the_way(Block b)
{
    if (!block_firm(b))
        return FREE;
    if (b == B_GLASS || b == S_PANE)
        return MOVES;
    if (b == B_CHEST || b == B_RUNE_TABLE)
        return STOPS;
    if (block_shaped(b))
        return shape_slab(b) || shape_stairs(b) || b == S_FENCE || (shape_piston(b) && !piston_out(b)) ? MOVES
             : shape_door(b) || shape_bed(b) || shape_piston(b) || shape_head(b) || shape_portal(b) || (b >= S_FRAME && !shape_wart(b)) ? STOPS : BREAKS;
    return b == B_OBSIDIAN || b == B_FURNACE || b == B_FURNACE_LIT || b == B_DOOR || b == B_DOOR_TOP
         ? STOPS : MOVES;
}

static void note_moved(Spark *s, int x, int y, int z)
{
    if (s->out.n_moved < SPARK_OUT)
        s->out.moved[s->out.n_moved++] = (SparkCell){x, y, z};
    spark_poke(s, x, y, z);
}

static int piston(Spark *s, World *w, int x, int y, int z, Block b, int on)
{
    const int way = piston_way(b), d = way == DIR_UP ? UP : way;
    const int dx = SIX[d][0], dy = SIX[d][1], dz = SIX[d][2];
    int hx = x + dx, hy = y + dy, hz = z + dz;
    if (on == piston_out(b) || !world_loaded(w, hx, hz) || hy >= WORLD_H)
        return 0;
    if (!on) {                                          /* back in, a sticky one with what it holds */
        world_edit(w, x, y, z, (Block)(b - 5));
        const Block next = world_get(w, hx + dx, hy + dy, hz + dz);
        const int pull = piston_sticky(b) && hy + dy < WORLD_H && world_loaded(w, hx + dx, hz + dz) && in_the_way(next) == MOVES;
        world_edit(w, hx, hy, hz, pull ? next : B_AIR);
        if (pull)
            world_edit(w, hx + dx, hy + dy, hz + dz, B_AIR), note_moved(s, hx + dx, hy + dy, hz + dz);
        note_moved(s, hx, hy, hz);
        return 2;
    }
    Block row[SPARK_PUSHES + 1];
    int n = 0;
    for (;; n++) {
        const int cx = hx + n * dx, cy = hy + n * dy, cz = hz + n * dz;
        if (cy >= WORLD_H || !world_loaded(w, cx, cz))
            return 0;
        row[n < SPARK_PUSHES ? n : SPARK_PUSHES] = world_get(w, cx, cy, cz);
        const int is = in_the_way(row[n]);
        if (is == STOPS || (is == MOVES && n == SPARK_PUSHES))
            return 0;
        if (is == MOVES)
            continue;
        if (is == BREAKS && s->out.n_broke < SPARK_OUT) {
            s->out.broke[s->out.n_broke].at = (SparkCell){cx, cy, cz};
            s->out.broke[s->out.n_broke++].block = row[n];
        }
        break;
    }
    for (int k = n; k > 0; k--) {
        world_edit(w, hx + k * dx, hy + k * dy, hz + k * dz, row[k - 1]);
        note_moved(s, hx + k * dx, hy + k * dy, hz + k * dz);
    }
    world_edit(w, hx, hy, hz, (Block)(S_HEAD + way));
    world_edit(w, x, y, z, (Block)(b + 5));
    note_moved(s, hx, hy, hz);
    if (s->out.n_push < 4) {
        s->out.push[s->out.n_push].from = (SparkCell){hx, hy, hz};
        s->out.push[s->out.n_push].way = (uint8_t)d, s->out.push[s->out.n_push++].n = (uint8_t)(n + 1);
    }
    return n + 2;
}

/* A door moves only as its spark comes or goes, so that you can still use it by hand. */
static int door(Spark *s, World *w, int x, int y, int z, Block b)
{
    if ((b - S_DOOR) & 4)
        b = world_get(w, x, --y, z);
    const Block top = world_get(w, x, y + 1, z);
    if (!shape_door(b) || !shape_door(top))
        return 0;
    const uint8_t on = (uint8_t)(spark_at(w, x, y, z) || spark_at(w, x, y + 1, z));
    const int most = (int)(sizeof s->door / sizeof *s->door);
    int i = 0;
    while (i < s->n_door && !(s->door[i].at.x == x && s->door[i].at.y == y && s->door[i].at.z == z))
        i++;
    if (i == s->n_door) {
        if (s->n_door < most)
            s->n_door++;
        else
            i = s->next_door, s->next_door = (s->next_door + 1) % most;
        s->door[i].at = (SparkCell){x, y, z}, s->door[i].on = 0;
    }
    if (s->door[i].on == on)
        return 0;
    s->door[i].on = on;
    world_edit(w, x, y, z, door_swung(b));
    world_edit(w, x, y + 1, z, door_swung(top));
    return 2;
}

/* Powered rails hand a spark on to each other, 8 further: all that hang together with this one. */
static int power_rails(World *w, int x, int y, int z)
{
    enum { FAR = 16, HANDS_ON = 8 };
    RailAt line[2 * FAR + 1];
    int lit[2 * FAR + 1], lo = FAR, hi = FAR, changed = 0;
    line[FAR] = (RailAt){x, y, z, 0, world_get(w, x, y, z)};
    for (int back = 0; back < 2; back++) {
        RailAt at = line[FAR], to;
        for (int k = back, n = 1; n <= FAR; n++) {
            if (!rail_next(w, at.x, at.y, at.z, k, &to) || !shape_power_rail(to.b) || (to.x == x && to.y == y && to.z == z))
                break;
            k = !to.end, at = to;
            if (back)
                line[--lo] = to;
            else
                line[++hi] = to;
        }
    }
    for (int i = lo; i <= hi; i++)
        lit[i] = spark_at(w, line[i].x, line[i].y, line[i].z);
    for (int i = lo; i <= hi; i++) {
        int on = 0;
        for (int k = i - HANDS_ON < lo ? lo : i - HANDS_ON; k <= i + HANDS_ON && k <= hi; k++)
            on |= lit[k];
        const Block b = line[i].b, be = (Block)(S_POWER_RAIL + (b - S_POWER_RAIL) % 6 + (on ? 6 : 0));
        /* (what lies beyond this end may light the last ones: they are looked at from there) */
        if (be != b && (on || ((i - lo >= HANDS_ON || lo > 0) && (hi - i >= HANDS_ON || hi < 2 * FAR))))
            world_edit(w, line[i].x, line[i].y, line[i].z, be), changed++;
    }
    return changed;
}

/* What the thing in the cell does about its spark: how many blocks changed. */
static int does(Spark *s, World *w, int x, int y, int z)
{
    const Block b = world_get(w, x, y, z);
    if (b == B_LAMP || b == B_LAMP_LIT) {
        const uint8_t be = spark_at(w, x, y, z) ? B_LAMP_LIT : B_LAMP;
        if (be == b)
            return 0;
        world_edit(w, x, y, z, be);
        return 1;
    }
    if (b == B_KEG) {
        if (s->out.n_lit < 8 && spark_at(w, x, y, z)) {
            for (int i = 0; i < s->out.n_lit; i++)
                if (s->out.lit[i].x == x && s->out.lit[i].y == y && s->out.lit[i].z == z)
                    return 0;
            s->out.lit[s->out.n_lit++] = (SparkCell){x, y, z};
        }
        return 0;
    }
    if (shape_power_rail(b))
        return power_rails(w, x, y, z);
    if (shape_piston(b))
        return piston(s, w, x, y, z, b, spark_at(w, x, y, z));
    return shape_door(b) ? door(s, w, x, y, z, b) : 0;
}

static int does_something(Block b)
{
    return b == B_LAMP || b == B_LAMP_LIT || b == B_KEG || shape_piston(b) || shape_door(b) || shape_power_rail(b);
}

/* The things round a part, and round the block next to it: they may have a spark from it. */
static int around(Spark *s, World *w, int x, int y, int z)
{
    int changed = 0;
    for (int d = 0; d < 6; d++) {
        const int nx = x + SIX[d][0], ny = y + SIX[d][1], nz = z + SIX[d][2];
        const Block b = world_get(w, nx, ny, nz);
        if (does_something(b))
            changed += does(s, w, nx, ny, nz);
        if (conducts(b))
            for (int e = 0; e < 6; e++)
                if (does_something(world_get(w, nx + SIX[e][0], ny + SIX[e][1], nz + SIX[e][2])))
                    changed += does(s, w, nx + SIX[e][0], ny + SIX[e][1], nz + SIX[e][2]);
    }
    return changed;
}

/* Buttons and plates: down while somebody is on it, or for BUTTON_MS. */
static int hold(Spark *s, const World *w, int x, int y, int z)
{
    const int most = (int)(sizeof s->held / sizeof *s->held);
    int i = 0;
    (void)w;
    while (i < s->n_held && !(s->held[i].at.x == x && s->held[i].at.y == y && s->held[i].at.z == z))
        i++;
    if (i == most)
        return 0;
    if (i == s->n_held)
        s->n_held++, s->held[i].at = (SparkCell){x, y, z};
    s->held[i].ms = BUTTON_MS;
    return 1;
}

static int let_go(Spark *s, World *w)
{
    int changed = 0;
    for (int i = 0; i < s->n_held;) {
        s->held[i].ms -= SPARK_STEP_MS;
        if (s->held[i].ms > 0) {
            i++;
            continue;
        }
        const SparkCell c = s->held[i].at;
        const Block b = world_get(w, c.x, c.y, c.z);
        if (b == S_PLATE + 1 || (shape_button(b) && switch_on(b))) {
            world_edit(w, c.x, c.y, c.z, (Block)(b == S_PLATE + 1 ? S_PLATE : b - 4));
            spark_poke(s, c.x, c.y, c.z);
            changed++;
        }
        s->held[i] = s->held[--s->n_held];
    }
    return changed;
}

static int step(Spark *s, World *w, const SparkCell *feet, int n_feet, int px, int pz)
{
    int changed = 0;
    for (int i = 0; i < n_feet; i++) {
        const Block b = world_get(w, feet[i].x, feet[i].y, feet[i].z);
        if (!shape_plate(b) || !hold(s, w, feet[i].x, feet[i].y, feet[i].z))
            continue;
        if (b == S_PLATE)
            world_edit(w, feet[i].x, feet[i].y, feet[i].z, S_PLATE + 1), spark_poke(s, feet[i].x, feet[i].y, feet[i].z), changed++;
    }
    changed += let_go(s, w);
    if (!s->dirty)
        return changed;
    collect(w, px, pz);
    /* torches and repeaters answer what the last step left */
    static Block be[SPARK_PARTS];
    for (int i = 0; i < parts; i++) {
        const Part *p = &part[i];
        be[i] = p->b;
        if (switch_on(p->b) && !shape_lever(p->b)) {     /* (down in a world just loaded: it comes up) */
            int k = 0;
            while (k < s->n_held && !(s->held[k].at.x == p->x && s->held[k].at.y == p->y && s->held[k].at.z == p->z))
                k++;
            if (k == s->n_held)
                hold(s, w, p->x, p->y, p->z);
        } else if (shape_spark_torch(p->b)) {
            const int d = fixed_to(p->b), nx = p->x + SIX[d][0], ny = p->y + SIX[d][1], nz = p->z + SIX[d][2];
            const Block on = world_get(w, nx, ny, nz);
            be[i] = (Block)(S_SPARK_TORCH + (p->b - S_SPARK_TORCH) % 5 + (on == B_SPARK_BLOCK || (conducts(on) && held(w, nx, ny, nz, 0)) ? 5 : 0));
        } else if (shape_repeater(p->b)) {
            const int way = (p->b - S_REPEATER) & 3;
            be[i] = (Block)(S_REPEATER + way + (over_side(w, p->x, p->y, p->z, side_across(way)) ? 4 : 0));
        }
    }
    int moved = 0;
    for (int i = 0; i < parts; i++)
        if (be[i] != part[i].b)
            world_edit(w, part[i].x, part[i].y, part[i].z, part[i].b = be[i]), moved++;
    moved += wires(w);
    s->dirty = moved > 0;
    /* what you touched, then everything the wiring reaches (a piston changes the parts, and that
     * makes it dirty again: the next step sees it) */
    SparkCell poke[16];
    const int pokes = s->pokes, n = parts;
    memcpy(poke, s->poke, sizeof poke);
    s->pokes = 0;
    for (int i = 0; i < pokes; i++) {
        if (does_something(world_get(w, poke[i].x, poke[i].y, poke[i].z)))
            moved += does(s, w, poke[i].x, poke[i].y, poke[i].z);
        moved += around(s, w, poke[i].x, poke[i].y, poke[i].z);
    }
    for (int i = 0; i < n; i++)
        moved += around(s, w, part[i].x, part[i].y, part[i].z) + (shape_piston(part[i].b) && world_get(w, part[i].x, part[i].y, part[i].z) == part[i].b
                                                                      ? does(s, w, part[i].x, part[i].y, part[i].z) : 0);
    s->dirty |= moved > 0;
    return changed + moved;
}

int spark_update(Spark *s, World *w, const SparkCell *feet, int n_feet, int px, int pz, int dt_ms)
{
    s->out.n_lit = s->out.n_moved = s->out.n_broke = s->out.n_push = 0;
    s->ms += dt_ms;
    if (s->ms < SPARK_STEP_MS)
        return 0;
    s->ms = s->ms - SPARK_STEP_MS < SPARK_STEP_MS ? s->ms - SPARK_STEP_MS : 0;       /* (a slow frame: one step) */
    return step(s, w, feet, n_feet, px, pz);
}
