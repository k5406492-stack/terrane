/* ---- the strongholds (2.7), part of worldgen.c: three in a world, deep under it ----
 *
 * Five by five cells of ten blocks each way, walls between them at local 0, doors in the walls'
 * middles. Most are passages; the rest halls: books, stores, cells, a fountain, and one with the
 * gate to the World's End, over lava. They lie in the Deeps, so an older world has them too. */
#define HOLDS 3
#define HOLD_R 25
#define HOLD_Y (-34)                    /* its floor's top is under this */
#define HOLD_HIGH 5
enum { HALL_WAY, HALL_BOOKS, HALL_STORE, HALL_CELLS, HALL_WATER, HALL_GATE };

typedef struct { uint32_t seed; int known, x[HOLDS], z[HOLDS]; } Holds;

static const Holds *holds(uint32_t seed)
{
    static Holds h;
    if (!h.known || h.seed != seed) {
        h.known = 1, h.seed = seed;
        const uint32_t q = hash3(seed + 800, 1, 2, 3);
        for (int i = 0; i < HOLDS; i++) {
            const uint32_t p = hash3(seed + 801, i, 0, 0);
            const int a = (int)(q % ANGLE_STEPS) + i * ANGLE_STEPS / HOLDS + (int)(p % (ANGLE_STEPS / 12)), far = 360 + (int)(p >> 12) % 220;
            for (int t = 0; t < 8; t++) {                    /* (not into a buried city) */
                const int at = a + t * (ANGLE_STEPS / 60);
                int near = 0, X, Z;
                h.x[i] = (int)(((int64_t)fsin(at & ANGLE_MASK) * far) >> 16), h.z[i] = (int)(((int64_t)fcos(at & ANGLE_MASK) * far) >> 16);
                for (int k = 0; k < 4; k++)
                    near |= city_at(seed, (h.x[i] + (k & 1 ? 60 : -60)) >> CITY_LOG, (h.z[i] + (k & 2 ? 60 : -60)) >> CITY_LOG, &X, &Z) &&
                            abs(X - h.x[i]) < CITY_R + HOLD_R + 4 && abs(Z - h.z[i]) < CITY_R + HOLD_R + 4;
                if (!near)
                    break;
            }
        }
    }
    return &h;
}

static uint32_t hold_cell(uint32_t seed, int n, int i, int k) { return hash3(seed + 802 + (uint32_t)n, i, 0, k); }

static void hold_gate_cell(uint32_t seed, int n, int *i, int *k)
{
    const uint32_t q = hash3(seed + 810, n, 0, 0);
    *i = (int)(q % 5), *k = (int)(q / 5 % 5);
}

static int hold_hall(uint32_t seed, int n, int i, int k)
{
    int gi, gk;
    hold_gate_cell(seed, n, &gi, &gk);
    if (i == gi && k == gk)
        return HALL_GATE;
    const uint32_t q = hold_cell(seed, n, i, k) >> 8 & 15;
    return q < 9 ? HALL_WAY : q < 11 ? HALL_BOOKS : q < 13 ? HALL_STORE : q < 14 ? HALL_WATER : HALL_CELLS;
}

/* is there a way from cell (i, k) through its low-x wall (way 0) or its low-z one (1)? */
static int hold_door(uint32_t seed, int n, int i, int k, int way)
{
    if (i < 0 || k < 0 || i > 4 || k > 4 || !(way ? k : i))
        return 0;
    const uint32_t q = hold_cell(seed, n, i, k);
    const int tree = !k ? 0 : !i ? 1 : (int)(q & 1);         /* so that every cell can be reached */
    return tree == way || (q >> 1 & 3) == 0;
}

int worldgen_stronghold(uint32_t seed, int n, int *x, int *wy, int *z)
{
    if (n < 0 || n >= HOLDS)
        return 0;
    int i, k;
    const Holds *const h = holds(seed);
    hold_gate_cell(seed, n, &i, &k);
    *x = h->x[n] - HOLD_R + 10 * i + 5, *z = h->z[n] - HOLD_R + 10 * k + 5, *wy = HOLD_Y;       /* over its gate's middle */
    return 1;
}

static int hold_at(uint32_t seed, int x, int z)              /* which one stands at (x, z), or -1 */
{
    const Holds *const h = holds(seed);
    for (int n = 0; n < HOLDS; n++)
        if (abs(x - h->x[n]) <= HOLD_R && abs(z - h->z[n]) <= HOLD_R)
            return n;
    return -1;
}

static uint8_t hold_brick(uint32_t seed, int x, int y, int z)
{
    const uint32_t q = hash3(seed + 811, x, y, z) % 10;
    return q < 6 ? B_STONE_BRICKS : q < 8 ? B_MOSSY_BRICKS : B_COBBLE;
}

/* the gate's hall: (dx, dz) from its middle */
static void hold_gate(uint8_t *c, uint32_t seed, int x, int z, int dx, int dz)
{
    const int a = abs(dx), b = abs(dz), in = a < 2 && b < 2, ring = !in && a <= 2 && b <= 2 && a + b < 4;
    if (in)
        c[HOLD_Y - 1] = B_LAVA, c[HOLD_Y - 2] = B_STONE_BRICKS;
    else if (a <= 2 && b <= 2)
        c[HOLD_Y] = hold_brick(seed, x, HOLD_Y, z);
    if (ring)
        c[HOLD_Y + 1] = raw_of((Block)(S_FRAME + (hash3(seed + 812, x, 0, z) % 10 == 0)));
    if (dz == -3 && a <= 1)
        c[HOLD_Y] = B_STONE_BRICKS;
    if (dz == -4 && a <= 1)
        c[HOLD_Y] = raw_of((Block)(S_STAIRS + 4 * MAT_COBBLE + SIDE_S));
    if (a == 4 && b == 4)
        for (int y = 0; y < HOLD_HIGH; y++)
            c[HOLD_Y + y] = y == 3 ? B_LANTERN : B_STONE_BRICKS;
}

/* a cell's bars, broken open? */
static int y_open(uint32_t cell, int p, int q) { return cell >> (22 + (p > 5) + 2 * (q > 5)) & 1; }

static void stronghold(Gen *g)
{
    const Holds *const h = holds(g->seed);
    const uint32_t seed = g->seed;
    for (int n = 0; n < HOLDS; n++) {
        if (h->x[n] + HOLD_R < g->x0 || h->x[n] - HOLD_R >= g->x0 + CHUNK || h->z[n] + HOLD_R < g->z0 || h->z[n] - HOLD_R >= g->z0 + CHUNK)
            continue;
        for (int lx = 0; lx < CHUNK; lx++)
            for (int lz = 0; lz < CHUNK; lz++) {
                const int x = g->x0 + lx, z = g->z0 + lz, u = x - h->x[n] + HOLD_R, v = z - h->z[n] + HOLD_R;
                if (u < 0 || v < 0 || u > 2 * HOLD_R || v > 2 * HOLD_R)
                    continue;
                uint8_t *const c = g->w->blocks + WIDX(x, 0, z) + DEEP_UP;
                const int i = u / 10, k = v / 10, p = u % 10, q = v % 10;
                for (int y = -1; y <= HOLD_HIGH; y++)
                    c[HOLD_Y + y] = hold_brick(seed, x, y, z);
                if (!p || !q) {                              /* a wall, and the way through it */
                    const int way = p ? 1 : 0, at = p ? p : q;
                    if ((p || q) && at >= 4 && at <= 6 && hold_door(seed, n, i, k, way))
                        for (int y = 0; y < 3; y++)
                            c[HOLD_Y + y] = B_AIR;
                    continue;
                }
                const int hall = hold_hall(seed, n, i, k), a = abs(p - 5), b = abs(q - 5);
                const uint32_t r = hash3(seed + 813, x, 0, z), cell = hold_cell(seed, n, i, k);
                if (hall == HALL_WAY) {                      /* passages from its middle to its doors */
                    const int open = (a <= 1 && b <= 1) || (b <= 1 && p < 5 && hold_door(seed, n, i, k, 0)) || (b <= 1 && p > 5 && hold_door(seed, n, i + 1, k, 0)) ||
                                     (a <= 1 && q < 5 && hold_door(seed, n, i, k, 1)) || (a <= 1 && q > 5 && hold_door(seed, n, i, k + 1, 1));
                    if (open)
                        for (int y = 0; y < 4; y++)
                            c[HOLD_Y + y] = B_AIR;
                    if (open && !a && !b && cell >> 20 & 1)
                        c[HOLD_Y + 3] = B_LANTERN;
                    continue;
                }
                for (int y = 0; y < HOLD_HIGH; y++)
                    c[HOLD_Y + y] = B_AIR;
                if (hall == HALL_GATE) {
                    hold_gate(c, seed, x, z, p - 5, q - 5);
                } else if (hall == HALL_BOOKS) {             /* rows of shelves, a way down the middle and across */
                    if (a >= 2 && (q == 1 || q == 3 || q == 7 || q == 9))
                        for (int y = 0; y < 3 + (q % 2 && r % 5 > 1); y++)
                            c[HOLD_Y + y] = r % 9 == 0 && y > 1 ? B_AIR : B_BOOKSHELF;
                    if (!a && !b)
                        c[HOLD_Y + 4] = B_LANTERN;
                    if ((p == 9 && q == 5 && !hold_door(seed, n, i + 1, k, 0)) || (p == 2 && q == 2))
                        c[HOLD_Y] = B_CHEST;
                    if (a > 2 && r % 7 == 0 && c[HOLD_Y + 4] == B_AIR)
                        c[HOLD_Y + 4] = raw_of(S_WEB);
                } else if (hall == HALL_STORE) {
                    if (a == 2 && b == 2)
                        for (int y = 0; y < HOLD_HIGH; y++)
                            c[HOLD_Y + y] = B_STONE_BRICKS;
                    if ((p == 1 && q == 1) || (p == 9 && q == 9 && cell >> 21 & 1))
                        c[HOLD_Y] = B_CHEST;
                    if ((p == 9 || q == 9) && a > 1 && b > 1 && r % 3 == 0 && c[HOLD_Y] == B_AIR)
                        c[HOLD_Y] = r & 64 ? B_PLANKS : B_HAY;
                    if (!a && !b)
                        c[HOLD_Y + 4] = B_LANTERN;
                } else if (hall == HALL_CELLS) {             /* four cells round a crossing, behind bars */
                    if (a == 2 && b >= 2)
                        for (int y = 0; y < HOLD_HIGH; y++)
                            c[HOLD_Y + y] = b == 3 ? raw_of(S_FENCE) : B_STONE_BRICKS;
                    if (a == 2 && b == 3 && y_open(cell, p, q))
                        c[HOLD_Y] = c[HOLD_Y + 1] = B_AIR;
                    if (b == 2 && a > 2)
                        for (int y = 0; y < HOLD_HIGH; y++)
                            c[HOLD_Y + y] = B_STONE_BRICKS;
                    if (a == 4 && b == 4 && r % 3 == 0)
                        c[HOLD_Y] = B_BONE;
                    if (!a && !b)
                        c[HOLD_Y + 4] = B_LANTERN;
                } else {                                     /* a fountain */
                    if (a <= 2 && b <= 2)
                        c[HOLD_Y] = a == 2 || b == 2 ? B_STONE_BRICKS : B_WATER;
                    if (!a && !b)
                        c[HOLD_Y] = c[HOLD_Y + 1] = c[HOLD_Y + 2] = B_STONE_BRICKS, c[HOLD_Y + 3] = B_LANTERN;
                }
            }
    }
}
