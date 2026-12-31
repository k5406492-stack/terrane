#include "hand.h"
#include "arm_pose.h"
#include "assets.h"
#include "draw.h"
#include "icons.h"
#include "items.h"
#include "world.h"

#define EYE_F 171                        /* pixels at a distance of 1: 70 degrees up and down */
#define HOLD_X 14                        /* with something in it the arm stands lower: less of it */
#define HOLD_Y 32
#define ARM_ROWS 15                      /* texels along it: 12, and some more off the screen */
#define DOWN_PX 112                      /* lowered: out of sight */
#define DOWN_MS 90
#define UP_MS 130

static int toward(int v, int want, int most)
{
    return v < want - most ? v + most : v > want + most ? v - most : want;
}

void hand_reset(Hand *h, const Player *p, int item)
{
    h->item = item;
    h->down = h->act = h->act_ms = 0;
    h->yaw = p->yaw, h->pitch = p->pitch;
    h->draw = h->shield = h->unseen = 0;
    h->lag_x = h->lag_y = h->air = h->x = h->y = h->roll = h->swing = 0;
    h->light[0] = h->light[1] = h->light[2] = 256;
}

void hand_do(Hand *h, int act)
{
    if (h->act == HAND_REST || h->act != act)
        h->act = act, h->act_ms = 0;
}

/* a swing behind a turn: pushed by it, and back to nothing in about a quarter of a second */
static int lag(int v, int by, int ms)
{
    v = clampi(v + by, -160, 160);
    const int back = (v < 0 ? -v : v) * ms / 90 + ms / 8 + 1;
    return toward(v, 0, back);
}

void hand_update(Hand *h, const Player *p, int item, const int light[3], int dt_ms)
{
    const int ms = dt_ms > 250 ? 250 : dt_ms;
    /* another thing in the slot: down with the old one, up with the new */
    if (item != h->item) {
        h->down += 256 * ms / DOWN_MS;
        if (h->down >= 256)
            h->down = 256, h->item = item;
    } else {
        h->down = toward(h->down, 0, 256 * ms / UP_MS);
    }
    h->roll = h->swing = 0;
    if (h->act != HAND_REST) {
        h->act_ms += ms;
        const int len = h->act == HAND_SWING ? HAND_SWING_MS : HAND_PUT_MS;
        if (h->act_ms >= len) {
            h->act = HAND_REST, h->act_ms = 0;
        } else {
            h->swing = h->act_ms * ARM_KEYS * 256 / len;
            const int k = h->swing >> 8, f = h->swing & 255;
            h->roll = DEG(ARM_POSE[k][12] * (256 - f) + ARM_POSE[k + 1][12] * f) / 256 * 2;
        }
    }
    int turn = (p->yaw - h->yaw) & ANGLE_MASK;
    turn = turn > ANGLE_STEPS / 2 ? turn - ANGLE_STEPS : turn;
    h->lag_x = lag(h->lag_x, clampi(-turn / 2, -60, 60), ms);
    h->lag_y = lag(h->lag_y, clampi((p->pitch - h->pitch) / 2, -60, 60), ms);
    h->yaw = p->yaw, h->pitch = p->pitch;
    /* up in a jump, the hand hangs back; falling, it floats up */
    h->air = toward(h->air, p->on_ground || p->in_water ? 0 : clampi(p->vy / 8192, -90, 70), ms);
    int bx = 0, by = 0;
    if (player_bob) {
        bx = (int)(fmul(p->step_amp, fsin(p->step_phase)) * 5 >> 12);
        by = (int)(fmul(p->step_amp, FIX_ONE - fcos(2 * p->step_phase)) * 2 >> 12);
    }
    h->x = h->lag_x + bx - h->draw * 4;                    /* a drawn bow comes to the middle, and up */
    h->y = h->lag_y + h->air + by - h->draw * 2 + h->down * DOWN_PX / 16;
    for (int k = 0; k < 3; k++)
        h->light[k] = light[k];
}

uint32_t hand_key(const Hand *h)
{
    uint32_t k = 2166136261u;
    const int v[] = {h->draw, h->shield, h->unseen, h->item, h->x, h->y, h->roll, h->swing, h->light[0], h->light[1], h->light[2]};
    for (int i = 0; i < (int)(sizeof v / sizeof *v); i++)
        k = (k ^ (uint32_t)v[i]) * 16777619u;
    return k;
}

/* ---- drawing: 16 x 16 pictures laid on parallelograms ---- */

typedef struct { fix x, y; } V2;         /* pixels */

/* The picture t with its top left at o, its rows along u and its columns along v. */
static void lay(uint16_t *fb, const uint16_t *t, V2 o, V2 u, V2 v, int keyed)
{
    const fix det = fmul(u.x, v.y) - fmul(u.y, v.x);
    if (det > -FIX(8) && det < FIX(8))
        return;                           /* seen edge on */
    /* texels (16.16) a pixel right and a pixel down */
    const fix sx = fdiv(v.y, det) * 16, tx = -fdiv(u.y, det) * 16;
    const fix sy = -fdiv(v.x, det) * 16, ty = fdiv(u.x, det) * 16;
    fix x0 = o.x, x1 = o.x, y0 = o.y, y1 = o.y;
    const V2 c[3] = {{o.x + u.x, o.y + u.y}, {o.x + v.x, o.y + v.y}, {o.x + u.x + v.x, o.y + u.y + v.y}};
    for (int i = 0; i < 3; i++) {
        x0 = c[i].x < x0 ? c[i].x : x0, x1 = c[i].x > x1 ? c[i].x : x1;
        y0 = c[i].y < y0 ? c[i].y : y0, y1 = c[i].y > y1 ? c[i].y : y1;
    }
    const int left = clampi(FLOOR(x0), 0, SCREEN_W), right = clampi(FLOOR(x1) + 1, 0, SCREEN_W);
    const int top = clampi(FLOOR(y0), 0, SCREEN_H), bottom = clampi(FLOOR(y1) + 1, 0, SCREEN_H);
    for (int y = top; y < bottom; y++) {
        const fix dx = FIX(left) + FIX_ONE / 2 - o.x, dy = FIX(y) + FIX_ONE / 2 - o.y;
        uint32_t s = (uint32_t)(fmul(dx, sx) + fmul(dy, sy));
        uint32_t q = (uint32_t)(fmul(dx, tx) + fmul(dy, ty));
        uint16_t *p = fb + y * SCREEN_W + left, *end = fb + y * SCREEN_W + right;
        while (p < end && (s | q) >> 20)          /* up to the row's first pixel on it */
            p++, s += (uint32_t)sx, q += (uint32_t)tx;
        for (; p < end && !((s | q) >> 20); p++, s += (uint32_t)sx, q += (uint32_t)tx) {
            const uint16_t col = t[(q >> 16) * 16 + (s >> 16)];
            if (!keyed || col != ICON_KEY)
                *p = col;
        }
    }
}

/* ---- the arm: a box of 4 x 4 x 12 texels in front of the eye, each texel one flat patch ---- */

typedef struct { fix x, y, z; } V3;      /* x right, y down, z away */

/* One over d (at least 1/8), 16.16: a single 32-bit division, where fdiv takes a 64-bit one, five times as slow.
 * An arm has 300 of them: half of all its time. */
static fix one_over(fix d) { return (fix)(0xFFFFFFFFu / (uint32_t)d); }

static inline __attribute__((always_inline)) V3 along(V3 o, V3 u, int n, int of)
{
    const V3 r = {o.x + u.x * n / of, o.y + u.y * n / of, o.z + u.z * n / of};
    return r;
}

/* One colour over the pixels whose middles are inside c, going round it. Neighbours that share
 * an edge neither overlap nor leave a gap: an edge is always worked out from its upper end. */
static void patch(uint16_t *fb, const V2 c[4], uint16_t col)
{
    fix y0 = c[0].y, y1 = c[0].y, x0 = c[0].x;
    for (int i = 1; i < 4; i++) {
        y0 = c[i].y < y0 ? c[i].y : y0, y1 = c[i].y > y1 ? c[i].y : y1;
        x0 = c[i].x < x0 ? c[i].x : x0;
    }
    const int top = clampi(FLOOR(y0 + FIX_ONE / 2 - 1), 0, SCREEN_H);
    const int bottom = clampi(FLOOR(y1 + FIX_ONE / 2 - 1), 0, SCREEN_H);
    if (top >= bottom || x0 >= FIX(SCREEN_W))
        return;
    int16_t from[SCREEN_H], to[SCREEN_H];
    for (int y = top; y < bottom; y++)
        from[y] = SCREEN_W, to[y] = 0;
    for (int i = 0; i < 4; i++) {
        V2 a = c[i], b = c[(i + 1) & 3];
        if (a.y > b.y || (a.y == b.y && a.x > b.x))
            a = c[(i + 1) & 3], b = c[i];
        const int e0 = clampi(FLOOR(a.y + FIX_ONE / 2 - 1), 0, SCREEN_H);
        const int e1 = clampi(FLOOR(b.y + FIX_ONE / 2 - 1), 0, SCREEN_H);
        if (e0 >= e1)
            continue;
        /* (one lower than a pixel is on one row at most: halfway along it will do) */
        const fix slope = b.y - a.y >= FIX_ONE ? fmul(b.x - a.x, one_over(b.y - a.y)) : 0;
        const fix start = b.y - a.y >= FIX_ONE ? a.x : a.x / 2 + b.x / 2;
        for (int y = e0; y < e1; y++) {
            const fix x = start + fmul(slope, FIX(y) + FIX_ONE / 2 - a.y);
            const int at = clampi(FLOOR(x + FIX_ONE / 2 - 1), 0, SCREEN_W);
            from[y] = at < from[y] ? at : from[y], to[y] = at > to[y] ? at : to[y];
        }
    }
    for (int y = top; y < bottom; y++)
        for (uint16_t *p = fb + y * SCREEN_W + from[y], *end = fb + y * SCREEN_W + to[y]; p < end; p++)
            *p = col;
}

/* The arm's darker patches, by side: four across, from the fist up. Our own. */
static const char *const MARKS[3] = {"#..#" ".#.." "...." "#..." "#.#." "..#." ".#.." "...#",
                                     "...." ".#.." ".#.#" "...#" "#..." "#.#." "..#." ".#..",
                                     ".#.." "...#" "#..." "..#."};
enum { LEFT_SIDE, RIGHT_SIDE, FIST };

/* A side of it: o + u is four texels across, o + v is rows texels along. */
static void side(uint16_t *fb, const Hand *h, V3 o, V3 u, V3 v, int rows, int which, int dx, int dy)
{
    static const uint8_t TONE[3][4][3] = {     /* bare, a darker patch, the sleeve, a fold in it */
        {{162, 118, 97}, {140, 102, 84}, {22, 132, 138}, {16, 116, 122}},
        {{152, 97, 66}, {134, 84, 57}, {18, 112, 118}, {14, 98, 104}},
        {{144, 96, 71}, {127, 83, 60}, {0, 0, 0}, {0, 0, 0}}};
    uint16_t col[4];
    for (int k = 0; k < 4; k++) {
        const int r = clampi(TONE[which][k][0] * h->light[0] >> 8, 0, 255);
        const int g = clampi(TONE[which][k][1] * h->light[1] >> 8, 0, 255);
        const int b = clampi(TONE[which][k][2] * h->light[2] >> 8, 0, 255);
        col[k] = RGB(r, g, b);
    }
    V2 last[5], now[5];
    for (int y = 0; y <= rows; y++) {
        const V3 edge = along(o, v, y, rows);
        int seen = 0;
        for (int x = 0; x <= 4; x++) {
            const V3 c = along(edge, u, x, 4);
            const fix by = EYE_F * one_over(c.z < FIX_ONE / 8 ? FIX_ONE / 8 : c.z);
            now[x].x = FIX(SCREEN_W / 2) + fmul(c.x, by) + dx * (FIX_ONE / 16);
            now[x].y = FIX(SCREEN_H / 2) + fmul(c.y, by) + dy * (FIX_ONE / 16);
            seen |= y && (now[x].y < FIX(SCREEN_H) || last[x].y < FIX(SCREEN_H));
        }
        for (int x = 0; x < 4 && seen; x++) {
            const V2 c[4] = {last[x], last[x + 1], now[x + 1], now[x]};
            const int row = y - 1;
            patch(fb, c, col[row >= 8 ? 2 + (row == 8 || (x * 5 + row * 3) % 7 == 0)
                                      : MARKS[which][row * 4 + x] == '#']);
        }
        for (int x = 0; x <= 4; x++)
            last[x] = now[x];
    }
}

/* Whether the side through o with edges u and v (inside: the box's third edge) faces the eye. */
static int faces(V3 o, V3 u, V3 v, V3 inside)
{
    const int64_t nx = ((int64_t)u.y * v.z - (int64_t)u.z * v.y) >> 16;
    const int64_t ny = ((int64_t)u.z * v.x - (int64_t)u.x * v.z) >> 16;
    const int64_t nz = ((int64_t)u.x * v.y - (int64_t)u.y * v.x) >> 16;
    const int64_t in = nx * inside.x + ny * inside.y + nz * inside.z;
    const int64_t eye = nx * o.x + ny * o.y + nz * o.z;
    return in > 0 ? eye > 0 : eye < 0;
}

/* The arm so far into a swing, moved by dx, dy (1/16 pixels); *fist: where its corner is. */
static V2 arm_at(uint16_t *fb, const Hand *h, int dx, int dy)
{
    const int k = h->swing >> 8, f = h->swing & 255;
    fix v[12];
    for (int i = 0; i < 12; i++)          /* 1/4096ths to 16.16 */
        v[i] = f ? (ARM_POSE[k][i] * (256 - f) + ARM_POSE[k + 1][i] * f) / 16 : ARM_POSE[k][i] * 16;
    const V3 o = {v[0], v[1], v[2]}, a = {v[3], v[4], v[5]}, b = {v[6], v[7], v[8]};
    const V3 s = {v[9], v[10], v[11]}, up = along(o, s, 0, 1), far = along(o, s, ARM_ROWS, 12);
    const V3 l = {far.x - up.x, far.y - up.y, far.z - up.z};
    if (fb) {
        const V3 oa = along(o, a, 1, 1), ob = along(o, b, 1, 1);
        const int left = faces(o, a, l, b), right = faces(o, b, l, a);
        side(fb, h, left ? o : ob, a, l, ARM_ROWS, LEFT_SIDE, dx, dy);
        side(fb, h, right ? o : oa, b, l, ARM_ROWS, RIGHT_SIDE, dx, dy);
        if (faces(o, a, b, l))
            side(fb, h, o, a, b, 4, FIST, dx, dy);
    }
    const fix by = fdiv(FIX(EYE_F), o.z);
    const V2 r = {FIX(SCREEN_W / 2) + fmul(o.x, by) + dx * (FIX_ONE / 16),
                  FIX(SCREEN_H / 2) + fmul(o.y, by) + dy * (FIX_ONE / 16)};
    return r;
}

/* t in the light, times shade / 256 */
static void lit(uint16_t *out, const uint16_t *t, const int light[3], int shade)
{
    const int r = light[0] * shade >> 8, g = light[1] * shade >> 8, b = light[2] * shade >> 8;
    for (int i = 0; i < 256; i++) {
        const int c = t[i];
        out[i] = c == ICON_KEY ? ICON_KEY
               : (uint16_t)(((c >> 11) * r >> 8) << 11 | (((c >> 5) & 63) * g >> 8) << 5 | ((c & 31) * b >> 8));
    }
}

/* All in the light it is held in; made again only when that or the item changes. */
static struct {
    int item, light[3];
    uint16_t face[3][256];                /* a block: top, left, right; a thing: it, its edge */
} made = {.item = -1};

static void make(const Hand *h)
{
    if (made.item == h->item && made.light[0] == h->light[0] && made.light[1] == h->light[1] &&
        made.light[2] == h->light[2])
        return;
    made.item = h->item;
    for (int k = 0; k < 3; k++)
        made.light[k] = h->light[k];
    const uint16_t *icon = item_icon(h->item);
    int level;
    const int tool = item_tool(h->item, &level);
    if (icon && (tool == TOOL_AXE || tool == TOOL_HOE)) {     /* over its handle, so its blade faces forward */
        static uint16_t over[256];
        for (int k = 0; k < 256; k++)
            over[k] = icon[(15 - k % 16) * 16 + 15 - k / 16];
        icon = over;
    }
    if (icon) {
        lit(made.face[0], icon, h->light, 256);
        lit(made.face[1], icon, h->light, 120);
    } else if (item_is_block(h->item)) {
        lit(made.face[0], TEX_PIXELS[BLOCK_TEX[item_cube(h->item)][0]], h->light, 256);
        lit(made.face[1], TEX_PIXELS[BLOCK_TEX[item_cube(h->item)][1]], h->light, 212);
        lit(made.face[2], TEX_PIXELS[BLOCK_TEX[item_cube(h->item)][1]], h->light, 164);
    }
}

static V2 turned(V2 a, fix s, fix c)      /* clockwise on the screen */
{
    const V2 r = {fmul(a.x, c) - fmul(a.y, s), fmul(a.x, s) + fmul(a.y, c)};
    return r;
}

static V2 px(int x16, int y16)
{
    const V2 r = {x16 * (FIX_ONE / 16), y16 * (FIX_ONE / 16)};
    return r;
}

/* A box seen from its corner, a little from above: the top, left and right sides. a, b and up
 * are its edges as on the screen; at: the middle of its nearest upright edge's foot. */
static void box(uint16_t *fb, uint16_t face[3][256], V2 at, V2 a, V2 b, V2 up)
{
    const V2 crown = {at.x + up.x, at.y + up.y}, down = {-up.x, -up.y};
    const V2 al = {crown.x + a.x, crown.y + a.y}, back = {al.x + b.x, al.y + b.y};
    const V2 ar = {-a.x, -a.y}, br = {-b.x, -b.y};
    lay(fb, face[1], al, ar, down, 0);
    lay(fb, face[2], crown, b, down, 0);
    lay(fb, face[0], back, br, ar, 0);
}

/* The shield on your other arm, at the left: only its top at rest, before you when you hold it up. */
static void shield(uint16_t *fb, const Hand *h)
{
    static int light[3] = {-1};
    static uint16_t face[2][256];
    if (light[0] != h->light[0] || light[1] != h->light[1] || light[2] != h->light[2]) {
        for (int k = 0; k < 3; k++)
            light[k] = h->light[k];
        lit(face[0], item_icon(I_SHIELD), light, 256), lit(face[1], item_icon(I_SHIELD), light, 120);
    }
    const int up = h->shield - 1, x = (-26 + up * 62 / 256) * 16 + h->x / 2 + h->draw * 2, y = (166 - up * 74 / 256) * 16 + h->y / 2 + up * h->y / 512;
    const V2 u = px(92 * 16, (14 - up * 18 / 256) * 16), v = px((up * 6 / 256 - 10) * 16, 112 * 16);
    for (int k = 2; k >= 0; k--)
        lay(fb, face[k > 0], px(x - k * 24, y + k * 16), u, v, 1);
}

void hand_draw(uint16_t *fb, const Hand *h)
{
    if (h->shield && h->item != I_SHIELD)
        shield(fb, h);
    if (h->y >= DOWN_PX * 16 && h->down)
        return;                           /* lowered out of sight */
    make(h);
    /* what it holds stands lower, but for the middle of a swing */
    const int by = h->item ? 256 - h->swing * (ARM_KEYS * 256 - h->swing) / (ARM_KEYS * ARM_KEYS * 64) : 0;
    const int dx = h->x + HOLD_X * by / 16, dy = h->y + HOLD_Y * by / 16;
    const V2 fist = arm_at(0, h, dx, dy);
    const V2 w = {fist.x - FIX(2), fist.y + FIX(4)};       /* where it holds a thing */

    const fix s = fsin(h->roll & ANGLE_MASK), c = fcos(h->roll & ANGLE_MASK);
#define AT(X, Y) turned(px((X), (Y)), s, c)
    if (h->item && !item_icon(h->item)) {
        const V2 o = AT(-10 * 16, 2 * 16), at = {w.x + o.x, w.y + o.y};
        box(fb, made.face, at, AT(-24 * 16, -9 * 16), AT(17 * 16, -12 * 16), AT(3 * 16, -30 * 16));
    } else if (h->item) {
        /* a thing: its icon, turned so the head of a tool points up and in, with an edge */
        int level;
        const int tool = item_tool(h->item, &level) != TOOL_NONE || h->item == I_STICK;
        const int size = tool ? 68 : 40;
        const V2 u = AT(-size * 15, -size * 3), v = AT(-size * 2, size * 16);
        /* the texel held: near the foot of a tool's handle, else the lower middle */
        const int gx = tool ? 3 : 8, gy = tool ? 12 : 13;
        const V2 o = {w.x - (u.x * gx + v.x * gy) / 16, w.y - (u.y * gx + v.y * gy) / 16};
        for (int k = 3; k >= 0; k--) {
            const V2 e = AT(k * 16, k * 8);
            const V2 at = {o.x + e.x, o.y + e.y};
            lay(fb, made.face[k ? 1 : 0], at, u, v, 1);
        }
        if (h->draw && h->item == I_BOW) {        /* the arrow on it, pulled back */
            const V2 e = {u.x * (h->draw / 2 - 40) / 1400 + v.x * (h->draw / 2 - 40) / 1400, u.y * (h->draw / 2 - 40) / 1400 + v.y * (h->draw / 2 - 40) / 1400};
            const V2 at = {o.x + e.x, o.y + e.y};
            lay(fb, item_icon(I_ARROW), at, u, v, 1);
        }
    }
    if (!h->unseen)
        arm_at(fb, h, dx, dy);            /* over what it holds */
#undef AT
}
