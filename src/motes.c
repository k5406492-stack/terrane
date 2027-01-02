#include "motes.h"
#include <string.h>
#include "draw.h"
#include "shapes.h"
#include "assets.h"
#include "worldgen.h"

#define MOTE_LOOKED 0x80
#define MOTE_CLEAR 0x40

int motes_level = 2;

enum { GLOWS = 1, THROUGH = 2, LANDS = 4, FADES = 8, WET = 16, SWINGS = 32 };       /* THROUGH: it stops for nothing */
static const struct { uint16_t colour, ms, more; int16_t pull; uint8_t size, drag, how; } KIND[MOTE_KINDS] = {
    /*            colour                 ms   more   pull size drag */
    [M_SMOKE]  = {RGB(82, 80, 80),      1000,  800,   60,  8, 1, THROUGH | FADES},
    [M_EMBER]  = {RGB(255, 168, 60),     900,  700,  420,  5, 1, THROUGH | GLOWS | FADES},
    [M_ASH]    = {RGB(156, 138, 138),   3500, 2500,    0,  6, 0, LANDS | SWINGS},
    [M_SPORE]  = {RGB(96, 226, 206),    4000, 3000,    0,  4, 0, LANDS | GLOWS | SWINGS},
    [M_PETAL]  = {RGB(246, 172, 206),   6000, 3000,    0,  6, 0, LANDS | SWINGS},
    [M_LEAF]   = {0,                    6000, 3000,    0,  6, 0, LANDS | SWINGS},
    [M_BUBBLE] = {RGB(168, 204, 246),   1200,  900,   90,  5, 0, WET},
    [M_DUST]   = {0,                     350,  300, -900,  5, 1, LANDS},
    [M_SPARK]  = {RGB(255, 226, 130),    350,  350, -2600, 3, 0, LANDS | GLOWS},
    [M_HEART]  = {RGB(232, 36, 44),      900,  500,   30, 22, 1, THROUGH | GLOWS},
    [M_CRIT]   = {RGB(214, 196, 150),    450,  300, -900,  9, 1, THROUGH | GLOWS},
    [M_SWIRL]  = {RGB(150, 120, 230),    800,  700,   70,  8, 1, THROUGH | GLOWS},
    [M_SPLASH] = {RGB(196, 216, 250),    180,  130, -2200, 4, 0, LANDS},
    [M_POP]    = {RGB(255, 132, 30),     700,  700, -2200, 6, 0, LANDS | GLOWS},
    [M_DRIP]   = {RGB(96, 136, 226),    1800,  300, -2600, 4, 0, LANDS},
    [M_RUNE]   = {RGB(196, 190, 226),   1100,  300,    0,  9, 0, THROUGH | GLOWS},
    [M_PORTAL] = {RGB(176, 84, 232),    1000,  700,    0,  5, 0, THROUGH | GLOWS},
    [M_CLOUD]  = {RGB(214, 212, 210),    600,  600,   50, 11, 2, THROUGH | FADES},
    [M_STAR]   = {RGB(255, 236, 160),   1000,  700, -420, 14, 0, THROUGH | GLOWS | FADES},
};

/* the ones that are pictures: a row of 8 dots a byte */
static const uint8_t HEART[8] = {0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00};
static const uint8_t CRIT[8] = {0x18, 0x18, 0x5A, 0x3C, 0xFF, 0x3C, 0x5A, 0x18};
static const uint8_t SWIRL[8] = {0x3C, 0x42, 0x99, 0xA5, 0xA1, 0x9E, 0x40, 0x3E};
static const uint8_t RUNES[4][8] = {{0x7E, 0x40, 0x5C, 0x54, 0x74, 0x04, 0x7C, 0x00}, {0x10, 0x7C, 0x10, 0x38, 0x54, 0x10, 0x10, 0x00},
                                    {0x44, 0x28, 0x10, 0x7C, 0x10, 0x28, 0x44, 0x00}, {0x7C, 0x04, 0x74, 0x54, 0x44, 0x7C, 0x00, 0x00}};

static uint32_t rnd(Motes *z)
{
    uint32_t x = z->rng;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return z->rng = x;
}
static int either(Motes *z, int most) { return most ? (int)(rnd(z) >> 7) % (2 * most + 1) - most : 0; }       /* -most .. most */
static int one_in(Motes *z, int n) { return (rnd(z) >> 9) % (uint32_t)n == 0; }

void motes_reset(Motes *z)
{
    memset(z, 0, sizeof *z);
    z->rng = 0x3D7A11C5u, z->realm = -1, z->rcx = NO_CHUNK;
}

static Mote *put(Motes *z, int kind, fix x, fix y, fix zz)
{
    const int most = kind == M_STAR && motes_level ? MOTES_ROOM : motes_level > 1 ? MOTES_MAX : motes_level ? MOTES_FEW : 0;
    if (z->n >= most)
        return 0;
    Mote *m = &z->m[z->n++];
    *m = (Mote){.x = x, .y = y, .z = zz, .colour = KIND[kind].colour, .kind = (uint8_t)kind,
                .ms = (uint16_t)(KIND[kind].ms + (rnd(z) >> 8) % (KIND[kind].more + 1u))};
    return m;
}

void motes_add(Motes *z, int kind, fix x, fix y, fix zz, fix out, int fast, int colour, int n)
{
    if (motes_level == 1)
        n = (n + 1) / 2;
    for (int i = 0; i < n; i++) {
        Mote *m = put(z, kind, x + either(z, out), y + either(z, out), zz + either(z, out));
        if (!m)
            return;
        m->vx = (int16_t)either(z, fast), m->vy = (int16_t)either(z, fast), m->vz = (int16_t)either(z, fast);
        if (KIND[kind].pull < 0)
            m->vy = (int16_t)(m->vy < 0 ? -m->vy : m->vy);
        if (colour)
            m->colour = (uint16_t)colour;
    }
}

void motes_burst(Motes *z, fix x, fix y, fix zz, int fast, int colour, int other, int n)
{
    n = !motes_level ? 0 : motes_level == 1 ? n / 2 : n;
    if (z->n > MOTES_ROOM - n)
        z->n = MOTES_ROOM - n;
    for (int i = 0; i < n; i++) {
        Mote *m = put(z, M_STAR, x, y, zz);
        if (!m)
            return;
        /* spread evenly over a ball: as far up it as along the list, a golden turn on each time */
        const int up = (2 * i + 1) * 256 / n - 256, a = (i * 1564 + (int)(rnd(z) >> 9) % 160) & ANGLE_MASK, v = fast * (224 + (int)(rnd(z) >> 9) % 48) / 256;
        const int out = (int)(fsqrt(FIX_ONE - up * up) >> 8);
        m->vx = (int16_t)((fsin(a) >> 8) * out / 256 * v / 256), m->vz = (int16_t)((fcos(a) >> 8) * out / 256 * v / 256), m->vy = (int16_t)(up * v / 256);
        m->colour = (uint16_t)(i & 1 ? other : colour);
    }
}

static uint16_t some_colour(Motes *z, int block, int side)
{
    const int cube = shape_only((Block)block) ? shape_like((Block)block) : block;
    return cube > B_AIR && cube < B_COUNT ? TEX_PIXELS[BLOCK_TEX[cube][side]][rnd(z) >> 5 & 255] : RGB(150, 140, 130);
}

void motes_dust(Motes *z, int block, fix x, fix y, fix zz, int fast, int n)
{
    if (motes_level == 1)
        n = (n + 1) / 2;
    for (int i = 0; i < n; i++) {
        Mote *m = put(z, M_DUST, x + either(z, FIX_ONE / 3), y + FIX_ONE / 16, zz + either(z, FIX_ONE / 3));
        if (!m)
            return;
        m->vx = (int16_t)either(z, fast), m->vz = (int16_t)either(z, fast), m->vy = (int16_t)(120 + either(z, 80));
        m->colour = some_colour(z, block, 0);
    }
}

/* the shaped blocks that give any off */
static int gives(Block b)
{
    return shape_torch(b) || shape_portal(b) || shape_brewer(b) || b == S_CAMPFIRE || b == S_SMOKER + 1 || shape_rod(b) || b == S_DRIP + DRIP_DOWN_TIP || (shape_spark_torch(b) && b < S_SPARK_TORCH + 5);
}

/* one of the nine chunks round you: its torches and the like */
static void look_round(Motes *z, const MotesAt *at)
{
    const int cx = chunk_of(FLOOR(at->x)) + z->slot % 3 - 1, cz = chunk_of(FLOOR(at->z)) + z->slot / 3 - 1, next = !z->use;
    const World *const w = at->w;
    const int sx = cx & (SLOTS - 1), sz = cz & (SLOTS - 1);
    const ShapeSlot *const s = &w->shapes[sx][sz];
    if (w->slot_cx[sx][sz] == cx && w->slot_cz[sx][sz] == cz)
        for (int i = 0; i < s->n && z->places[next] < MOTE_PLACES; i++)
            if (gives(s->id[i])) {
                const int k = z->places[next]++;
                z->place[next][k].x = cx * CHUNK + (s->at[i] >> 10), z->place[next][k].z = cz * CHUNK + (s->at[i] >> 6 & 15);
                z->place[next][k].y = (int16_t)(s->at[i] & 63), z->place[next][k].b = s->id[i];
            }
    if (++z->slot == 9)
        z->use = next, z->places[!next] = 0, z->slot = 0;
}

static void from_shape(Motes *z, int i)
{
    const Block b = z->place[z->use][i].b;
    fix x = FIX(z->place[z->use][i].x) + FIX_ONE / 2, y = FIX(z->place[z->use][i].y), zz = FIX(z->place[z->use][i].z) + FIX_ONE / 2;
    if (shape_torch(b) || shape_spark_torch(b)) {
        const int side = shape_torch(b) ? b - S_TORCH - 1 : b - S_SPARK_TORCH - 1;
        y += FIX_FRAC(11, 16);
        if (side >= 0)
            x += side == SIDE_W ? -FIX_ONE / 4 : side == SIDE_E ? FIX_ONE / 4 : 0, zz += side == SIDE_N ? -FIX_ONE / 4 : side == SIDE_S ? FIX_ONE / 4 : 0, y += FIX_ONE / 5;
        if (shape_torch(b))
            motes_add(z, M_SMOKE, x, y, zz, FIX_ONE / 24, 12, 0, 1);
        else
            motes_add(z, M_SPARK, x, y, zz, FIX_ONE / 6, 20, RGB(236, 40, 24), 1);
    } else if (shape_portal(b)) {
        motes_add(z, M_PORTAL, x, y + FIX_ONE / 2, zz, FIX_ONE / 2, 200, 0, 1);
    } else if (b == S_CAMPFIRE) {                    /* a column of smoke */
        motes_add(z, M_SMOKE, x, y + FIX_FRAC(12, 16), zz, FIX_ONE / 6, 10, 0, 2), motes_add(z, M_EMBER, x, y + FIX_ONE / 2, zz, FIX_ONE / 4, 30, 0, 1);
    } else if (b == S_SMOKER + 1) {
        motes_add(z, M_SMOKE, x, y + FIX_ONE, zz, FIX_ONE / 4, 10, 0, 1);
    } else if (shape_rod(b)) {
        motes_add(z, M_PETAL, x, y + FIX_ONE / 2, zz, FIX_ONE / 6, 20, 0xFFDF, 1);
    } else if (shape_brewer(b)) {
        motes_add(z, M_SMOKE, x, y + FIX_FRAC(14, 16), zz, FIX_ONE / 6, 10, 0, 1);
    } else {
        motes_add(z, M_DRIP, x, y + FIX_ONE / 16, zz, 0, 0, 0, 1);
    }
}

static int leaves(Block b)
{
    return b == B_LEAVES || b == B_NEEDLES || b == B_PALE_LEAVES || b == B_SAVANNA_LEAVES || b == B_RAIN_LEAVES || b == B_AMBER_LEAVES || b == B_RUST_LEAVES
        || b == B_BLOSSOM_LEAVES || b == B_DARK_LEAVES;
}

/* a cell picked at random: does it give any off just now? */
static void from_cell(Motes *z, const MotesAt *at, int x, int y, int zz)
{
    const World *const w = at->w;
    if ((unsigned)y >= WORLD_H - 1u || y < 1)
        return;
    const Block b = w->blocks[WIDX(x, y, zz)];
    if (!b || b == B_STONE || b == B_DIRT || b == B_GRASS)
        return;
    const fix mx = FIX(x) + (fix)(rnd(z) & 0xFFFF), mz = FIX(zz) + (fix)(rnd(z) & 0xFFFF);
    if (leaves(b)) {
        if (w->blocks[WIDX(x, y - 1, zz)] || !one_in(z, b == B_BLOSSOM_LEAVES ? 1 : b == B_AMBER_LEAVES || b == B_RUST_LEAVES ? 2 : at->storm > 128 ? 6 : 24))
            return;
        Mote *m = put(z, b == B_BLOSSOM_LEAVES ? M_PETAL : M_LEAF, mx, FIX(y) - FIX_ONE / 16, mz);
        if (m) {
            m->vy = (int16_t)(-170 - (int)(rnd(z) >> 9) % 90), m->vx = (int16_t)either(z, 60), m->vz = (int16_t)either(z, 60);
            if (m->kind == M_LEAF)
                m->colour = some_colour(z, b, 1);
        }
    } else if (b == B_LAVA) {
        if (w->blocks[WIDX(x, y + 1, zz)])
            return;
        if (one_in(z, 2)) {
            Mote *m = put(z, M_POP, mx, FIX(y + 1), mz);
            if (m)
                m->vx = (int16_t)either(z, 160), m->vz = (int16_t)either(z, 160), m->vy = (int16_t)(500 + (int)(rnd(z) >> 9) % 700);
        }
        motes_add(z, one_in(z, 3) ? M_SMOKE : M_EMBER, mx, FIX(y + 1), mz, FIX_ONE / 4, 60, 0, 3);
    } else if (b == B_FURNACE_LIT) {
        motes_add(z, M_SMOKE, mx, FIX(y + 1), mz, 0, 10, 0, 2), motes_add(z, M_EMBER, mx, FIX(y + 1), mz, 0, 10, 0, 1);
    } else if (b == B_RUNE_TABLE) {
        /* signs come to it out of the air round it */
        const int dx = either(z, 2), dz = either(z, 2);
        Mote *m = put(z, M_RUNE, FIX(x + dx) + FIX_ONE / 2, FIX(y + 1) + FIX_ONE, FIX(zz + dz) + FIX_ONE / 2);
        if (m)
            m->vx = (int16_t)(-dx * 220), m->vz = (int16_t)(-dz * 220), m->vy = -190;
    }
}

/* a spot before you, where you see it: up to `far` blocks off and as wide as the view there */
static void before_you(Motes *z, const MotesAt *at, int far, fix *x, fix *zz)
{
    const fix s = fsin(at->yaw), c = fcos(at->yaw), on = (fix)((rnd(z) >> 8) % (uint32_t)(far * 256)) * 256 - FIX_ONE, side = either(z, (on < 0 ? 0 : on) * 7 / 8 + 2 * FIX_ONE);
    *x = at->x + fmul(on, s) + fmul(side, c), *zz = at->z + fmul(on, c) - fmul(side, s);
}

/* what hangs in the air of a world */
static void from_air(Motes *z, const MotesAt *at)
{
    const fix y = at->y + FIX(2) + either(z, FIX(4));
    fix x, zz;
    before_you(z, at, 12, &x, &zz);
    const int by = FLOOR(y);
    if ((unsigned)by >= WORLD_H || at->w->blocks[WIDX(FLOOR(x), by, FLOOR(zz))])
        return;
    if (z->realm == REALM_EMBER && z->region == EK_BLUE)
        motes_add(z, M_SPORE, x, y, zz, 0, 30, 0, 1);
    else if (z->realm == REALM_EMBER && z->region == EK_BROKEN)
        motes_add(z, M_ASH, x, y, zz, 0, 60, RGB(206, 204, 200), 2);
    else if (z->realm == REALM_EMBER)
        motes_add(z, one_in(z, 5) ? M_EMBER : M_ASH, x, y, zz, 0, 40, 0, 1);
    else if (z->realm == REALM_HOLLOW)
        motes_add(z, M_SPORE, x, y, zz, 0, 30, one_in(z, 3) ? RGB(190, 120, 240) : 0, 1);
    else if (z->realm == REALM_END && one_in(z, 2))
        motes_add(z, M_PORTAL, x, y, zz, 0, 60, 0, 1);
    else if (z->region == REGION_TOADSTOOL && one_in(z, 2))
        motes_add(z, M_SPORE, x, y, zz, 0, 30, RGB(214, 190, 150), 1);
}

/* how light it is there: the sky's 15 (`light` darkens it) or the lamps' */
static int light_there(const World *w, const Lamps *lamps, const Mote *m, int light)
{
    const int x = FLOOR(m->x), y = FLOOR(m->y), zz = FLOOR(m->z);
    const int sky = realm_open(w->realm) ? world_open_sky(w, x, y, zz) ? 15 * light / 256 : 9 * light / 256 : 10;
    const int lamp = lamps && lamps->cell ? lamps_at(lamps, w, x, y, zz) : 0;
    return sky > lamp ? sky : lamp;
}

void motes_update(Motes *z, const MotesAt *at, int dt_ms)
{
    const World *const w = at->w;
    if (!motes_level) {
        z->n = 0;
        return;
    }
    if (z->realm != w->realm)
        motes_reset(z), z->realm = w->realm;
    dt_ms = dt_ms > 100 ? 100 : dt_ms;
    z->ms += dt_ms;
    /* they go on their way */
    for (int i = 0; i < z->n; i++) {
        Mote *m = &z->m[i];
        const int how = KIND[m->kind].how, drag = KIND[m->kind].drag;
        const fix ox = m->x - at->x, oz = m->z - at->z;
        if (m->ms <= dt_ms || ox > FIX(16) || ox < -FIX(16) || oz > FIX(16) || oz < -FIX(16)) {
            *m = z->m[--z->n], i--;
            continue;
        }
        m->ms = (uint16_t)(m->ms - dt_ms);
        const int vy = m->vy + KIND[m->kind].pull * dt_ms / 1000;
        m->vy = (int16_t)(vy < -5000 ? -5000 : vy);
        if (drag)
            m->vx = (int16_t)(m->vx - m->vx * drag * dt_ms / 512), m->vz = (int16_t)(m->vz - m->vz * drag * dt_ms / 512);
        fix dx = m->vx * dt_ms / 4, dz = m->vz * dt_ms / 4;                /* 256ths a second to 16.16 a ms: * 65536 / 256 / 1000 */
        dx += dx / 42, dz += dz / 42;
        if (how & SWINGS && m->vy) {
            const int a = (z->ms * 2 + (int)m->colour * 8 + (int)(m->x >> 6)) & ANGLE_MASK;
            dx += (fsin(a) + at->storm * 192) * dt_ms / 2000, dz += fcos(a) * dt_ms / 3000;
            if (m->kind == M_ASH || m->kind == M_SPORE)
                m->vy = m->kind == M_ASH ? -110 : -45;
        }
        const fix ny = m->y + m->vy * dt_ms / 4 + m->vy * dt_ms / 168;
        const int by = FLOOR(ny);
        if (how & LANDS) {
            if ((unsigned)by < WORLD_H && by != FLOOR(m->y)) {
                const Block b = w->blocks[WIDX(FLOOR(m->x), by, FLOOR(m->z))];
                if (b) {                                    /* it lies there a little */
                    m->y = FIX(by + 1) + FIX_ONE / 64, m->vx = m->vz = 0;
                    if (m->kind == M_DRIP)
                        m->kind = M_SPLASH, m->vy = 260, m->ms = 160;
                    else
                        m->vy = 0, m->ms = m->ms > 900 ? 900 : m->ms;
                    continue;
                }
            }
            if (!m->vy)
                continue;                                   /* (lying) */
        } else if (how & WET && ((unsigned)by >= WORLD_H || w->blocks[WIDX(FLOOR(m->x), by, FLOOR(m->z))] != B_WATER)) {
            m->ms = 1;                                      /* it bursts at the top */
            continue;
        }
        m->x += dx, m->z += dz, m->y = ny;
    }
    /* and new ones come */
    const int few = motes_level == 1;
    look_round(z, at);
    if (z->rcx != chunk_of(FLOOR(at->x)) || z->rcz != chunk_of(FLOOR(at->z)))
        z->rcx = chunk_of(FLOOR(at->x)), z->rcz = chunk_of(FLOOR(at->z)), z->region = w->realm == REALM_EMBER ? worldgen_ember_land(w->seed, FLOOR(at->x), FLOOR(at->z)) : w->realm == REALM_SURFACE ? worldgen_region(w->seed, FLOOR(at->x), FLOOR(at->z)) : -1;
    if (z->n > (few ? MOTES_FEW : MOTES_MAX) * 3 / 4)       /* (room for what you do) */
        return;
    for (int i = z->places[z->use]; i-- > 0;) {
        const int busy = shape_portal(z->place[z->use][i].b) ? 300 : z->place[z->use][i].b == S_DRIP + DRIP_DOWN_TIP ? 4000 : shape_torch(z->place[z->use][i].b) ? 420 : 700;
        if ((int)((rnd(z) >> 6) % (uint32_t)busy) < dt_ms >> few)
            from_shape(z, i);
    }
    const int px = FLOOR(at->x + 4 * fsin(at->yaw)), py = FLOOR(at->y), pz = FLOOR(at->z + 4 * fcos(at->yaw));
    for (int i = dt_ms * (few ? 3 : 6) / 10; i > 0; i--) {
        const uint32_t r = rnd(z);
        from_cell(z, at, px + (int)(r >> 4 & 0xFFF) % 19 - 9, py + (int)(r >> 12 & 15) - 4, pz + (int)((r >> 16) % 19) - 9);
    }
    const int wide = dt_ms * (w->realm == REALM_SURFACE ? 1 : 3);
    if ((w->realm != REALM_SURFACE || z->region == REGION_TOADSTOOL) && w->realm != REALM_DEEPS && (int)(rnd(z) >> 8) % 100 < wide >> few)
        from_air(z, at);
    if (at->under && (int)(rnd(z) >> 8) % 900 < dt_ms)
        motes_add(z, M_BUBBLE, at->x, at->y + FIX_FRAC(3, 2), at->z, FIX_ONE / 2, 40, 0, 3);
    if (at->under && (int)(rnd(z) >> 8) % 160 < dt_ms) {
        const fix x = at->x + either(z, FIX(6)), y = at->y + either(z, FIX(4)), zz = at->z + either(z, FIX(6));
        if ((unsigned)FLOOR(y) < WORLD_H && w->blocks[WIDX(FLOOR(x), FLOOR(y), FLOOR(zz))] == B_WATER)
            motes_add(z, M_BUBBLE, x, y, zz, 0, 20, 0, 1);
    }
    /* rain splashes where it lands */
    for (int i = at->raining * dt_ms / (few ? 5000 : 2500); i > 0; i--) {
        fix x, zz;
        before_you(z, at, 10, &x, &zz);
        const int top = w->cols[COL_AT(FLOOR(x), FLOOR(zz))];
        if (top > py - 6 && top < py + 5 && top < WORLD_H && !world_shape_over(w, FLOOR(x), top, FLOOR(zz)))
            motes_add(z, M_SPLASH, x, FIX(top) + FIX_ONE / 32, zz, 0, 220, 0, 2);
    }
}

/* Nothing in the way from the eye to it? (looked at every half block; `through`: what the eyes are in) */
static int clear(const World *w, const Camera *c, fix dx, fix dy, fix dz, int through)
{
    const fix ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, az = dz < 0 ? -dz : dz;
    const fix most = ax > ay ? (ax > az ? ax : az) : ay > az ? ay : az;
    const int n = FLOOR(2 * most) + 1;
    fix x = c->x, y = c->y, z = c->z;
    dx /= n, dy /= n, dz /= n;
    for (int i = 1; i <= n; i++) {
        x += dx, y += dy, z += dz;
        const int by = FLOOR(y);
        if ((unsigned)by < WORLD_H) {
            const Block b = w->blocks[WIDX(FLOOR(x), by, FLOOR(z))];
            if (b && b != through)
                return 0;
        }
    }
    return 1;
}

uint32_t motes_key(Motes *z, const Camera *c)
{
    const int beat = z->ms / MOTES_BEAT + 1;
    if (!z->n)
        return 0;
    if (z->shown_beat != beat) {
        z->shown_beat = beat, z->shown = 0;
        for (int i = 0; i < z->n && !z->shown; i++)
            z->shown = render_ball_seen(c, z->m[i].x, z->m[i].y, z->m[i].z, FIX_ONE / 4);
    }
    return z->shown ? (uint32_t)beat : 0;
}

static uint16_t darker(uint16_t c, int k)          /* k: 256ths */
{
    const uint32_t rb = (c & 0xF81Fu) * (uint32_t)(k >> 3) >> 5 & 0xF81Fu, g = (c & 0x07E0u) * (uint32_t)(k >> 3) >> 5 & 0x07E0u;
    return (uint16_t)(rb | g);
}

static void stamp(uint16_t *fb, int px, int py, int size, const uint8_t *pic, uint16_t c)
{
    for (int q = 0; q < size; q++) {
        const int y = py + q - size / 2;
        if ((unsigned)y >= SCREEN_H)
            continue;
        const uint8_t row = pic[q * 8 / size];
        for (int p = 0; p < size; p++) {
            const int x = px + p - size / 2;
            if ((unsigned)x < SCREEN_W && row >> (7 - p * 8 / size) & 1)
                fb[y * SCREEN_W + x] = c;
        }
    }
}

int motes_draw(Motes *z, uint16_t *fb, const World *w, const Camera *c, const Lamps *lamps, int light, int under)
{
    if (!z->n)
        return 0;
    const fix sy = fsin(c->yaw), cy = fcos(c->yaw), sp = fsin(c->pitch), cp = fcos(c->pitch);
    const fix f[3] = {fmul(sy, cp), sp, fmul(cy, cp)}, u[3] = {-fmul(sy, sp), cp, -fmul(cy, sp)};
    int drawn = 0;
    z->frame++;
    for (int i = 0; i < z->n; i++) {
        Mote *m = &z->m[i];
        const fix dx = m->x - c->x, dy = m->y - c->y, dz = m->z - c->z;
        const fix far = m->kind == M_STAR ? FIX(STARS_FAR) : FIX(MOTES_FAR);
        if (dx > far || dx < -far || dz > far || dz < -far || dy > far || dy < -far)
            continue;
        const fix a = fmul(dx, f[0]) + fmul(dy, f[1]) + fmul(dz, f[2]);
        if (a < FIX_ONE / 3)
            continue;
        const fix r = fmul(dx, cy) - fmul(dz, sy);
        if ((r < 0 ? -r : r) > a * 3 / 4)
            continue;
        const fix v = fmul(dx, u[0]) + fmul(dy, u[1]) + fmul(dz, u[2]);
        if ((v < 0 ? -v : v) > a * 3 / 4)
            continue;
        const int per = FIX(228) / (a >> 8) * (c->zoom > 1 ? c->zoom : 1);             /* pixels a block there, in 256ths */
        const int px = SCREEN_W / 2 + (int)(((r >> 4) * (per >> 4)) >> 16), py = SCREEN_H / 2 - (int)(((v >> 4) * (per >> 4)) >> 16);
        if ((unsigned)px >= SCREEN_W || (unsigned)py >= SCREEN_H)
            continue;
        if (!(m->seen & MOTE_LOOKED) || ((z->frame + (uint32_t)i) & 3) == 0)
            m->seen = (uint8_t)(MOTE_LOOKED | (clear(w, c, dx, dy, dz, under ? B_WATER : B_AIR) ? MOTE_CLEAR : 0) |
                                (KIND[m->kind].how & GLOWS ? 15 : light_there(w, lamps, m, light)));
        if (!(m->seen & MOTE_CLEAR))
            continue;
        const int how = KIND[m->kind].how, lit = m->seen & 15;
        int wide = KIND[m->kind].size;
        if (how & FADES && m->ms < 400)                 /* smaller as it goes */
            wide = wide * (m->ms + 100) / 500;
        int size = (int)((uint32_t)(per >> 4) * (uint32_t)wide >> 10);          /* (per / 256 dots a block, wide / 64 of one) */
        const uint16_t colour = lit >= 15 ? m->colour : darker(m->colour, 64 + lit * 12);
        drawn++;
        if (m->kind == M_HEART || m->kind == M_CRIT || m->kind == M_SWIRL || m->kind == M_RUNE) {
            size = size > 24 ? 24 : size;
            if (size > 4) {
                stamp(fb, px, py, size, m->kind == M_HEART ? HEART : m->kind == M_CRIT ? CRIT : m->kind == M_SWIRL ? SWIRL : RUNES[(unsigned)m->x >> 12 & 3], colour);
                continue;
            }
        }
        size = size < 1 ? 1 : size > 6 ? 6 : size;
        for (int q = py < size / 2 ? 0 : py - size / 2; q < py - size / 2 + size && q < SCREEN_H; q++)
            for (int p = px < size / 2 ? 0 : px - size / 2; p < px - size / 2 + size && p < SCREEN_W; p++)
                if (m->kind != M_BUBBLE || size < 3 || p == px - size / 2 || p == px - size / 2 + size - 1 || q == py - size / 2 || q == py - size / 2 + size - 1)
                    fb[q * SCREEN_W + p] = colour;
    }
    return drawn;
}
