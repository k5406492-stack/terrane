#include "runes.h"
#include <string.h>

int enchant_most(int kind) { return kind == E_SILK || kind == E_MEND ? 1 : 3; }

int enchant_fits(int item, int kind)
{
    int level;
    const int tool = item_tool(item, &level), dig = tool == TOOL_PICK || tool == TOOL_AXE || tool == TOOL_SPADE;
    const int bow = item == I_BOW || item == I_CROSSBOW || item == I_LOADED || item == I_ROCKET_BOW, trident = item == I_TRIDENT;
    if (item == I_BOOK || item == I_RUNE_BOOK)
        return kind > E_NONE && kind < ENCHANTS;
    switch (kind) {
    case E_SWIFT: return dig || (bow && item != I_BOW);
    case E_LASTING: case E_MEND: return item_life(item) > 0;
    case E_PLENTY: return dig || tool == TOOL_SWORD;
    case E_KEEN: return tool == TOOL_SWORD || tool == TOOL_AXE || bow || trident;
    case E_WARDING: return item_worn(item) && item != I_SHIELD && item != I_CHARM;
    case E_FORCE: return tool == TOOL_SWORD || bow;
    case E_SILK: return dig;
    case E_SOFT: return item_worn(item) == 4;
    case E_LOYAL: return trident;
    case E_HUSH: return item_worn(item) == 3;
    default: return 0;
    }
}

/* two that don't go together: all of it whole, or more of it */
static int clash(uint32_t e, int kind)
{
    return (kind == E_SILK && enchant_level(e, E_PLENTY)) || (kind == E_PLENTY && enchant_level(e, E_SILK));
}

int enchant_valid(int item, uint32_t e)
{
    if (item_potion(item))
        return e < 4 && brew_can(item_brew(item), (int)e);
    if (item_tagged(item))
        return e < (item == I_VASE ? 65536u : 32768u);
    if (e >> 2 * (ENCHANTS - 1))
        return 0;
    for (int k = 1; k < ENCHANTS; k++) {
        const int level = enchant_level(e, k);
        if (level && (level > enchant_most(k) || !enchant_fits(item, k) || clash(e, k)))
            return 0;
    }
    return 1;
}

const char *enchant_name(uint32_t e)
{
    static const char *const N[ENCHANTS][3] = {
        {"", "", ""}, {"Swift I", "Swift II", "Swift III"}, {"Lasting I", "Lasting II", "Lasting III"},
        {"Plenty I", "Plenty II", "Plenty III"}, {"Keen I", "Keen II", "Keen III"},
        {"Warding I", "Warding II", "Warding III"}, {"Force I", "Force II", "Force III"},
        {"Silk", "", ""}, {"Mending", "", ""}, {"Soft Fall I", "Soft Fall II", "Soft Fall III"},
        {"Loyal I", "Loyal II", "Loyal III"}, {"Swift Sneak I", "Swift Sneak II", "Swift Sneak III"}};
    for (int k = 1; k < ENCHANTS; k++)
        if (enchant_level(e, k))
            return N[k][enchant_level(e, k) - 1];
    return "";
}

const char *enchant_tells(int kind)
{
    static const char *const T[ENCHANTS] = {"", "digs quicker", "wears more slowly", "leaves more", "strikes harder", "takes off blows",
                                           "throws them back", "leaves the block whole", "experience mends it", "falls hurt less", "comes back to you", "sneaks quicker"};
    return kind > E_NONE && kind < ENCHANTS ? T[kind] : "";
}

int item_mender(int item)
{
    static const Item WORN[4] = {I_LEATHER, I_COPPER, I_IRON, I_UMBRITE};
    int level;
    if (item_tool(item, &level))
        return level == 1 ? RG_ANY_PLANKS : level == 2 ? B_COBBLE : level == 3 ? I_IRON : level == 4 ? I_UMBRITE : I_EMBERITE;
    if (item >= I_ARMOUR && item < I_ARMOUR + 16)
        return WORN[(item - I_ARMOUR) / 4];
    if (item >= I_CLAD && item < I_CLAD + 4)
        return I_EMBERITE;
    return item == I_GOLD_HELM ? I_GOLD : item == I_WINGS ? I_MEMBRANE : item == I_SHIELD ? RG_ANY_PLANKS : 0;
}

uint32_t runes_join(int item, uint32_t a, uint32_t b, int *cost)
{
    uint32_t e = a;
    for (int k = 1; k < ENCHANTS; k++) {
        const int new = enchant_level(b, k), had = enchant_level(e, k);
        if (!new || !enchant_fits(item, k) || clash(e, k))
            continue;
        int to = new == had ? new + 1 : new > had ? new : had;
        to = to > enchant_most(k) ? enchant_most(k) : to;
        if (to == had)
            continue;
        e = (e & ~ENCHANT(k, 3)) | ENCHANT(k, to);
        *cost += to * (k == E_SILK || k == E_MEND ? 4 : k == E_PLENTY || k == E_SOFT || k == E_FORCE || k == E_LOYAL || k == E_HUSH ? 2 : 1);
    }
    return e;
}

int anvil_makes(const Slot *a, const Slot *b, Slot *out, int *levels, int *uses)
{
    memset(out, 0, sizeof *out);
    *levels = 0, *uses = 1;
    if (!a->count || !b->count || a->count > 1)
        return 0;
    const int life = item_life(a->item), book = b->item == I_RUNE_BOOK, mender = item_mender(a->item);
    *out = *a;
    if (b->item == I_EMBERITE && item_forged(a->item)) {    /* (with a pattern: bag.c) runes, wear and all */
        out->item = (Item)item_forged(a->item);
        return 1;
    }
    if (b->item == a->item && life) {                       /* two of a kind: what is left of both, and a little */
        const int left = 2 * life - a->wear - b->wear + life * 12 / 100;
        out->wear = (uint16_t)(left >= life ? 0 : life - left);
        *levels = a->wear ? 2 : 0;
    } else if (life && a->wear && mender && item_matches(b->item, mender)) {     /* a quarter each */
        int wear = a->wear, n = 0;
        while (wear > 0 && n < b->count && n < 4)
            wear -= life / 4 > 0 ? life / 4 : 1, n++;
        out->wear = (uint16_t)(wear > 0 ? wear : 0);
        *levels = *uses = n;
        return 1;
    } else if (!book || !(life || a->item == I_RUNE_BOOK)) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    out->enchant = runes_join(a->item, a->enchant, b->enchant, levels);
    if (!*levels) {                                         /* it would be as it was */
        memset(out, 0, sizeof *out);
        return 0;
    }
    *levels = *levels > ANVIL_MOST ? ANVIL_MOST : *levels;
    return 1;
}

static uint32_t next(uint32_t *h)
{
    uint32_t v = *h += 0x9E3779B9u;
    v ^= v >> 16, v *= 0x7FEB352Du, v ^= v >> 15, v *= 0x846CA68Bu, v ^= v >> 16;
    return v;
}

uint32_t runes_roll(int item, int power, int treasure, uint32_t rnd, uint32_t *first)
{
    static const uint8_t OFTEN[ENCHANTS] = {0, 10, 5, 3, 10, 10, 5, 2, 3, 5, 8, 0};
    uint32_t e = 0;
    if (first)
        *first = 0;
    for (int left = power, n = 0; n < 5; n++, left /= 2) {
        int sum = 0, k;
        for (k = 1; k < ENCHANTS; k++)
            if (enchant_fits(item, k) && !enchant_level(e, k) && !clash(e, k) && (k != E_MEND || treasure) && (k != E_SILK || power >= 9))
                sum += OFTEN[k];
        if (!sum || (n && (int)(next(&rnd) % 50u) > left))   /* the more it asks for, the more there are */
            break;
        int at = (int)(next(&rnd) % (uint32_t)sum);
        for (k = 1; k < ENCHANTS; k++)
            if (enchant_fits(item, k) && !enchant_level(e, k) && !clash(e, k) && (k != E_MEND || treasure) && (k != E_SILK || power >= 9) &&
                (at -= OFTEN[k]) < 0)
                break;
        int level = power < 9 ? 1 : power < 20 ? 2 : 3;
        level = level > enchant_most(k) ? enchant_most(k) : level;
        e |= ENCHANT(k, level);
        if (first && !n)
            *first = e;
    }
    return e;
}

int item_whole(int block)
{
    if (IN_RANGE(block, S_CORAL, CORALS))
        return I_CORAL + block - S_CORAL;
    switch (block) {
    case B_CAGE: case B_WHEAT: case B_BERRY_BUSH: case B_REEDS: case B_FURNACE_LIT: case B_LAMP_LIT: case B_PATH: case B_DOOR: case B_CHEST: return 0;
    default: break;
    }
    if (block == S_SENSOR || block == S_SENSOR + 1)
        return I_SENSOR;
    if (shape_gnarl((Block)block))
        return I_HEART;
    if (shape_hive((Block)block))
        return hive_wild((Block)block) ? I_NEST : I_HIVE;
    if (shape_clutch((Block)block))
        return I_CLUTCH;
    if (shape_cluster((Block)block))
        return I_CLUSTER;
    return block < B_COUNT && !block_liquid((Block)block) && item_valid(ITEM_OF(block)) && item_is_block(ITEM_OF(block)) ? ITEM_OF(block) : 0;
}
