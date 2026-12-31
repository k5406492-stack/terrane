#include "textures.h"
#include "assets.h"
#include "icons.h"
#include "sprites.h"
#include "animals.h"
#include "foes.h"
#include "creatures.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char MAGIC[16] = "TERRANE PICS 1\n";

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The same name, capitals or not (files made before the names had small letters have only capitals)? */
static int same(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const char x = a[i] >= 'a' && a[i] <= 'z' ? (char)(a[i] - 32) : a[i], y = b[i] >= 'a' && b[i] <= 'z' ? (char)(b[i] - 32) : b[i];
        if (x != y)
            return 0;
        if (!x)
            break;
    }
    return 1;
}

static uint16_t *place_of(int kind, const char *name)
{
    if (kind == PIC_BLOCK)
        for (int i = 0; i < TEX_COUNT; i++)
            if (same(TEX_NAMES[i], name, 32))
                return TEX_PIXELS[i];
    if (kind == PIC_SPRITE)
        for (int i = 0; i < SPRITES; i++)
            if (same(SPRITE_NAMES[i], name, 32))
                return SPRITE_PIXELS[i];
    if (kind == PIC_ITEM) {
        for (int i = 0; i < ICON_COUNT; i++)
            if (same(item_name(ICON_ITEM(i)), name, 32))
                return ICON_PIXELS[i];
        if (same(name, "DOOR", 32))
            return ICON_PIXELS[ICON_COUNT];
    }
    return 0;
}

/* ---- the creatures in it ---- */

const PicFace *pic_faces = OWN_FACES;
static void *kept_faces, *kept_parts, *kept_dots;
static PicModel *models;
static uint16_t of_animal[A_KINDS][PIC_LOOKS], of_foe[F_KINDS][PIC_LOOKS];     /* 0 none, else models[n - 1] */

_Static_assert(PIC_BOXES + 3 <= ANIMAL_BOXES && PIC_BOXES <= FOE_BOXES, "more boxes than there is room for");

static const PicModel *model_of(const uint16_t *looks, const uint8_t *own, int look)
{
    const int m = (unsigned)look < PIC_LOOKS && looks[look] ? looks[look] : looks[0];
    return m ? &models[m - 1] : &OWN_MODELS[((unsigned)look < PIC_LOOKS && own[look] ? own[look] : own[0]) - 1];
}
const PicModel *pic_animal(int kind, int look) { return model_of(of_animal[kind], OWN_OF_ANIMAL[kind], look); }
const PicModel *pic_animal_only(int kind, int look)
{
    return of_animal[kind][look] ? &models[of_animal[kind][look] - 1] : OWN_OF_ANIMAL[kind][look] ? &OWN_MODELS[OWN_OF_ANIMAL[kind][look] - 1] : 0;
}
const PicModel *pic_foe(int kind, int look) { return model_of(of_foe[kind], OWN_OF_FOE[kind], look); }
/* pic_foe, but the game's own if a pack's has too few boxes for who puts them together by number (dragon.c). */
const PicModel *pic_foe_of(int kind, int look, int boxes)
{
    const PicModel *const m = pic_foe(kind, look);
    return m->n >= boxes ? m : &OWN_MODELS[OWN_OF_FOE[kind][look] - 1];
}

void textures_drop_models(void)
{
    free(kept_faces), free(kept_parts), free(kept_dots), free(models);
    kept_faces = kept_parts = kept_dots = 0, models = 0, pic_faces = OWN_FACES;
    memset(of_animal, 0, sizeof of_animal), memset(of_foe, 0, sizeof of_foe);
}

static int get16(const uint8_t *p) { return p[0] | p[1] << 8; }

/* the place in of_animal or of_foe for a name like "WOLF" or "WOLF/1" */
static uint16_t *look_of(const char *name)
{
    const char *cut = strchr(name, '/');
    const size_t n = cut ? (size_t)(cut - name) : strlen(name);
    const int look = cut ? atoi(cut + 1) : 0;
    if (look < 0 || look >= PIC_LOOKS)
        return 0;
    for (int k = 0; k < A_KINDS + F_KINDS; k++) {
        const char *of = k < A_KINDS ? animal_name(k) : foe_name(k - A_KINDS);
        if (strlen(of) == n && same(of, name, n))
            return k < A_KINDS ? &of_animal[k][look] : &of_foe[k - A_KINDS][look];
    }
    return 0;
}

/* Check all of it, then (if keep) take it. How many creatures, or -1: something is wrong with it. */
static int load_models(const uint8_t *b, long len, int keep)
{
    if (len < 16)
        return -1;
    const uint32_t nf = get32(b), nm = get32(b + 4), np = get32(b + 8), nd = get32(b + 12);
    if (nf + OWN_FACE_COUNT >= PIC_NONE || nm > 1024 || np > 65536 || nd > (8u << 20) ||
        len != 16 + (long)nf * FACE_BYTES + (long)nm * MODEL_BYTES + (long)np * PART_BYTES + (long)nd)
        return -1;
    const uint8_t *faces = b + 16, *mods = faces + nf * FACE_BYTES, *parts = mods + nm * MODEL_BYTES, *dots = parts + np * PART_BYTES;
    for (uint32_t i = 0; i < nf; i++) {
        const uint8_t *f = faces + i * FACE_BYTES;
        const uint32_t at = get32(f + 8);
        if (!f[0] || !f[1] || f[2] > 5 || f[3] > 5 || f[0] > 1 << f[2] || f[1] > 1 << f[3] || !f[4] || f[4] > PIC_COLOURS ||
            (at & 1) || at > nd || nd - at < 2u * f[4] + (1u << (f[2] + f[3])))
            return -1;
        const uint8_t *px = dots + at + 2 * f[4];
        for (int k = 0; k < 1 << (f[2] + f[3]); k++)
            if (px[k] >= f[4])
                return -1;
    }
    for (uint32_t i = 0; i < np; i++)
        for (int k = 0; k < 6; k++) {
            const int f = get16(parts + i * PART_BYTES + 16 + 2 * k);
            if (f != PIC_NONE && (uint32_t)f >= nf)
                return -1;
        }
    for (uint32_t i = 0; i < nm; i++) {
        const uint8_t *m = mods + i * MODEL_BYTES;
        const uint32_t first = get32(m + 36);
        if (m[31] || !m[32] || m[32] > PIC_BOXES || first > np || np - first < m[32])
            return -1;
    }
    if (!keep || !nm)
        return (int)nm;
    textures_drop_models();
    PicFace *fc = kept_faces = malloc((OWN_FACE_COUNT + nf) * sizeof *fc);
    PicPart *pt = kept_parts = malloc((np + 1) * sizeof *pt);
    uint8_t *dt = kept_dots = malloc(nd + 1);
    models = malloc(nm * sizeof *models);
    if (!fc || !pt || !dt || !models) {
        textures_drop_models();
        return 0;                    /* no room for them: the game's own stay */
    }
    memcpy(dt, dots, nd);
    memcpy(fc, OWN_FACES, sizeof OWN_FACES);
    for (uint32_t i = 0; i < nf; i++) {
        const uint8_t *f = faces + i * FACE_BYTES;
        uint8_t *at = dt + get32(f + 8);
        fc[OWN_FACE_COUNT + i] = (PicFace){f[0], f[1], f[2], f[3], f[4], f[5], (uint16_t)get16(f + 6), (const uint16_t *)(const void *)at, at + 2 * f[4]};
    }
    for (uint32_t i = 0; i < np; i++) {
        const uint8_t *p = parts + i * PART_BYTES;
        int16_t v[7];
        for (int k = 0; k < 7; k++)
            v[k] = (int16_t)get16(p + 2 * k);
        pt[i] = (PicPart){v[0], v[1], v[2], v[3], v[4], v[5], v[6], p[14], p[15], {0}};
        for (int k = 0; k < 6; k++) {
            const int f = get16(p + 16 + 2 * k);
            pt[i].face[k] = (uint16_t)(f == PIC_NONE ? PIC_NONE : OWN_FACE_COUNT + f);
        }
    }
    pic_faces = fc;
    int taken = 0;
    for (uint32_t i = 0; i < nm; i++) {
        const uint8_t *m = mods + i * MODEL_BYTES;
        models[i] = (PicModel){pt + get32(m + 36), m[32], m[33], m[34], (int8_t)m[35]};
        uint16_t *to = look_of((const char *)m);
        if (to)
            *to = (uint16_t)(i + 1), taken++;
    }
    return taken;
}

int textures_load(const uint8_t *buf, long len)
{
    if (len < PICS_HEAD || memcmp(buf, MAGIC, 13) || (buf[13] != '1' && buf[13] != '2') || buf[14] != '\n' || buf[15])
        return -1;
    const int more = buf[13] == '2';
    const uint32_t n = get32(buf + 16);
    const long pics = PICS_HEAD + (n > 4096 ? 0 : (long)n * PIC_BYTES);
    if (n > 4096 || (more ? len < pics : len != pics))
        return -1;
    uint32_t h = 2166136261u;
    for (long i = PICS_HEAD; i < len; i++)
        h = (h ^ buf[i]) * 16777619u;
    if (h != get32(buf + 20) || (more && load_models(buf + pics, len - pics, 0) < 0))
        return -1;
    int taken = 0;
    for (uint32_t k = 0; k < n; k++) {
        const uint8_t *p = buf + PICS_HEAD + k * PIC_BYTES;
        char name[32];
        memcpy(name, p + 1, 31), name[31] = 0;
        uint16_t *to = place_of(p[0], name);
        if (!to)
            continue;
        for (int i = 0; i < 256; i++)
            to[i] = (uint16_t)(p[32 + 2 * i] | p[33 + 2 * i] << 8);
        taken++;
    }
    return taken + (more ? load_models(buf + pics, len - pics, 1) : 0);
}
