#include "you.h"
#include "assets.h"
#include "icons.h"
#include "items.h"
#include "skins.h"

/* The figure is 32 dots high, a dot 15/256 of a block, as block-game figures are: legs and
 * body 12 each, the head 8. Everything here is in quarter dots. */
#define Q (FIX_ONE * 15 / 1024)
#define HIP 48
#define SHOULDER 88
#define NECK 96

static int toward(int v, int want, int most)
{
    return v < want - most ? v + most : v > want + most ? v - most : want;
}

static int angle_diff(int a, int b)          /* a - b, the shorter way round */
{
    const int d = (a - b) & ANGLE_MASK;
    return d > ANGLE_STEPS / 2 ? d - ANGLE_STEPS : d;
}

static int size_of(int v) { return v < 0 ? -v : v; }

void you_reset(You *y, const Player *p)
{
    y->yaw = p->yaw;
    y->air = y->swim = y->paddle = 0;
    y->sits = 0;
}

void you_update(You *y, const Player *p, int dt_ms)
{
    const int ms = dt_ms > 250 ? 250 : dt_ms;
    if (p->gliding) {
        y->yaw = p->yaw, y->air = y->swim = y->paddle = 0;
        return;
    }
    if (y->sits) {
        y->yaw = y->seat_yaw, y->air = y->swim = y->paddle = 0;
        return;
    }
    /* the body turns the way you go (half way round for a sidestep), and is pulled along
     * when the head has turned far from it */
    const fix s = fsin(p->yaw), c = fcos(p->yaw);
    const fix ahead = fmul(p->vx, s) + fmul(p->vz, c), side = fmul(p->vx, c) - fmul(p->vz, s);
    const int fast = size_of(ahead) + size_of(side);
    int want = y->yaw;
    if (fast > FIX_ONE / 2)
        want = p->yaw + (int)((int64_t)DEG(45) * side / fast) * (ahead < -FIX_ONE / 4 ? -1 : 1);
    const int off = angle_diff(p->yaw, want);
    if (size_of(off) > DEG(50))
        want = p->yaw + (off > 0 ? -DEG(50) : DEG(50));
    y->yaw = (y->yaw + toward(0, angle_diff(want, y->yaw), DEG(540) * ms / 1000)) & ANGLE_MASK;

    const int swim = p->in_water && (fast > FIX_ONE / 2 || !p->on_ground);
    y->air = toward(y->air, p->on_ground || p->in_water ? 0 : 256, 256 * ms / 140);
    y->swim = toward(y->swim, swim ? 256 : 0, 256 * ms / 200);
    y->paddle = y->swim ? (y->paddle + ANGLE_STEPS * ms / 1100) & ANGLE_MASK : 0;
}

/* how far the right arm is lifted by what the hand is doing, in degrees */
static int lifted(const Hand *h)
{
    static const int16_t SWING[][2] = {{0, 0}, {80, 115}, {170, 30}, {210, 34}, {HAND_SWING_MS, 0}};
    static const int16_t PUT[][2] = {{0, 0}, {70, 70}, {120, 70}, {HAND_PUT_MS, 0}};
    const int16_t(*k)[2] = h->act == HAND_SWING ? SWING : PUT;
    if (h->act == HAND_REST || h->act_ms >= (h->act == HAND_SWING ? HAND_SWING_MS : HAND_PUT_MS))
        return 0;
    while (h->act_ms >= k[1][0])
        k++;
    return k[0][1] + (k[1][1] - k[0][1]) * (h->act_ms - k[0][0]) / (k[1][0] - k[0][0]);
}

typedef struct { uint8_t r, g, b; } Rgb;
static const Rgb SHIRT = {38, 132, 138}, SLEEVE = {32, 116, 124}, BELT = {116, 80, 48},
                 TROUSERS = {74, 70, 118}, BOOT = {86, 62, 46}, SKIN_TONE = {206, 152, 116},
                 HAIR = {74, 48, 34}, BAG = {132, 92, 56}, FLAP = {164, 118, 74}, WOOD = {150, 110, 66};

/* A joint: a point of the body, and which way its part hangs from it. */
typedef struct {
    fix x, y, z;             /* the joint, in the world */
    fix sn, cs;              /* the part's yaw */
    int yaw, tilt;           /* tilt: + swings what hangs from it forward */
    fix st, ct;
    int left;                /* the arm with the shield on it */
} Joint;

typedef struct {
    RBox *out;
    int n, max, hurt;
    int guard;               /* the shield is up */
    int wings;               /* on its back instead of the pack: 1 folded, 2 spread */
    fix wet;                 /* what is below this is seen through water */
    Rgb water;
} Boxes;

/* a joint x across (in quarter dots) and y up from the feet */
static Joint joint(const Player *p, int yaw, int tilt, int x, fix y)
{
    Joint j = {0};
    j.yaw = yaw & ANGLE_MASK, j.tilt = tilt & ANGLE_MASK;
    j.sn = fsin(yaw), j.cs = fcos(yaw), j.st = fsin(tilt & ANGLE_MASK), j.ct = fcos(tilt & ANGLE_MASK);
    j.x = p->x + fmul(x * Q, j.cs);
    j.z = p->z - fmul(x * Q, j.sn);
    j.y = p->y + y;
    return j;
}

/* A box of the part: its middle and half sizes in quarter dots from the joint, its colour,
 * and what covers it, its forward face (skins.h). */
static void add(Boxes *o, const Joint *j, int x, int y, int z, int hx, int hy, int hz, Rgb c, int skin, int front)
{
    if (o->n >= o->max)
        return;
    RBox *b = &o->out[o->n];
    const fix up = (y * j->ct + z * j->st) / 1024 * 15, on = (z * j->ct - y * j->st) / 1024 * 15, ac = x * Q;
    b->x = j->x + fmul(ac, j->cs) + fmul(on, j->sn);
    b->z = j->z - fmul(ac, j->sn) + fmul(on, j->cs);
    b->y = j->y + up;
    b->hx = hx * Q, b->hy = hy * Q, b->hz = hz * Q;
    b->yaw = j->yaw, b->tilt = j->tilt;
    b->r = c.r, b->g = c.g, b->b = c.b, b->glow = 0, b->group = 0;
    b->skin = (uint8_t)skin, b->front = (uint8_t)front;
    b->tint = 0, b->pic = 0;
    if (o->hurt)
        b->tint = 128, b->tr = 255, b->tg = b->tb = 0;
    else if (b->y < o->wet)
        b->tint = 160, b->tr = o->water.r, b->tg = o->water.g, b->tb = o->water.b;
    b->same = o->n > 0;
    o->n++;
}

/* The eye from a joint, along its part's own axes. */
static void seen_from(const Joint *j, const Camera *cam, fix e[3])
{
    const fix dx = cam->x - j->x, dy = cam->y - j->y, dz = cam->z - j->z;
    const fix on = fmul(dx, j->sn) + fmul(dz, j->cs);
    e[0] = fmul(dx, j->cs) - fmul(dz, j->sn);
    e[1] = fmul(dy, j->ct) - fmul(on, j->st);
    e[2] = fmul(on, j->ct) + fmul(dy, j->st);
}

/* the average colour of a 16 x 16 picture (its see-through texels left out) */
static Rgb average(const uint16_t *t)
{
    int r = 0, g = 0, b = 0, n = 0;
    for (int i = 0; i < 256; i++)
        if (t[i] != ICON_KEY)
            r += (t[i] >> 11) << 3, g += ((t[i] >> 5) & 63) << 2, b += (t[i] & 31) << 3, n++;
    n = n ? n : 1;
    const Rgb c = {(uint8_t)(r / n), (uint8_t)(g / n), (uint8_t)(b / n)};
    return c;
}

/* A block's 16 x 16 picture as a skin: the five colours that stand nearest to all of its
 * own, and which of them each texel is. */
Skin skin_held[3];

static void as_skin(Skin *s, const uint16_t *t)
{
    int c[256][3], own[5][3];
    for (int i = 0; i < 256; i++)
        c[i][0] = (t[i] >> 11) << 3, c[i][1] = ((t[i] >> 5) & 63) << 2, c[i][2] = (t[i] & 31) << 3;
    /* start from its darkest to its lightest, then settle */
    for (int k = 0; k < 5; k++) {
        int at = 0, best = 1 << 30;
        const int want = 60 + k * 170;
        for (int i = 0; i < 256; i++) {
            const int off = size_of(c[i][0] + c[i][1] + c[i][2] - want);
            if (off < best)
                best = off, at = i;
        }
        for (int q = 0; q < 3; q++)
            own[k][q] = c[at][q];
    }
    int n[5];
    for (int turn = 0; turn < 6; turn++) {
        int sum[5][3] = {{0}};
        for (int k = 0; k < 5; k++)
            n[k] = 0;
        for (int i = 0; i < 256; i++) {
            int best = 1 << 30, at = 0;
            for (int k = 0; k < 5; k++) {
                int d = 0;
                for (int q = 0; q < 3; q++)
                    d += (c[i][q] - own[k][q]) * (c[i][q] - own[k][q]);
                if (d < best)
                    best = d, at = k;
            }
            s->px[i] = (uint8_t)(3 + at), n[at]++;
            for (int q = 0; q < 3; q++)
                sum[at][q] += c[i][q];
        }
        for (int k = 0; k < 5; k++)
            for (int q = 0; n[k] && q < 3; q++)
                own[k][q] = sum[k][q] / n[k];
    }
    s->mean[0] = s->mean[1] = s->mean[2] = 0;
    for (int k = 0; k < 5; k++) {
        s->mean[3 + k] = (uint16_t)n[k];
        for (int q = 0; q < 3; q++)
            s->own[k][q] = (uint8_t)own[k][q];
    }
    s->far = 7, s->w = s->h = 16;
}

void you_skins(void)
{
    as_skin(&skin_held[SK_PLANK - SKINS], TEX_PIXELS[TEX_PLANKS]);
    skin_held[SK_PLANK - SKINS].far = 12, skin_held[SK_PLANK - SKINS].w = skin_held[SK_PLANK - SKINS].h = 0;
}

/* What the hand holds, at the end of the right arm (y down along it, z the way it points). */
static void held(Boxes *o, const Joint *arm, const Camera *cam, int item)
{
    static int was = -1;                 /* its looks, worked out once */
    static Rgb plain;
    if (!item)
        return;
    if (item == I_SHIELD && arm->left) {   /* on the arm: at its side, or before you */
        static const Rgb RIM = {92, 66, 36}, BOSS = {204, 208, 214};
        fix e[3];
        seen_from(arm, cam, e);
        /* the rim, the boards and the boss, one before the other: from its back the other way round */
        const int face = o->guard ? e[1] < -30 * Q : e[0] < -7 * Q;
        for (int n = 0; n < 3; n++) {
            const int k = face ? n : 2 - n;
            if (o->guard)
                k == 0 ? add(o, arm, 6, -29, 2, 22, 1, 26, RIM, SK_FUR, 0) : k == 1 ? add(o, arm, 6, -30, 2, 20, 1, 24, WOOD, SK_PLANK, 0)
                       : add(o, arm, 6, -32, 2, 7, 2, 7, BOSS, SK_FUR, 0);
            else
                k == 0 ? add(o, arm, -6, -29, 2, 1, 26, 20, RIM, SK_FUR, 0) : k == 1 ? add(o, arm, -7, -28, 2, 1, 24, 18, WOOD, SK_PLANK, 0)
                       : add(o, arm, -8, -20, 2, 2, 7, 7, BOSS, SK_FUR, 0);
        }
        return;
    }
    const uint16_t *const icon = item_icon(item);
    if (item != was) {
        was = item;
        if (icon)
            plain = average(icon);
        else
            as_skin(&skin_held[0], TEX_PIXELS[BLOCK_TEX[item_cube(item)][1]]), as_skin(&skin_held[1], TEX_PIXELS[BLOCK_TEX[item_cube(item)][0]]);
    }
    int level;
    const int tool = item_tool(item, &level);
    if (!icon) {                         /* a small block, its top a lid of its own */
        fix e[3];
        seen_from(arm, cam, e);
        const int over = e[1] > -25 * Q;
        if (over)
            add(o, arm, 4, -37, 21, 12, 12, 12, plain, SK_HELD, 0);
        add(o, arm, 4, -25, 21, 12, 1, 12, plain, SK_HELD_TOP, SK_HELD);
        if (!over)
            add(o, arm, 4, -37, 21, 12, 12, 12, plain, SK_HELD, 0);
    } else if (item == I_ROD) {
        add(o, arm, 0, -38, 30, 2, 2, 34, WOOD, SK_FUR, 0);
    } else if (tool != TOOL_NONE || item == I_STICK) {
        static const Rgb HEAD[5] = {{144, 110, 56}, {144, 110, 56}, {134, 134, 136},
                                    {218, 218, 222}, {82, 220, 204}};
        const Rgb c = HEAD[level < 0 ? 0 : level > 4 ? 4 : level];
        add(o, arm, 0, -35, 18, 2, 2, 24, WOOD, SK_FUR, 0);
        if (tool == TOOL_PICK) {
            add(o, arm, 0, -35, 40, 2, 16, 3, c, SK_FUR, 0);
            add(o, arm, 0, -49, 36, 2, 3, 3, c, SK_FUR, 0);
            add(o, arm, 0, -21, 36, 2, 3, 3, c, SK_FUR, 0);
        } else if (tool == TOOL_AXE) {
            add(o, arm, 0, -44, 37, 2, 9, 8, c, SK_FUR, 0);
        } else if (tool == TOOL_SPADE) {
            add(o, arm, 0, -35, 46, 6, 2, 9, c, SK_FUR, 0);
        }
    } else if (item == I_CROSSBOW || item == I_LOADED || item == I_ROCKET_BOW) {      /* its stock along the way it points, the bow across */
        add(o, arm, 0, -38, 12, 3, 3, 22, WOOD, SK_FUR, 0);
        add(o, arm, 0, -37, 22, 20, 2, 3, plain, SK_FUR, 0);
    } else if (item == I_BOW) {          /* upright once the arm is out */
        add(o, arm, 0, -38, 0, 2, 3, 14, WOOD, SK_FUR, 0);
        add(o, arm, 0, -34, 16, 2, 5, 2, WOOD, SK_FUR, 0);
        add(o, arm, 0, -34, -16, 2, 5, 2, WOOD, SK_FUR, 0);
    } else if (item == B_DOOR) {
        add(o, arm, 2, -32, 18, 2, 18, 10, plain, SK_CLOTH, 0);
    } else {
        add(o, arm, 0, -38, 10, 5, 5, 5, plain, SK_FUR, 0);
    }
}

static void leg(Boxes *o, const Joint *j, const Camera *cam)
{
    fix e[3];
    seen_from(j, cam, e);
    const int below = e[1] < -36 * Q;                    /* seen from under the boot's top */
    for (int k = 0; k < 2; k++)
        if (k == below)
            add(o, j, 0, -42, 1, 9, 6, 10, BOOT, SK_FUR, 0);
        else
            add(o, j, 0, -18, 0, 8, 18, 8, TROUSERS, SK_CLOTH, 0);
}

static void arm(Boxes *o, const Joint *j, const Camera *cam, int item)
{
    fix e[3];
    seen_from(j, cam, e);
    const int below = e[1] < -10 * Q, front = item == I_SHIELD && j->left && !o->guard ? e[0] < -4 * Q : item == I_SHIELD && j->left ? e[1] < -28 * Q : e[2] > 8 * Q;
    if (item && !front)
        held(o, j, cam, item);
    for (int k = 0; k < 2; k++)
        if (k == below)
            add(o, j, 0, -1, 0, 9, 9, 9, SLEEVE, SK_CLOTH, 0);
        else
            add(o, j, 0, -25, 0, 8, 15, 8, SKIN_TONE, SK_FUR, 0);
    if (item && front)
        held(o, j, cam, item);
}

static void body(Boxes *o, const Joint *j, const fix e[3])
{
    const int behind = e[2] < -8 * Q;
    for (int n = 0; n < 2; n++) {
        if (n == behind && o->wings) {   /* wings, folded or spread */
            static const Rgb WING = {150, 142, 164}, EDGE = {104, 96, 122};
            for (int side = -1; side <= 1; side += 2)
                if (o->wings == 2) {
                    add(o, j, side * 36, 30, -11, 28, 9, 1, WING, SK_CLOTH, 0), add(o, j, side * 38, 40, -12, 30, 2, 2, EDGE, SK_FUR, 0);
                    add(o, j, side * 24, 14, -11, 16, 8, 1, WING, SK_CLOTH, 0);
                } else {
                    add(o, j, side * 9, 18, -11, 8, 26, 1, WING, SK_CLOTH, 0), add(o, j, side * 9, 44, -12, 9, 3, 2, EDGE, SK_FUR, 0);
                }
        } else if (n == behind)          /* the pack on its back, its flap over it */
            for (int k = 0; k < 2; k++) {
                if (k == (e[1] > 34 * Q))
                    add(o, j, 0, 39, -14, 13, 5, 7, FLAP, SK_FUR, 0);
                else
                    add(o, j, 0, 24, -14, 12, 10, 6, BAG, SK_CLOTH, 0);
            }
        else
            for (int k = 0; k < 2; k++) {
                if (k == (e[1] > 9 * Q))
                    add(o, j, 0, 28, 0, 16, 20, 8, SHIRT, SK_CLOTH, SK_YOU_FRONT);
                else
                    add(o, j, 0, 4, 0, 17, 5, 9, BELT, SK_FUR, 0);
            }
    }
}

static void head(Boxes *o, const Joint *j, const fix f[3])
{
    const int over = f[1] > 30 * Q, behind = f[2] < -16 * Q;
    if (!over)
        add(o, j, 0, 32, 0, 17, 2, 17, HAIR, SK_FUR, 0);
    for (int n = 0; n < 2; n++)
        if (n == behind)
            add(o, j, 0, 20, -17, 16, 12, 1, HAIR, SK_FUR, 0);
        else
            add(o, j, 0, 16, 0, 16, 16, 16, SKIN_TONE, SK_YOU_SIDE, SK_YOU_FACE);
    if (over)
        add(o, j, 0, 32, 0, 17, 2, 17, HAIR, SK_FUR, 0);
}

int you_boxes(const You *y, const Player *p, const Hand *h, int hurt, const World *w,
              const Camera *from, RBox *out, int max)
{
    if (y->unseen)
        return 0;
    Boxes o = {.out = out, .max = max, .hurt = hurt, .wet = INT32_MIN, .wings = p->winged ? 1 + (p->gliding != 0) : 0};
    /* gliding it lies on the air: built upright, for an eye turned back round its hips, and laid down after */
    const int lean = p->gliding ? DEG(72) - p->pitch / 2 : 0;
    const fix ls = fsin(lean), lc = fcos(lean), hs = fsin(y->yaw), hc = fcos(y->yaw), hip_y = p->y + HIP * Q;
    Camera turned = *from;
    const Camera *const cam = &turned;
    if (lean) {
        const fix dx = from->x - p->x, dz = from->z - p->z, up = from->y - hip_y, on = fmul(dx, hs) + fmul(dz, hc), ac = fmul(dx, hc) - fmul(dz, hs);
        const fix on2 = fmul(on, lc) - fmul(up, ls), up2 = fmul(up, lc) + fmul(on, ls);
        turned.x = p->x + fmul(ac, hc) + fmul(on2, hs), turned.z = p->z - fmul(ac, hs) + fmul(on2, hc), turned.y = hip_y + up2;
    }
    if (p->in_water) {                   /* seen from over the water: what is in it, bluer */
        int top = FLOOR(p->y);
        const int x = FLOOR(p->x), z = FLOOR(p->z);
        const Block in = world_get(w, x, top, z);
        while (block_liquid(world_get(w, x, top, z)))
            top++;
        if (cam->y > FIX(top) && block_liquid(in))
            o.wet = FIX(top - 1) + liquid_high(world_get(w, x, top - 1, z)) * (FIX_ONE / 8), o.water = average(TEX_PIXELS[BLOCK_TEX[liquid_source(liquid_kind(in))][0]]);
    }
    /* the stride: legs and arms opposite; spread in the air; strokes in the water */
    const fix amp = p->step_amp;
    int stride = (int)(fmul(amp, fsin(p->step_phase)) * DEG(34) >> 16);
    const int kick = (int)((int64_t)fsin(2 * y->paddle) * DEG(20) >> 16) * y->swim / 256;
    const int stroke = (int)((int64_t)fsin(y->paddle) * DEG(55) >> 16) * y->swim / 256;
    const int rides = y->sits == 2;                  /* on a horse: a leg down each side of it */
    const int l_leg = rides ? DEG(24) : y->sits ? DEG(82) : stride + kick + DEG(24) * y->air / 256;
    const int r_leg = rides ? DEG(24) : y->sits ? DEG(82) : -stride - kick - DEG(16) * y->air / 256;
    int l_arm = -stride + stroke + DEG(34) * y->swim / 256 + DEG(26) * y->air / 256;
    int r_arm = stride - stroke + DEG(34) * y->swim / 256 + DEG(26) * y->air / 256;
    if (rides)                           /* the reins */
        l_arm = r_arm = DEG(42);
    else if (y->sits)                    /* the hands at the oars */
        l_arm = r_arm = DEG(48) + (int)((int64_t)fsin(y->row) * DEG(16) >> 16);
    const int item = y->sits && !rides && h->item != I_ROD ? 0 : h->item;      /* (the oars take both hands) */
    if (item && !y->sits)
        r_arm = r_arm / 2 + DEG(22);
    r_arm += DEG(lifted(h));
    if (h->draw)                         /* the bow held out, the other hand at the string */
        l_arm += (DEG(80) - l_arm) * h->draw / 256, r_arm += (DEG(88) - r_arm) * h->draw / 256;

    const int other = h->shield && !y->sits ? I_SHIELD : 0;
    o.guard = h->shield > 128;
    if (other)                           /* the shield held up before you */
        l_arm += (DEG(74) - l_arm) * (h->shield - 1) / 256;

    /* up and down with each step, and down on landing: the legs stay */
    const fix sink = p->dip - fmul(amp, FIX_ONE - fcos(2 * p->step_phase)) / 64;
    int nod = p->pitch / 2;
    nod = nod < -DEG(30) ? -DEG(30) : nod > DEG(30) ? DEG(30) : nod;
    if (lean)
        nod += lean * 3 / 4;                         /* (lying on the air it still looks ahead) */
    const Joint trunk = joint(p, y->yaw, 0, 0, HIP * Q + sink);
    const Joint neck = joint(p, p->yaw, nod, 0, NECK * Q + sink);
    const int apart = rides ? 26 : 8;
    const Joint legs[2] = {joint(p, y->yaw, l_leg, -apart, HIP * Q + sink / 2),
                           joint(p, y->yaw, r_leg, apart, HIP * Q + sink / 2)};
    Joint arms[2] = {joint(p, y->yaw, l_arm, -24, SHOULDER * Q + sink),
                           joint(p, y->yaw, r_arm, 24, SHOULDER * Q + sink)};
    arms[0].left = 1;
    fix e[3], f[3];
    seen_from(&trunk, cam, e);
    seen_from(&neck, cam, f);

    /* far parts first, by the planes between them. An arm, and what it holds, stays past the
     * body's side (16 quarter dots out) however it swings: before all the rest, unless the eye
     * is out there too. The rest are one on another. */
    const int right = e[0] > 0;                      /* the eye is on that side */
    const int beside = size_of(e[0]) > 16 * Q;
    if (rides)                                       /* (horse.c puts these two behind the horse) */
        leg(&o, &legs[!right], cam);
    arm(&o, &arms[!right], cam, right ? other : item);
    if (!beside)
        arm(&o, &arms[right], cam, right ? item : other);
    const int under_neck = e[1] < (NECK - HIP) * Q, under_hip = e[1] < 0;
    if (under_neck)
        head(&o, &neck, f);
    for (int n = 0; n < 2; n++)
        if (n == under_hip)
            rides ? (void)0 : leg(&o, &legs[!right], cam), leg(&o, &legs[right], cam);
        else
            body(&o, &trunk, e);
    if (!under_neck)
        head(&o, &neck, f);
    if (beside)
        arm(&o, &arms[right], cam, right ? item : other);
    for (int i = 0; i < o.n && lean; i++) {
        RBox *const b = &out[i];
        const fix dx = b->x - p->x, dz = b->z - p->z, up = b->y - hip_y, on = fmul(dx, hs) + fmul(dz, hc), ac = fmul(dx, hc) - fmul(dz, hs);
        const fix on2 = fmul(on, lc) + fmul(up, ls), up2 = fmul(up, lc) - fmul(on, ls);
        b->x = p->x + fmul(ac, hc) + fmul(on2, hs), b->z = p->z - fmul(ac, hs) + fmul(on2, hc), b->y = hip_y + up2, b->tilt = (b->tilt - lean) & ANGLE_MASK;
    }
    return o.n;
}
