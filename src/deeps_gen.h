/* The Deeps, and the caves of worlds that came with them (worldgen.c includes this).
 *
 * All of it is worked out in the surface's heights ("wy": 0 is the surface's lowest layer, -48 the
 * Deeps' lowest), so caves run through from one to the other without a seam. `base` is the wy of
 * the lowest block of what is being made: 0 on the surface, -DEEP_UP in the Deeps.
 *
 * Two wavy fields both near zero are a tunnel, as before; both the tunnels and the caverns get
 * wider and more common the deeper they lie. */
#define DEEP_LAVA (5 - DEEP_UP)         /* caves are full of lava up to here (wy) */
#define DEEP_CELLS (DEEP_UP / 4)

/* how near zero, and over what, at height wy */
static inline int tunnel_at(int wy) { return 1700 + clampi(20 - wy, 0, 68) * 10; }
static inline int cavern_at(int wy) { return wy >= 32 ? 1 << 20 : 6900 + clampi(wy + 40, 0, 72) * 66; }

/* the fields every 4 blocks over the chunk: cells of 4 x 4 x 4 */
static int deep_s[3][5][17][5];
static int deep_jmax;

static void deep_samples(Gen *g, int base)
{
    int hmax = 0;
    for (int i = 0; i < CHUNK * CHUNK; i++)
        hmax = g->h[i / CHUNK][i % CHUNK] > hmax ? g->h[i / CHUNK][i % CHUNK] : hmax;
    hmax = hmax < g->low ? hmax : g->low - 1;
    const int jmax = base ? DEEP_CELLS : hmax / 4 + 1;
    for (int f = 0; f < 3; f++) {
        const int cl = CAVE_CL[f], yl = CAVE_YL[f], cm = (1 << cl) - 1, ym = (1 << yl) - 1;
        const int cx0 = g->x0 >> cl, cz0 = g->z0 >> cl, cy0 = base >> yl, ny = ((4 * jmax) >> yl) + 2;
        int lat[3][10][3], fy[17];
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < ny; b++)
                for (int c = 0; c < 3; c++)
                    lat[a][b][c] = lattice(g->seed + 40 + (uint32_t)f, cx0 + a, cy0 + b, cz0 + c);
        for (int j = 0; j <= jmax; j++)
            fy[j] = smooth(((4 * j) & ym) << (15 - yl));
        for (int i = 0; i < 5; i++)
            for (int k = 0; k < 5; k++) {
                const int x = g->x0 + 4 * i, z = g->z0 + 4 * k;
                const int a = (x >> cl) - cx0, c = (z >> cl) - cz0;
                const int fx = smooth((x & cm) << (15 - cl)), fz = smooth((z & cm) << (15 - cl));
                int p[10];
                for (int b = 0; b < ny; b++)
                    p[b] = lerp(lerp(lat[a][b][c], lat[a + 1][b][c], fx),
                                lerp(lat[a][b][c + 1], lat[a + 1][b][c + 1], fx), fz);
                for (int j = 0; j <= jmax; j++)
                    deep_s[f][i][j][k] = lerp(p[(4 * j) >> yl], p[((4 * j) >> yl) + 1], fy[j]);
            }
    }
    deep_jmax = jmax;
}

/* The least and the most of field f at a cell's corners */
static inline void corners(int f, int i, int j, int k, int *lo, int *hi)
{
    *lo = 1 << 30, *hi = -(1 << 30);
    for (int c = 0; c < 8; c++) {
        const int v = deep_s[f][i + (c & 1)][j + (c >> 1 & 1)][k + (c >> 2)];
        *lo = v < *lo ? v : *lo, *hi = v > *hi ? v : *hi;
    }
}

/* Lakes, in some reaches of the Deeps: at their height the caves there are full of water, with
 * rock left under it and round it, so it stands (the field changes by less than 1600 from one
 * column to the next: the rim is that wide). */
typedef struct { int8_t top, floor; uint8_t what; } Lake;       /* wy; what 0: none, 1: the rim, 2: the lake */
static Lake lake_of(int n)
{
    Lake l = {0, 0, 0};
    if (n > 4000)
        l.top = 18 - DEEP_UP, l.floor = DEEP_LAVA + 1, l.what = n > 5600 ? 2 : 1;
    else if (n < -4600)
        l.top = 35 - DEEP_UP, l.floor = 27 - DEEP_UP, l.what = n < -6200 ? 2 : 1;
    return l;
}

/* Open the caves in what is made: into blocks[wy - base]. */
static void deep_carve(Gen *g, int base)
{
    const int deep = base != 0;
    static int lake_n[CHUNK][CHUNK];
    if (deep)
        noise2_chunk(g->seed + 46, g->x0, g->z0, 5, lake_n);
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < deep_jmax; j++) {
                const int wy0 = base + 4 * j, t = tunnel_at(wy0), cav = cavern_at(wy0);
                int lo, hi, tunnel = 0;
                corners(2, i, j, k, &lo, &hi);
                int most = hi;
                corners(0, i, j, k, &lo, &hi);
                const int cavern = most + (hi > 0 ? hi / 3 : 0) + 3 > cav;      /* (its walls are rough with the first field) */
                if (lo < t && hi > -t) {
                    corners(1, i, j, k, &lo, &hi);
                    tunnel = lo < t && hi > -t;
                }
                if (!tunnel && !cavern)
                    continue;
                for (int wx = 0; wx < 4; wx++)
                    for (int wz = 0; wz < 4; wz++) {
                        const int lx = 4 * i + wx, lz = 4 * k + wz, h = g->h[lx][lz];
                        int ytop = h - g->roof[lx][lz];
                        if (h <= SEA_LEVEL + 1 && h - 4 < ytop)
                            ytop = h - 4;
                        if (wy0 > ytop)
                            continue;
                        const Lake lake = deep ? lake_of(lake_n[lx][lz]) : (Lake){0, 0, 0};
                        int a[3], b[3];
                        for (int f = 0; f < 3; f++) {
                            const int (*const s)[17][5] = (const int (*)[17][5])deep_s[f];
                            a[f] = blend4(s[i][j][k], s[i + 1][j][k], s[i][j][k + 1], s[i + 1][j][k + 1], wx, wz) * 4;
                            b[f] = (blend4(s[i][j + 1][k], s[i + 1][j + 1][k], s[i][j + 1][k + 1], s[i + 1][j + 1][k + 1], wx, wz) * 4 - a[f]) / 4;
                        }
                        uint8_t *const col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
                        const int t64 = 64 * t, c64 = cavern ? 64 * cav : 1 << 30;
                        for (int q = 0; q < 4 && wy0 + q <= ytop; q++) {
                            const int v0 = a[0] + b[0] * q, v1 = a[1] + b[1] * q, wy = wy0 + q;
                            if (!(v0 > -t64 && v0 < t64 && v1 > -t64 && v1 < t64) && a[2] + b[2] * q + v0 / 3 <= c64)
                                continue;
                            if (wy == -DEEP_UP)
                                continue;           /* (nothing below) */
                            if (lake.what && wy <= lake.top && wy >= lake.floor - 2) {
                                if (lake.what == 2 && wy >= lake.floor && wy < lake.top)
                                    col[wy - base] = B_WATER;
                                continue;
                            }
                            col[wy - base] = deep && wy <= DEEP_LAVA ? B_LAVA : B_AIR;
                        }
                    }
            }
}
