/* The trial chambers (3.1, in worlds of LAND_TRIALS on); worldgen.c includes this after hold_gen.h.
 *
 * One in each square of TRIALS_CELL blocks, deep down and never through a buried city or a stronghold. Told from the
 * middle of its atrium and turned by quarters: the atrium, two floors high, three great rooms to its east, north and
 * west, one to three smaller ones in the corners between, and to the south the way in, which breaks out into the
 * caves. In the middle of each room stands a trial's cage; what happens there is trials.c's. */
#define TRIALS_LOG 9
#define TRIALS_R 29                     /* its rooms; the way in goes on to TRIALS_OUT */
#define TRIALS_OUT 47
#define TRIALS_HIGH 11
#define ROOMS_MAIN 3
enum { ROOM_PILLARS, ROOM_SLANTED, ROOM_SPIKES, ROOM_WATER, ROOM_SLABS, ROOM_KINDS };
static const int8_t TRIAL_ROOM[TRIAL_ROOMS][2] = {{20, 0}, {0, -20}, {-20, 0}, {20, -20}, {-20, -20}, {20, 20}, {-20, 20}};

static int trials_cell(uint32_t seed, int i, int k, Chambers *o)
{
    static struct { uint32_t seed; int i, k, known, has; Chambers t; } last[4];
    static int next;
    for (int n = 0; n < 4; n++)
        if (last[n].known && last[n].seed == seed && last[n].i == i && last[n].k == k) {
            *o = last[n].t;
            return last[n].has;
        }
    next = (next + 1) & 3;
    last[next].known = 1, last[next].seed = seed, last[next].i = i, last[next].k = k, last[next].has = 0;
    Chambers *const t = &last[next].t;
    for (int n = 0; n < 8 && !last[next].has; n++) {
        const uint32_t q = hash3(seed + 830, i, n, k);
        t->x = i * (1 << TRIALS_LOG) + 64 + (int)(q % 384), t->z = k * (1 << TRIALS_LOG) + 64 + (int)((q >> 9) % 384);
        t->y = DEEP_UP - 35 + (int)((q >> 18) % 16), t->turn = (int)(q >> 22) & 3;
        int near = 0, X, Z;
        for (int c = 0; c < 4; c++)
            near |= city_at(seed, (t->x + (c & 1 ? 90 : -90)) >> CITY_LOG, (t->z + (c & 2 ? 90 : -90)) >> CITY_LOG, &X, &Z) &&
                    abs(X - t->x) < CITY_R + TRIALS_OUT + 4 && abs(Z - t->z) < CITY_R + TRIALS_OUT + 4;
        for (int c = 0; c < HOLDS; c++)
            near |= abs(holds(seed)->x[c] - t->x) < HOLD_R + TRIALS_OUT + 4 && abs(holds(seed)->z[c] - t->z) < HOLD_R + TRIALS_OUT + 4;
        last[next].has = !near && abs(t->x) < WORLD_LIMIT - 64 && abs(t->z) < WORLD_LIMIT - 64;
        t->rooms = 7;
        for (int c = 0; c < 4; c++)
            t->rooms |= (hash3(seed + 831, t->x, c, t->z) % 5 < 2) << (ROOMS_MAIN + c);
        if (t->rooms == 7)
            t->rooms |= 1 << (ROOMS_MAIN + (q >> 24 & 3));
        if (t->rooms == 127)
            t->rooms &= ~(1 << (ROOMS_MAIN + (q >> 24 & 3)));
    }
    *o = *t;
    return last[next].has;
}

int worldgen_trials(uint32_t seed, int x, int z, int reach, Chambers *o)
{
    if (land_kind < LAND_TRIALS)
        return 0;
    for (int i = (x - reach) >> TRIALS_LOG; i <= (x + reach) >> TRIALS_LOG; i++)
        for (int k = (z - reach) >> TRIALS_LOG; k <= (z + reach) >> TRIALS_LOG; k++)
            if (trials_cell(seed, i, k, o) && abs(o->x - x) <= reach && abs(o->z - z) <= reach)
                return 1;
    return 0;
}

/* its own (u, v) to the world's, and back */
static void trials_out(const Chambers *t, int u, int v, int *x, int *z)
{
    *x = t->x + (t->turn == 0 ? u : t->turn == 1 ? -v : t->turn == 2 ? -u : v);
    *z = t->z + (t->turn == 0 ? v : t->turn == 1 ? u : t->turn == 2 ? -v : -u);
}
static void trials_in(const Chambers *t, int x, int z, int *u, int *v)
{
    const int a = x - t->x, b = z - t->z;
    *u = t->turn == 0 ? a : t->turn == 1 ? b : t->turn == 2 ? -a : -b;
    *v = t->turn == 0 ? b : t->turn == 1 ? -a : t->turn == 2 ? -b : a;
}

static int trial_style(uint32_t seed, const Chambers *t, int room) { return (int)((hash3(seed + 832, t->x, 0, t->z) + (uint32_t)room) % ROOM_KINDS); }

/* over the floor of that room's middle its cage stands so high */
static int trial_lift(int style) { return style == ROOM_SLANTED ? 2 : style == ROOM_SLABS ? 2 : style == ROOM_SPIKES ? 0 : 1; }

int worldgen_trial_cage(uint32_t seed, const Chambers *t, int i, int *x, int *y, int *z)
{
    if (i >= TRIAL_ROOMS)
        return -1;
    if (!(t->rooms >> i & 1))
        return 0;
    trials_out(t, TRIAL_ROOM[i][0], TRIAL_ROOM[i][1], x, z), *y = t->y + trial_lift(trial_style(seed, t, i));
    return 1;
}

int worldgen_trial_kind(uint32_t seed, const Chambers *t, int i)
{
    return i == 1 ? TRIAL_WIND : (int)((hash3(seed + 833, t->x, 0, t->z) + (uint32_t)i * 5) % TRIAL_WIND);
}

/* the vaults: on the atrium's floor, on its gallery, and one in each corner room */
static const int8_t VAULT_AT[][3] = {{-5, 0, 5}, {5, 0, 5}, {0, 5, -8}, {25, 0, -25}, {-25, 0, -25}, {25, 0, 25}, {-25, 0, 25}};
int worldgen_trial_vault(const Chambers *t, int i, int *x, int *y, int *z)
{
    if (i >= (int)(sizeof VAULT_AT / sizeof *VAULT_AT))
        return -1;
    if (i >= 3 && !(t->rooms >> (ROOMS_MAIN + i - 3) & 1))
        return 0;
    trials_out(t, VAULT_AT[i][0], VAULT_AT[i][2], x, z), *y = t->y + VAULT_AT[i][1];
    return 1;
}

typedef struct { Gen *g; const Chambers *t; int x, z; uint8_t *c; } TrialCol;

static void tput(const TrialCol *o, int y, Block b)
{
    y += o->t->y;
    if ((unsigned)(y - 1) >= WORLD_H - 1)
        return;
    const int late_one = raw_block(raw_of(b)) != b;
    o->c[y] = late_one ? B_AIR : raw_of(b);
    if (late_one)
        worldgen_late(o->x, y, o->z, b);
}

/* a wall's block: bricks in courses, bands of raw tuff, here and there a dark tile */
static Block trial_wall(const Gen *g, int x, int y, int z)
{
    const uint32_t q = hash3(g->seed + 834, x, y, z) % 24;
    return y % 5 == 4 ? B_TUFF : y % 5 == 0 && q < 8 ? B_SLATE_TILES : q < 3 ? B_TUFF : B_TUFF_BRICKS;
}

static int trial_side(const Chambers *t, int side)
{
    static const uint8_t NEXT[4] = {SIDE_N, SIDE_S, SIDE_E, SIDE_W};
    for (int k = 0; k < t->turn; k++)
        side = NEXT[side];
    return side;
}

/* a hollow of so many blocks high with its floor at y = lo and its roof over it */
static void trial_open(const TrialCol *o, int high, int edge)
{
    const uint32_t q = hash3(o->g->seed + 835, o->x, 0, o->z) % 16;
    tput(o, -2, B_TUFF), tput(o, -1, edge ? B_SLATE_TILES : q < 2 ? B_TUFF : B_TUFF_BRICKS);
    for (int y = 0; y < high; y++)
        tput(o, y, B_AIR);
    tput(o, high, B_TUFF_BRICKS);
}
static void trial_solid(const TrialCol *o, int lo, int hi)
{
    for (int y = lo; y <= hi; y++)
        tput(o, y, trial_wall(o->g, o->x, y + o->t->y, o->z));
}

/* one of the rooms at (p, q) from its middle, `half` to its walls' inside; 1: that was it */
static void trial_room(const TrialCol *o, int room, int p, int q, int half)
{
    Gen *const g = o->g;
    const int a = abs(p), b = abs(q), m = a > b ? a : b, high = 7, style = trial_style(g->seed, o->t, room);
    const uint32_t h = hash3(g->seed + 836, o->x, 1, o->z);
    if (m > half) {
        trial_solid(o, -5, high);
        return;
    }
    for (int y = -5; y < -2; y++)
        tput(o, y, B_TUFF);
    trial_open(o, high, m == half);
    int floor = 0;
    if (style == ROOM_PILLARS) {
        if (a == 4 && b == 4)
            for (int y = 0; y < high; y++)
                tput(o, y, y == 3 ? B_LANTERN : B_SLATE_BRICKS);
        else if (m <= 1)
            tput(o, 0, m ? slab_of(MAT_STONE_BRICKS, 0) : B_TUFF_BRICKS);
    } else if (style == ROOM_SLANTED) {                  /* up to its middle, by half a block at a step */
        const int up = clampi(half - 1 - m, 0, 4);
        for (int y = 0; y < up / 2; y++)
            tput(o, y, y == up / 2 - 1 && up % 2 == 0 ? B_SLATE_TILES : B_TUFF_BRICKS);
        if (up & 1)
            tput(o, up / 2, slab_of(MAT_STONE_BRICKS, 0));
        floor = (up + 1) / 2;
        if (m <= 1)
            for (int y = 0; y < 2; y++)
                tput(o, y, B_TUFF_BRICKS), floor = 2;
    } else if (style == ROOM_SPIKES) {
        if (m <= half - 2 && a > 1 && b > 1) {
            for (int y = -4; y < 0; y++)
                tput(o, y, B_AIR);
            tput(o, -5, B_DRIPSTONE);
            if (h % 3)
                tput(o, -4, S_DRIP);
            if (h % 3 == 2)
                tput(o, -3, B_AIR);
        }
    } else if (style == ROOM_WATER) {
        if (m < half && a > 1 && b > 1 && ((p + 22) / 3 + (q + 22) / 3) % 2)
            tput(o, -2, B_WATER), tput(o, -1, B_WATER), tput(o, -3, B_CLAY);
        else if (m <= 1)
            tput(o, 0, m ? slab_of(MAT_STONE_BRICKS, 0) : B_TUFF_BRICKS);
    } else {                                            /* blocks and slabs at all heights, three by three */
        const uint32_t k = hash3(g->seed + 837, (p + 22) / 3 + room * 16, 0, (q + 22) / 3) % 6;
        if (m <= 1) {
            tput(o, 0, B_TUFF_BRICKS), tput(o, 1, m ? slab_of(MAT_STONE_BRICKS, 0) : B_TUFF_BRICKS);
        } else if (m < half && m > 2 && b > 1 && (a < 4 || b < 4)) {
            for (int y = 0; y < (int)k / 2; y++)
                tput(o, y, y == (int)k / 2 - 1 ? B_SLATE_TILES : B_TUFF_BRICKS);
            if (k & 1)
                tput(o, (int)k / 2, slab_of(MAT_STONE_BRICKS, 0));
            floor = ((int)k + 1) / 2;
        }
    }
    if (!p && !q)
        tput(o, trial_lift(style), S_TRIAL);
    if ((a == 3 && b == 3) || (a == half && b == 3 && half > 6))
        tput(o, high, B_LANTERN);
    if (a == half && b == half) {                       /* its corners: a pot or two, a light, a chest with some */
        if (h % 4 < 2)
            tput(o, floor, (Block)(S_VASE + (h >> 4 & 3)));
        else if (h % 4 == 2 && room >= ROOMS_MAIN)
            tput(o, floor, B_LANTERN);
        else if (h % 8 == 3)
            tput(o, floor, B_CHEST);
    }
}

static void trials_atrium(const TrialCol *o, int u, int v)
{
    const int a = abs(u), b = abs(v), m = a > b ? a : b;
    if (m == 9) {
        trial_solid(o, -2, TRIALS_HIGH);
        return;
    }
    trial_open(o, TRIALS_HIGH - 1, m == 8 || m == 3);
    if (m >= 6) {                                       /* the gallery, its rail and its ladders */
        const int ladder = (u == 8 && v == 7) || (u == -8 && v == -7);
        tput(o, 4, ladder ? B_AIR : m == 6 ? B_SLATE_TILES : B_TUFF_BRICKS);
        if (m == 6 && (a < 5 || b < 5))
            tput(o, 5, S_FENCE);
        if (a == 6 && b == 6)
            for (int y = 0; y < TRIALS_HIGH - 1; y++)
                tput(o, y, y == 2 || y == 7 ? B_LANTERN : y == 4 ? B_SLATE_TILES : B_TUFF_BRICKS);
        for (int y = 0; ladder && y < 5; y++)
            tput(o, y, (Block)(S_LADDER + trial_side(o->t, u > 0 ? SIDE_E : SIDE_W)));
        if (a == 8 && b == 8 && hash3(o->g->seed + 838, o->x, 0, o->z) % 3)
            tput(o, 5, (Block)(S_VASE + (u > 0)));
        if (u == -8 && v == 8)
            tput(o, 5, B_CHEST);
    } else if (m == 0) {                                /* a column of light in the middle */
        for (int y = 0; y < TRIALS_HIGH - 1; y++)
            tput(o, y, y == 1 || y == 5 || y == 8 ? B_LANTERN : B_SLATE_BRICKS);
    } else if (m == 1) {
        tput(o, 0, slab_of(MAT_STONE_BRICKS, 0)), tput(o, TRIALS_HIGH - 2, slab_of(MAT_STONE_BRICKS, 1));
    }
}

/* (u, v) in a passage three wide from one wall to the next: along u or v */
static int trial_passage(const Chambers *t, int u, int v, int *along, int *aside)
{
    for (int i = 0; i < TRIAL_ROOMS; i++) {
        if (!(t->rooms >> i & 1))
            continue;
        const int ru = TRIAL_ROOM[i][0], rv = TRIAL_ROOM[i][1];
        if (i < ROOMS_MAIN) {                           /* from the atrium */
            const int l = ru ? (ru > 0 ? u : -u) : -v, s = ru ? v : u;
            if (l >= 9 && l <= 12 && abs(s) <= 2) {
                *along = l, *aside = s;
                return 1;
            }
        } else if (i < ROOMS_MAIN + 2) {                /* from the north room */
            const int l = ru > 0 ? u : -u, s = v - rv;
            if (l >= 8 && l <= 13 && abs(s) <= 2) {
                *along = l + 20, *aside = s;
                return 1;
            }
        } else if (v >= 8 && v <= 13 && abs(u - ru) <= 2) {      /* from the east or the west one */
            *along = v + 20, *aside = u - ru;
            return 1;
        }
    }
    return 0;
}

static void trials_build(const Build *b)
{
    Gen *const g = b->g;
    Chambers t;
    if (!b->base || !worldgen_trials(g->seed, g->x0 + CHUNK / 2, g->z0 + CHUNK / 2, TRIALS_OUT + CHUNK / 2, &t))
        return;
    for (int x = g->x0; x < g->x0 + CHUNK; x++)
        for (int z = g->z0; z < g->z0 + CHUNK; z++) {
            int u, v, along, aside;
            trials_in(&t, x, z, &u, &v);
            const TrialCol o = {g, &t, x, z, g->w->blocks + WIDX(x, 0, z)};
            const int a = abs(u), c = abs(v), m = a > c ? a : c;
            if (m <= 9)
                trials_atrium(&o, u, v);
            for (int i = 0; i < TRIAL_ROOMS; i++) {
                const int p = u - TRIAL_ROOM[i][0], q = v - TRIAL_ROOM[i][1], half = i < ROOMS_MAIN ? 7 : 6;
                if (t.rooms >> i & 1 && abs(p) <= half + 1 && abs(q) <= half + 1)
                    trial_room(&o, i, TRIAL_ROOM[i][0] < 0 ? -p : p, q, half);
            }
            if (trial_passage(&t, u, v, &along, &aside)) {
                if (abs(aside) == 2) {
                    if ((along == 10 || along == 11 || (along >= 29 && along <= 32)))
                        trial_solid(&o, -2, 4);
                    /* a plate by the wall, and what it lets go at you */
                    if (along == 10 && aside == 2) {
                        const int over = u == 10 ? SIDE_N : u == -10 ? SIDE_N : SIDE_W;
                        tput(&o, 0, (Block)(S_DISPENSER + trial_side(&t, over)));
                    }
                } else {
                    trial_open(&o, 3, 0);
                    tput(&o, 4, B_TUFF_BRICKS);
                    if (along == 10 && aside == 1)
                        tput(&o, 0, S_PLATE);
                }
            }
            /* the way in */
            if (v >= 9 && v <= TRIALS_R && a <= 3) {
                if (a == 3) {
                    trial_solid(&o, -2, 5);
                } else {
                    trial_open(&o, v == 9 ? 3 : 5, a == 2);
                    if (v == 9)
                        tput(&o, 4, B_TUFF_BRICKS), tput(&o, 5, B_TUFF_BRICKS), tput(&o, 3, B_TUFF_BRICKS);
                    if (a == 2 && v % 6 == 3 && v > 9)
                        for (int y = 0; y < 5; y++)
                            tput(&o, y, y == 3 ? B_LANTERN : B_SLATE_BRICKS);
                    if (u == 2 && v == 17)
                        tput(&o, 0, B_CHEST);
                    if (u == -2 && v == 23)
                        tput(&o, 0, S_VASE);
                }
            } else if (v > TRIALS_R && v <= TRIALS_OUT) {       /* broken through the rock, to a cave if there is one */
                const int w = 1 + (int)(hash3(g->seed + 839, v >> 1, 0, t.x) % 2), off = (int)(hash3(g->seed + 840, v >> 2, 0, t.z) % 3) - 1;
                const int s = abs(u - (v > TRIALS_R + 3 ? off : 0)), high = 3 + (s < w);
                for (int y = -1; y <= high && s <= w + 1; y++) {
                    uint8_t *const at = o.c + t.y + y;
                    const int shell = s > w || y < 0 || y == high || v == TRIALS_OUT;
                    if (!shell)
                        *at = B_AIR;
                    else if (*at == B_WATER || *at == B_LAVA || (y < 0 && *at == B_AIR && v < TRIALS_R + 8))
                        *at = B_SLATE;
                }
            }
        }
    for (int i = 0, is, x, y, z; (is = worldgen_trial_vault(&t, i, &x, &y, &z)) >= 0; i++)
        if (is && in_chunk(g, x, z)) {
            const TrialCol o = {g, &t, x, z, g->w->blocks + WIDX(x, 0, z)};
            tput(&o, y - t.y - 1, B_TUFF_BRICKS), tput(&o, y - t.y, S_VAULT), tput(&o, y - t.y + 1, B_AIR);
        }
}
