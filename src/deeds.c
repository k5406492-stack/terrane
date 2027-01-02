#include "deeds.h"
#include <string.h>
#include "game.h"
#include "worldgen.h"
#include "ui.h"

#define LOOK_MS 500
#define WIDE_TILES 6             /* pieces of map of 512 x 512 blocks */
#define FAR_AWAY 1500            /* blocks from where the world began */

typedef struct { const char *name, *tells; int item; } Deed;
static const Deed ALL[DEEDS] = {
    [DEED_WOOD] = {"The First Log", "Break a log off a tree", ITEM_OF(B_LOG)},
    [DEED_BENCH] = {"A Place to Work", "Open a workbench", ITEM_OF(B_WORKBENCH)},
    [DEED_STONE] = {"Better Than Wood", "Make a stone pick", I_STONE_PICK},
    [DEED_OVEN] = {"Fire and Smoke", "Open a furnace", ITEM_OF(B_FURNACE)},
    [DEED_IRON] = {"Out of the Fire", "Smelt an iron ingot", I_IRON},
    [DEED_WORN] = {"Dressed for It", "Put on a piece of armour", I_ARMOUR + 1},
    [DEED_UMBRITE] = {"Deep Violet", "Find umbrite", I_UMBRITE},
    [DEED_CLAD] = {"Head to Toe", "Wear all four pieces of armour", I_ARMOUR + 9},
    [DEED_SLEEP] = {"A Good Night", "Sleep in a bed", I_BED},
    [DEED_BREAD] = {"Daily Bread", "Bake a loaf of bread", I_BREAD},
    [DEED_FISH] = {"Patience", "Catch a fish", I_FISH},
    [DEED_FRIEND] = {"A Friend for Life", "Win over an animal", I_BONES},
    [DEED_TRADE] = {"Fair Exchange", "Trade with a villager", I_CRYSTAL},
    [DEED_MILK] = {"Straight From the Cow", "Fill a bucket with milk", I_MILK_BUCKET},
    [DEED_GOLDEN] = {"A Golden Bite", "Eat a golden apple", I_GOLD_APPLE},
    [DEED_PIE] = {"Pumpkin Season", "Bake a pumpkin pie", I_PIE},
    [DEED_VILLAGE] = {"Good Neighbours", "Walk into a village", ITEM_OF(B_PLANKS)},
    [DEED_MAP] = {"Know Your Way", "Make a map", I_MAP},
    [DEED_BOAT] = {"Afloat", "Row a boat", I_BOAT},
    [DEED_CART] = {"On the Rails", "Ride in a cart", I_CART},
    [DEED_TREASURE] = {"The Cross on the Map", "Dig up a buried treasure", I_TREASURE_MAP},
    [DEED_WIDE] = {"The Wide World", "See six pieces of the map", I_COMPASS},
    [DEED_FAR] = {"Far From Home", "Go 1500 blocks from the start", I_COMPASS},
    [DEED_GLIDE] = {"Like a Bird", "Glide on wings", I_WINGS},
    [DEED_FOE] = {"Stand Your Ground", "Defeat a monster", I_STONE_SWORD},
    [DEED_SHIELD] = {"Behind the Boards", "Hold up a shield", I_SHIELD},
    [DEED_BOW] = {"Take Aim", "Draw a bow all the way", I_BOW},
    [DEED_RUNE] = {"The Rune Reader", "Put a rune on something", ITEM_OF(B_BOOKSHELF)},
    [DEED_BREW] = {"Bitter Medicine", "Brew a potion", I_POTION + BREW_HEALING},
    [DEED_HARD] = {"The Hard Way", "Defeat a monster on Hard", I_IRON_SWORD},
    [DEED_GRIM] = {"Tall and Grim", "Defeat a stonegrim", I_UMBRITE_SWORD},
    [DEED_HUNDRED] = {"One Hundred", "Defeat a hundred monsters", I_CROWN},
    [DEED_DEEPS] = {"Further Down", "Reach the Deeps", ITEM_OF(B_COBBLE)},
    [DEED_EMBER] = {"Through the Fire", "Go through a portal to the Ember", I_LIGHTER},
    [DEED_BARTER] = {"All That Glitters", "Give a tusker gold", I_GOLD},
    [DEED_ROD] = {"Lantern Hunter", "Take an ember rod", I_EMBER_ROD},
    [DEED_HOLLOW] = {"Another Sky", "Go through a rift to the Netherglow", ITEM_OF(B_RIFT_STONE)},
    [DEED_EYE] = {"It Looks Back", "Make an eye that finds the gate", I_EYE},
    [DEED_END] = {"The World's End", "Go through the gate", I_FRAME},
    [DEED_DRAGON] = {"Dragon Down", "Defeat the dragon", I_EGG},
    [DEED_HORSE] = {"Steady, Now", "Win a horse's trust", I_SADDLE},
    [DEED_LEAP] = {"Clear the Fence", "Leap on a horse", I_BARDING + 1},
    [DEED_STORM] = {"Too Close", "Be near where lightning strikes", I_COPPER},
    [DEED_LIGHTS] = {"Curtains of Light", "See the northern lights", I_GLOW_DUST},
    [DEED_RAID] = {"The Village Stands", "Win against a raid", I_CROSSBOW},
    [DEED_CHARM] = {"Not Today", "Be saved by a life charm", I_CHARM},
    [DEED_EMBERITE] = {"Forged in Fire", "Make something of emberite", I_FORGED + 3},
    [DEED_TRIDENT] = {"Three Points", "Hold a trident", I_TRIDENT},
    [DEED_CALLED] = {"What Have You Done", "Call the Blight", I_SKULL},
    [DEED_BLIGHT] = {"A Star in the Dust", "Defeat the Blight", I_STAR},
    [DEED_BEACON] = {"A Light in the Sky", "Light a beacon", I_BEACON},
    [DEED_PYRAMID] = {"Four Steps Up", "Light a beacon on a whole pyramid", ITEM_OF(B_GOLD_BLOCK)},
    [DEED_MANSION] = {"Uninvited", "Find the mansion in the dark woods", I_MANSION_MAP},
    [DEED_VAULT] = {"Turn of the Key", "Open a vault", I_KEY},
    [DEED_MACE] = {"From Above", "Strike with a mace after falling 10 blocks", I_MACE},
    [DEED_POT] = {"Put Back Together", "Make a pot of four sherds", I_SHERD},
    [DEED_HEART] = {"Knock on Wood", "Break a gnarl's heart while it hunts you", I_HEART},
    [DEED_HONEY] = {"Sweet and Golden", "Take honey from a nest or a hive", I_HONEY},
    [DEED_EGGS] = {"Small Steps", "See shellback eggs hatch", I_CLUTCH},
    [DEED_FROG] = {"Lunch", "See a frog eat a small slime", I_SLIMEBALL},
    [DEED_ROCKET] = {"Lift-Off", "Fly on wings with a rocket", I_ROCKET},
    [DEED_SPY] = {"From Afar", "Look through a spyglass", I_SPYGLASS},
    [DEED_BLUE] = {"Cool Shade", "Find the blue forest of the Ember", I_BLUE_FUNGUS},
    [DEED_WADER] = {"Hot Feet", "Ride a wader across the lava", I_FUNGUS_ROD},
};

const char *deed_group(int group)
{
    static const char *const NAMES[DEED_GROUPS] = {"First Steps", "Living Well", "Far and Wide", "In a Fight", "Other Worlds", "Wind and Weather", "Danger and Treasure", "Into the Wild"};
    return NAMES[group];
}
const char *deed_name(int deed) { return ALL[deed].name; }
const char *deed_tells(int deed) { return ALL[deed].tells; }
int deed_item(int deed) { return ALL[deed].item; }
int deed_done(const Game *g, int deed) { return (int)(g->deeds[deed >> 5] >> (deed & 31) & 1); }

int deeds_done(const Game *g)
{
    int n = 0;
    for (int i = 0; i < DEEDS; i++)
        n += deed_done(g, i);
    return n;
}

void deed_do(Game *g, int deed)
{
    if (g->mode != MODE_SURVIVAL || deed_done(g, deed))
        return;
    g->deeds[deed >> 5] |= 1u << (deed & 31), g->deed_new[deed >> 5] |= 1u << (deed & 31);
}

/* what you have and where you are */
static void look(Game *g)
{
    int worn = 0, runes = 0;
    for (int i = 0; i < ARMOUR_SLOTS; i++)
        worn += g->worn[i].count && item_armour(g->worn[i].item) > 0, runes |= g->worn[i].count && g->worn[i].enchant;
    for (int i = 0; i < BAG_SLOTS; i++) {
        const Slot *const s = &g->inv[i];
        if (!s->count)
            continue;
        const int it = s->item, potion = item_potion(it);
        runes |= s->enchant && !potion;
        if (item_matches(it, RG_ANY_LOG))
            deed_do(g, DEED_WOOD);
        else if (it == I_STONE_PICK)
            deed_do(g, DEED_STONE);
        else if (it == I_IRON)
            deed_do(g, DEED_IRON);
        else if (it == I_UMBRITE)
            deed_do(g, DEED_UMBRITE);
        else if (it == I_BREAD)
            deed_do(g, DEED_BREAD);
        else if (it == I_FISH || it == I_SALMON || it == I_PUFFER)
            deed_do(g, DEED_FISH);
        else if (it == I_MILK_BUCKET)
            deed_do(g, DEED_MILK);
        else if (it == I_PIE)
            deed_do(g, DEED_PIE);
        else if (it == I_MAP)
            deed_do(g, DEED_MAP);
        else if (it == I_EMBER_ROD)
            deed_do(g, DEED_ROD);
        else if (it == I_EYE)
            deed_do(g, DEED_EYE);
        else if (potion && item_brew(it) != BREW_WATER)
            deed_do(g, DEED_BREW);
    }
    if (runes)
        deed_do(g, DEED_RUNE);
    if (worn)
        deed_do(g, DEED_WORN);
    if (worn == ARMOUR_SLOTS)
        deed_do(g, DEED_CLAD);
    if (g->bag_open && g->bench)
        deed_do(g, DEED_BENCH);
    if (g->oven >= 0)
        deed_do(g, DEED_OVEN);
    if (g->sleep_ms > 0)
        deed_do(g, DEED_SLEEP);
    if (animals_kept(&g->animals))
        deed_do(g, DEED_FRIEND);
    if (g->heal_ms > 0)
        deed_do(g, DEED_GOLDEN);
    if (g->in_village)
        deed_do(g, DEED_VILLAGE);
    if (g->boats.riding >= 0)
        deed_do(g, DEED_BOAT);
    if (g->carts.riding >= 0)
        deed_do(g, DEED_CART);
    if (g->hunt.found)
        deed_do(g, DEED_TREASURE);
    if (g->explored.n >= WIDE_TILES)
        deed_do(g, DEED_WIDE);
    if (g->player.gliding)
        deed_do(g, DEED_GLIDE);
    if (game_held(g) == I_TRIDENT)
        deed_do(g, DEED_TRIDENT);
    if (game_guards(g))
        deed_do(g, DEED_SHIELD);
    if (g->slain >= 100)
        deed_do(g, DEED_HUNDRED);
    if (g->dragon.beaten)
        deed_do(g, DEED_DRAGON);
    if (g->folk.trades)
        deed_do(g, DEED_TRADE);
    const int dx = FLOOR(g->player.x) - FLOOR(g->spawn_x), dz = FLOOR(g->player.z) - FLOOR(g->spawn_z);
    switch (g->world.realm) {
    case REALM_SURFACE:
        if (dx > FAR_AWAY || dx < -FAR_AWAY || dz > FAR_AWAY || dz < -FAR_AWAY)
            deed_do(g, DEED_FAR);
        break;
    case REALM_DEEPS: deed_do(g, DEED_DEEPS); break;
    case REALM_EMBER:
        deed_do(g, DEED_EMBER);
        if (!g->world.hand_built && worldgen_ember_land(g->world.seed, FLOOR(g->player.x), FLOOR(g->player.z)) == EK_BLUE)
            deed_do(g, DEED_BLUE);
        break;
    case REALM_HOLLOW: deed_do(g, DEED_HOLLOW); break;
    case REALM_END: deed_do(g, DEED_END); break;
    }
}

void deeds_update(Game *g, int dt)
{
    if (g->mode != MODE_SURVIVAL || (g->deeds[0] == ~0u && g->deeds[1] == ~0u))
        return;                                 /* (all of them given: the benchmark) */
    g->deed_wait += dt;
    if (g->deed_wait >= LOOK_MS)
        g->deed_wait = 0, look(g);
    g->deed_ms = g->deed_ms > dt ? g->deed_ms - dt : 0;
    if (g->deed_ms)
        return;
    g->deed_on = 0;
    for (int i = 0; i < DEEDS && !g->deed_on; i++)
        if (g->deed_new[i >> 5] >> (i & 31) & 1)
            g->deed_on = 1 + i, g->deed_ms = DEED_SHOWN_MS, g->deed_new[i >> 5] &= ~(1u << (i & 31));
}

void deeds_catch_up(Game *g)
{
    look(g);
    g->deed_new[0] = g->deed_new[1] = 0;
}

uint32_t deeds_hud_key(const Game *g) { return (uint32_t)g->deed_on; }

void deeds_hud(const Game *g, uint16_t *fb)
{
    if (!g->deed_on)
        return;
    const char *const name = deed_name(g->deed_on - 1), *const top = "Advancement made!";
    const int a = draw_text_width(name, 1), b = draw_text_width(top, 1), w = (a > b ? a : b) + 32, x = SCREEN_W - w - 2;
    ui_tip(fb, x, 2, w, 26);
    draw_item(fb, deed_item(g->deed_on - 1), x + 5, 7);
    ui_text(fb, top, x + 26, 6, UI_HALF);
    ui_text(fb, name, x + 26, 17, UI_WHITE);
}
