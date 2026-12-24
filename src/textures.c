#include "textures.h"
#include "assets.h"
#include "icons.h"
#include "sprites.h"
#include <string.h>

static const char MAGIC[16] = "TERRANE PICS 1\n";

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint16_t *place_of(int kind, const char *name)
{
    if (kind == PIC_BLOCK)
        for (int i = 0; i < TEX_COUNT; i++)
            if (!strcmp(TEX_NAMES[i], name))
                return TEX_PIXELS[i];
    if (kind == PIC_SPRITE)
        for (int i = 0; i < SPRITES; i++)
            if (!strcmp(SPRITE_NAMES[i], name))
                return SPRITE_PIXELS[i];
    if (kind == PIC_ITEM) {
        for (int i = 0; i < ICON_COUNT; i++)
            if (!strcmp(item_name(ITEM_FIRST + i), name))
                return ICON_PIXELS[i];
        if (!strcmp(name, "DOOR"))
            return ICON_PIXELS[ICON_COUNT];
    }
    return 0;
}

int textures_load(const uint8_t *buf, long len)
{
    if (len < PICS_HEAD || memcmp(buf, MAGIC, sizeof MAGIC))
        return -1;
    const uint32_t n = get32(buf + 16);
    if (n > 4096 || len != PICS_HEAD + (long)n * PIC_BYTES)
        return -1;
    uint32_t h = 2166136261u;
    for (long i = PICS_HEAD; i < len; i++)
        h = (h ^ buf[i]) * 16777619u;
    if (h != get32(buf + 20))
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
    return taken;
}
