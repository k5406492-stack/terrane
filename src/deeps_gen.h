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

/* The least and the most of field f at the four corners of each level of a stack of cells: a cell's are
 * its two levels' together */
typedef struct { int lo, hi; } Span;
static void levels(int f, int i, int k, int n, Span *out)
{
    const int (*const a)[5] = (const int (*)[5])deep_s[f][i], (*const b)[5] = (const int (*)[5])deep_s[f][i + 1];
    for (int j = 0; j < n; j++) {
        const int p = a[j][k], q = a[j][k + 1], r = b[j][k], s = b[j][k + 1];
        const int l0 = p < q ? p : q, h0 = p < q ? q : p, l1 = r < s ? r : s, h1 = r < s ? s : r;
        out[j] = (Span){l0 < l1 ? l0 : l1, h0 > h1 ? h0 : h1};
    }
}
static inline int least_of(const Span *s) { return s[0].lo < s[1].lo ? s[0].lo : s[1].lo; }
static inline int most_of(const Span *s) { return s[0].hi > s[1].hi ? s[0].hi : s[1].hi; }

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
        for (int k = 0; k < 4; k++) {
            Span span[3][17];
            for (int f = 0; f < 3; f++)
                levels(f, i, k, deep_jmax + 1, span[f]);
            for (int j = 0; j < deep_jmax; j++) {
                const int wy0 = base + 4 * j, t = tunnel_at(wy0), cav = cavern_at(wy0), hi = most_of(span[0] + j);
                const int cavern = most_of(span[2] + j) + (hi > 0 ? hi / 3 : 0) + 3 > cav;      /* (its walls are rough with the first field) */
                const int tunnel = hi > -t && least_of(span[0] + j) < t && least_of(span[1] + j) < t && most_of(span[1] + j) > -t;
                if (!tunnel && !cavern)
                    continue;
                /* the fields along the cell's four lines of columns: A at its lower corners, B at its upper ones,
                 * a step of DA and DB for each column (blend4, added up) */
                const int t64 = 64 * t, c64 = cavern ? 64 * cav : 1 << 30;
                for (int wx = 0; wx < 4; wx++) {
                    int A[3], DA[3], B[3], DB[3];
                    for (int f = 0; f < 2 + cavern; f++) {
                        const int (*const s)[17][5] = (const int (*)[17][5])deep_s[f] + i;
                        A[f] = s[0][j][k] * (4 - wx) + s[1][j][k] * wx, DA[f] = s[0][j][k + 1] * (4 - wx) + s[1][j][k + 1] * wx - A[f], A[f] *= 4;
                        B[f] = s[0][j + 1][k] * (4 - wx) + s[1][j + 1][k] * wx, DB[f] = s[0][j + 1][k + 1] * (4 - wx) + s[1][j + 1][k + 1] * wx - B[f], B[f] *= 4;
                    }
                    for (int wz = 0; wz < 4; wz++) {
                        const int v0a = A[0] + DA[0] * wz, v1a = A[1] + DA[1] * wz, v2a = cavern ? A[2] + DA[2] * wz : 0;
                        const int b0 = B[0] + DB[0] * wz - v0a, b1 = B[1] + DB[1] * wz - v1a, b2 = cavern ? B[2] + DB[2] * wz - v2a : 0;
                        if (!cavern) {          /* its four blocks all to one side of the tunnel */
                            const int e0 = 4 * v0a, f0 = e0 + 3 * b0, e1 = 4 * v1a, f1 = e1 + 3 * b1;
                            if ((e0 >= t64 && f0 >= t64) || (e1 >= t64 && f1 >= t64) || (e0 <= -t64 && f0 <= -t64) || (e1 <= -t64 && f1 <= -t64))
                                continue;
                        }
                        const int lx = 4 * i + wx, lz = 4 * k + wz, h = g->h[lx][lz];
                        int ytop = h - g->roof[lx][lz];
                        if (h <= SEA_LEVEL + 1 && h - 4 < ytop)
                            ytop = h - 4;
                        if (wy0 > ytop)
                            continue;
                        const Lake lake = deep ? lake_of(lake_n[lx][lz]) : (Lake){0, 0, 0};
                        uint8_t *const col = g->w->blocks + WIDX(g->x0 + lx, 0, g->z0 + lz);
                        for (int q = 0; q < 4 && wy0 + q <= ytop; q++) {
                            const int v0 = 4 * v0a + b0 * q, v1 = 4 * v1a + b1 * q, wy = wy0 + q;
                            if (!(v0 > -t64 && v0 < t64 && v1 > -t64 && v1 < t64) && (!cavern || 4 * v2a + b2 * q + v0 / 3 <= c64))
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
        }
}
