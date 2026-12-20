// Hyrule Warriors: Definitive Edition zmha.bin. No checksum: values are plain little-endian
// numbers at fixed offsets. The u32 at 0x0C is the file's own size (252,132 bytes on a 1.0.x save).
// Offsets are facts taken from the EdiZon config by borntohonk, loganavatar and WilHiteWarrior
// (WerWolv/EdiZon_CheatsConfigsAndScripts, Configs/0100AE00096EA000.json) and checked against a
// finished save from Viren070/NX_Saves. That config's "UNIDENTIFIED" material slots overlap named
// ones or are unknown, so they're left out. Ganon and Cucco are off even in a finished save
// (they're only playable in special modes), so they can't be turned on here. Food and gratitude
// crystals stay at 99 or below unless the save already holds more; the config allows 255, but
// nothing confirms the game accepts more than 99.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HW_SIZE_OFF  0x0C
#define O_RUPEES     0x02B8
#define O_FOOD       0x2620
#define NFOOD        114
#define NCRYSTAL     15
#define O_CHAR       0x33084
#define CHAR_STRIDE  0x30
#define C_LEVEL      0x10
#define RUPEE_MAX    9999999
#define MAT_MAX      999
#define FOOD_MAX     99
#define HW_MIN_SIZE  (O_CHAR + 31 * CHAR_STRIDE)

typedef struct { u16 off; u8 tier; const char *name; } Mat;

static const Mat MATS[] = {
    { 0x1AFE, 0, "Metal Plate" },
    { 0x1B00, 0, "Monster Tooth" },
    { 0x1B02, 0, "Old Rag" },
    { 0x1B04, 0, "Soldier's Uniform" },
    { 0x1B06, 0, "Rock" },
    { 0x1B08, 0, "Aeralfos Leather" },
    { 0x1B0A, 0, "Fiery Aeralfos Leather" },
    { 0x1B0C, 0, "Gibdo Bandage" },
    { 0x1B0E, 0, "ReDead Bandage" },
    { 0x1B10, 0, "Lizalfos Scale" },
    { 0x1B12, 0, "Dinolfos Fang" },
    { 0x1B14, 0, "Moblin Flank" },
    { 0x1B16, 0, "Shield Moblin Helmet" },
    { 0x1B18, 0, "Piece of Darknut Armor" },
    { 0x1B1A, 0, "Stalmaster Wrist Bone" },
    { 0x1B1C, 0, "Big Poe Necklace" },
    { 0x1B1E, 0, "Essence of Icy Big Poe" },
    { 0x1B20, 0, "Hylian Captain Gauntlet" },
    { 0x1B22, 0, "Goron Armor Breastplate" },
    { 0x1B24, 1, "Ganon's Mane" },
    { 0x1B26, 1, "King Dodongo's Claws" },
    { 0x1B28, 1, "Gohma's Acid" },
    { 0x1B2A, 1, "Manhandla's Toxic Dust" },
    { 0x1B2C, 1, "Argorok's Embers" },
    { 0x1B2E, 1, "The Imprisoned's Scales" },
    { 0x1B30, 1, "Cia's Bracelet" },
    { 0x1B32, 1, "Volga's Helmet" },
    { 0x1B34, 1, "Wizzro's Robe" },
    { 0x1B36, 1, "Link's Boots" },
    { 0x1B38, 1, "Lana's Hair Clip" },
    { 0x1B3A, 1, "Zelda's Brooch" },
    { 0x1B3C, 1, "Impa's Hair Band" },
    { 0x1B3E, 1, "Ganondorf's Gauntlet" },
    { 0x1B40, 1, "Sheik's Kunai" },
    { 0x1B42, 1, "Darunia's Spikes" },
    { 0x1B44, 1, "Ruto's Earrings" },
    { 0x1B46, 1, "Agitha's Basket" },
    { 0x1B48, 1, "Midna's Hair" },
    { 0x1B4A, 1, "Fi's Heels" },
    { 0x1B4C, 1, "Ghirahim's Sash" },
    { 0x1B4E, 1, "Zant's Magic Gem" },
    { 0x1B50, 1, "Round Aeralfos Shield" },
    { 0x1B52, 1, "Fiery Aeralfos Wing" },
    { 0x1B54, 1, "Heavy Gibdo Sword" },
    { 0x1B56, 1, "ReDead Knight Ashes" },
    { 0x1B58, 1, "Lizalfos Gauntlet" },
    { 0x1B5A, 1, "Dinolfos Arm Guard" },
    { 0x1B5C, 1, "Moblin Spear" },
    { 0x1B5E, 1, "Metal Moblin Shield" },
    { 0x1B60, 1, "Large Darknut Sword" },
    { 0x1B62, 1, "Stalmaster's Skull" },
    { 0x1B64, 1, "Big Poe's Lantern" },
    { 0x1B66, 1, "Icy Big Poe's Talisman" },
    { 0x1B68, 1, "Holy Hylian Shield" },
    { 0x1B6A, 1, "Thick Goron Helmet" },
    { 0x1B6C, 2, "Ganon's Fang" },
    { 0x1B6E, 2, "King Dodongo's Crystal" },
    { 0x1B70, 2, "Gohma's Lens" },
    { 0x1B72, 2, "Manhandla's Sapling" },
    { 0x1B74, 2, "Argorok's Stone" },
    { 0x1B76, 2, "The Imprisoned's Pillar" },
    { 0x1B78, 2, "Cia's Staff" },
    { 0x1B7A, 2, "Volga's Dragon Spear" },
    { 0x1B7C, 2, "Wizzro's Ring" },
    { 0x1B7E, 2, "Link's Scarf" },
    { 0x1B80, 2, "Lana's Cloak" },
    { 0x1B82, 2, "Zelda's Tiara" },
    { 0x1B84, 2, "Impa's Breastplate" },
    { 0x1B86, 2, "Ganondorf's Jewel" },
    { 0x1B88, 2, "Sheik's Turban" },
    { 0x1B8A, 2, "Darunia's Bracelet" },
    { 0x1B8C, 2, "Ruto's Scale" },
    { 0x1B8E, 2, "Agitha's Pendant" },
    { 0x1B90, 2, "Midna's Fused Shadow" },
    { 0x1B92, 2, "Fi's Crystal" },
    { 0x1B94, 2, "Ghirahim's Cape" },
    { 0x1B96, 2, "Zant's Helmet" },
    { 0x1B98, 0, "Big Blin Hide" },
    { 0x1B9A, 0, "Stone Blin Buckler" },
    { 0x1B9C, 0, "Monster Horn" },
    { 0x1B9E, 1, "Big Blin Club" },
    { 0x1BA0, 1, "Stone Blin Helmet" },
    { 0x1BA2, 1, "Helmaroc Plume" },
    { 0x1BA4, 1, "Phantom Ganon's Cape" },
    { 0x1BA6, 1, "Twili Midna's Hairpin" },
    { 0x1BA8, 1, "Young Link's Boots" },
    { 0x1BAA, 1, "Tingle's Map" },
    { 0x1BAC, 1, "Linkle's Boots" },
    { 0x1BAE, 1, "Skull Kid's Hat" },
    { 0x1BB0, 1, "Pirate's Charm" },
    { 0x1BB2, 1, "Tetra's Sandals" },
    { 0x1BB4, 1, "King Daphnes' Robe" },
    { 0x1BB6, 2, "Helmaroc King's Mask" },
    { 0x1BB8, 2, "Phantom Ganon's Sword" },
    { 0x1BBA, 2, "Twili Midna's Robe" },
    { 0x1BBC, 2, "Keaton Mask" },
    { 0x1BBE, 2, "Tingle's Watch" },
    { 0x1BC0, 2, "Linkle's Compass" },
    { 0x1BC2, 2, "Majora's Mask" },
    { 0x1BC4, 2, "Island Outfit" },
    { 0x1BC6, 2, "Tetra's Bandana" },
    { 0x1BC8, 2, "King Daphnes' Crown" },
};
static const char *const FOOD[] = {
    "Weird Egg",
    "Tasty Weird Egg",
    "Delicious Weird Egg",
    "Lon Lon Milk",
    "Tasty Lon Lon Milk",
    "Delicious Lon Lon Milk",
    "Odd Mushroom",
    "Tasty Odd Mushroom",
    "Delicious Odd Mushroom",
    "Deku Nut",
    "Tasty Deku Nut",
    "Delicious Deku Nut",
    "Magic Beans",
    "Tasty Magic Beans",
    "Delicious Magic Beans",
    "Pumpkin Soup",
    "Tasty Pumpkin Soup",
    "Delicious Pumpkin Soup",
    "Sacred Water",
    "Tasty Sacred Water",
    "Delicious Sacred Water",
    "Life Tree Fruit",
    "Tasty Life Tree Fruit",
    "Delicious Life Tree Fruit",
    "Light Fruit",
    "Tasty Light Fruit",
    "Delicious Light Fruit",
    "Stamina Fruit",
    "Tasty Stamina Fruit",
    "Delicious Stamina Fruit",
    "Water Fruit",
    "Tasty Water Fruit",
    "Delicious Water Fruit",
    "Mushroom Spores",
    "Tasty Mushroom Spores",
    "Delicious Mushroom Spores",
    "All-Purpose Bait",
    "Tasty All-Purpose Bait",
    "Delicious All-Purpose Bait",
    "Elixir Soup",
    "Tasty Elixir Soup",
    "Delicious Elixir Soup",
    "Hyoi Pear",
    "Tasty Hyoi Pear",
    "Delicious Hyoi Pear",
    "Ordon Goat Cheese",
    "Tasty Ordon Goat Cheese",
    "Delicious Ordon Goat Cheese",
    "Great Fairy's Tears",
    "Tasty Great Fairy's Tears",
    "Delicious Great Fairy's Tears",
    "Greengill",
    "Tasty Greengill",
    "Delicious Greengill",
    "Ordon Catfish",
    "Tasty Ordon Catfish",
    "Delicious Ordon Catfish",
    "Hyrule Bass",
    "Tasty Hyrule Bass",
    "Delicious Hyrule Bass",
    "Hylian Pike",
    "Tasty Hylian Pike",
    "Delicious Hylian Pike",
    "Reekfish",
    "Tasty Reekfish",
    "Delicious Reekfish",
    "Hylian Loach",
    "Tasty Hylian Loach",
    "Delicious Hylian Loach",
    "Skullfish",
    "Tasty Skullfish",
    "Delicious Skullfish",
    "Bombfish",
    "Tasty Bombfish",
    "Delicious Bombfish",
    "Chu Jelly",
    "Tasty Chu Jelly",
    "Delicious Chu Jelly",
    "Bee Larvae",
    "Tasty Bee Larvae",
    "Delicious Bee Larvae",
    "Chateau Romani",
    "Tasty Chateau Romani",
    "Delicious Chateau Romani",
    "Bottled Water",
    "Tasty Bottled Water",
    "Delicious Bottled Water",
    "Hot Spring Water",
    "Tasty Hot Spring Water",
    "Delicious Hot Spring Water",
    "Rock Sirloin",
    "Tasty Rock Sirloin",
    "Delicious Rock Sirloin",
    "Meat",
    "Tasty Meat",
    "Delicious Meat",
    "Carrot",
    "Tasty Carrot",
    "Delicious Carrot",
    "Ember Seeds",
    "Tasty Ember Seeds",
    "Delicious Ember Seeds",
    "Scent Seeds",
    "Tasty Scent Seeds",
    "Delicious Scent Seeds",
    "Pegasus Seeds",
    "Tasty Pegasus Seeds",
    "Delicious Pegasus Seeds",
    "Gale Seeds",
    "Tasty Gale Seeds",
    "Delicious Gale Seeds",
    "Mystery Seeds",
    "Tasty Mystery Seeds",
    "Delicious Mystery Seeds",
    "Bronze Gratitude Crystal (Fire)",
    "Silver Gratitude Crystal (Fire)",
    "Gold Gratitude Crystal (Fire)",
    "Bronze Gratitude Crystal (Water)",
    "Silver Gratitude Crystal (Water)",
    "Gold Gratitude Crystal (Water)",
    "Bronze Gratitude Crystal (Lightning)",
    "Silver Gratitude Crystal (Lightning)",
    "Gold Gratitude Crystal (Lightning)",
    "Bronze Gratitude Crystal (Light)",
    "Silver Gratitude Crystal (Light)",
    "Gold Gratitude Crystal (Light)",
    "Bronze Gratitude Crystal (Dark)",
    "Silver Gratitude Crystal (Dark)",
    "Gold Gratitude Crystal (Dark)",
};
static const char *const CHARS[] = {
    "Link",
    "Zelda",
    "Sheik",
    "Impa",
    "Ganondorf",
    "Darunia",
    "Ruto",
    "Agitha",
    "Midna",
    "Fi",
    "Ghirahim",
    "Zant",
    "Lana",
    "Cia",
    "Volga",
    "Wizzro",
    "Twili Midna",
    "Young Link",
    "Tingle",
    "Ganon",
    "Cucco",
    "Linkle",
    "Skull Kid",
    "Toon Link",
    "Tetra",
    "King Daphnes",
    "Medli",
    "Marin",
    "Toon Zelda",
    "Ravio",
    "Yuga",
};

#define NMATS  ((int)(sizeof(MATS) / sizeof(*MATS)))
#define NCHARS ((int)(sizeof(CHARS) / sizeof(*CHARS)))
_Static_assert(sizeof(FOOD) / sizeof(*FOOD) == NFOOD + NCRYSTAL, "food table");
_Static_assert(sizeof(CHARS) / sizeof(*CHARS) == 31, "character table");

enum { G_RUPEES, G_BRONZE, G_SILVER, G_GOLD, G_FOOD, G_CRYSTAL, G_CHARS, G_LEVELS, NGROUPS };

static bool locked_char(int i) { return !strcmp(CHARS[i], "Ganon") || !strcmp(CHARS[i], "Cucco"); }

static bool hwde_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size < HW_MIN_SIZE || size > 0x100000 || le32(b + HW_SIZE_OFF) != size) {
        snprintf(err, errsz, "This zmha.bin isn't the size the editor knows (it should say its own size at 0x0C).");
        return false;
    }
    for (int i = 0; i < NCHARS; i++)
        if (b[O_CHAR + i * CHAR_STRIDE] > 1) {
            snprintf(err, errsz, "The character list isn't where the editor expects it in this zmha.bin.");
            return false;
        }
    return true;
}

/* Max raised to the current value, so a save that already holds more isn't cut down. */
static void count(Field *x, const char *label, const char *id, s64 v, s64 max)
{
    field_int(x, label, id, v, 0, v > max ? v : max, true);
}

static int hwde_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (size < HW_MIN_SIZE) return 0;
    int cap = g == G_RUPEES ? 1 : g <= G_GOLD ? NMATS : g == G_FOOD ? NFOOD : g == G_CRYSTAL ? NCRYSTAL : NCHARS;
    Field *f = fields_alloc(cap);
    if (!f) return -1;
    int n = 0;
    char id[16];
    if (g == G_RUPEES) {
        count(&f[n++], "Rupees", "r0", le32(b + O_RUPEES), RUPEE_MAX);
    } else if (g <= G_GOLD) {
        for (int i = 0; i < NMATS; i++) {
            if (MATS[i].tier != g - G_BRONZE) continue;
            snprintf(id, sizeof(id), "m%d", i);
            count(&f[n++], MATS[i].name, id, le16(b + MATS[i].off), MAT_MAX);
        }
    } else if (g == G_FOOD || g == G_CRYSTAL) {
        int first = g == G_FOOD ? 0 : NFOOD, last = g == G_FOOD ? NFOOD : NFOOD + NCRYSTAL;
        for (int i = first; i < last; i++) {
            snprintf(id, sizeof(id), "f%d", i);
            count(&f[n++], FOOD[i], id, b[O_FOOD + i], FOOD_MAX);
        }
    } else if (g == G_CHARS) {
        for (int i = 0; i < NCHARS; i++) {
            if (locked_char(i)) continue;
            Field *x = &f[n++];
            snprintf(id, sizeof(id), "c%d", i);
            field_int(x, CHARS[i], id, 0, 0, 1, true);
            if (b[O_CHAR + i * CHAR_STRIDE]) {
                x->kind = FIELD_TEXT;
                x->bulk = false;
                snprintf(x->text, sizeof(x->text), "Unlocked");
            } else {
                x->kind = FIELD_BOOL;
            }
        }
    } else if (g == G_LEVELS) {
        for (int i = 0; i < NCHARS; i++) {
            if (locked_char(i)) continue;
            u8 v = b[O_CHAR + i * CHAR_STRIDE + C_LEVEL];
            snprintf(id, sizeof(id), "l%d", i);
            /* Not part of Unlock all: a level with no matching experience is the game's call. */
            field_int(&f[n++], CHARS[i], id, v, v < 1 ? v : 1, 255, false);
        }
    }
    if (n == 0) { free(f); return 0; }
    *out = f;
    return n;
}

/* "x123" -> 123 if the letter matches and the number is below lim, else -1. */
static int id_index(const char *id, char letter, int lim)
{
    if (id[0] != letter || id[1] < '0' || id[1] > '9') return -1;
    int v = 0;
    for (const char *p = id + 1; *p; p++) {
        if (*p < '0' || *p > '9' || v > 100000) return -1;
        v = v * 10 + (*p - '0');
    }
    return v < lim ? v : -1;
}

static void hwde_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size < HW_MIN_SIZE) return;
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || (x->kind != FIELD_INT && x->kind != FIELD_BOOL) || x->value < x->min || x->value > x->max || x->value < 0)
            continue;
        int i;
        if (g == G_RUPEES && !strcmp(x->id, "r0")) {
            if (x->value <= 0x7FFFFFFF) put32(b + O_RUPEES, (u32)x->value);
        } else if (g >= G_BRONZE && g <= G_GOLD && (i = id_index(x->id, 'm', NMATS)) >= 0 && MATS[i].tier == g - G_BRONZE) {
            if (x->value <= 0xFFFF) put16(b + MATS[i].off, (u16)x->value);
        } else if ((g == G_FOOD || g == G_CRYSTAL) && (i = id_index(x->id, 'f', NFOOD + NCRYSTAL)) >= 0 &&
                   (g == G_FOOD) == (i < NFOOD)) {
            if (x->value <= 0xFF) b[O_FOOD + i] = (u8)x->value;
        } else if (g == G_CHARS && (i = id_index(x->id, 'c', NCHARS)) >= 0 && !locked_char(i)) {
            if (x->kind == FIELD_BOOL && x->value == 1) b[O_CHAR + i * CHAR_STRIDE] = 1;
        } else if (g == G_LEVELS && (i = id_index(x->id, 'l', NCHARS)) >= 0 && !locked_char(i)) {
            if (x->value >= 1 && x->value <= 255) b[O_CHAR + i * CHAR_STRIDE + C_LEVEL] = (u8)x->value;
        }
    }
}

static const char *const HWDE_GROUPS[] = { "Rupees", "Bronze materials", "Silver materials", "Gold materials",
                                           "Food", "Gratitude crystals", "Characters", "Character levels" };
_Static_assert(sizeof(HWDE_GROUPS) / sizeof(*HWDE_GROUPS) == NGROUPS, "groups");

const GameMod MOD_HWDE = { "Hyrule Warriors: Definitive Edition", NGROUPS, HWDE_GROUPS, hwde_check, hwde_fields, hwde_apply,
                           "Max all",
                           "zmha.bin has no checksum. Weapons, maps and Gold Skulltulas aren't editable yet: "
                           "nobody has published where they are.", NULL, NULL };
