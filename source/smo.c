#include "smo.h"
#include "hexedit.h"
#include "saves.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *id, *label; } Item;

/* From EdiZon_CheatsConfigsAndScripts Configs/0100000000010000.json (the "Mario Cook" cap
 * entry there points at "Mario", so it's left out). Names already in a save are shown too. */
static const Item CLOTHES[] = {
    { "Mario", "Mario" }, { "Mario64", "Mario 64" }, { "Mario64Metal", "Mario 64 Metal" },
    { "MarioAloha", "Mario Aloha" }, { "MarioArmor", "Mario Armor" }, { "MarioBone", "Mario Bone" },
    { "MarioClown", "Mario Clown" }, { "MarioColorClassic", "Mario Color Classic" },
    { "MarioColorGold", "Mario Color Gold" }, { "MarioColorLuigi", "Mario Color Luigi" },
    { "MarioColorWaluigi", "Mario Color Waluigi" }, { "MarioColorWario", "Mario Color Wario" },
    { "MarioCook", "Mario Cook" }, { "MarioDiddyKong", "Mario Diddy Kong" }, { "MarioDoctor", "Mario Doctor" },
    { "MarioExplorer", "Mario Explorer" }, { "MarioFootball", "Mario Football" }, { "MarioGolf", "Mario Golf" },
    { "MarioGunman", "Mario Gunman" }, { "MarioHakama", "Mario Hakama" }, { "MarioHappi", "Mario Happi" },
    { "MarioKing", "Mario King" }, { "MarioKoopa", "Mario Koopa" }, { "MarioMaker", "Mario Maker" },
    { "MarioMechanic", "Mario Mechanic" }, { "MarioNew3DS", "Mario New 3DS" }, { "MarioPainter", "Mario Painter" },
    { "MarioPeach", "Mario Peach" }, { "MarioPilot", "Mario Pilot" }, { "MarioPirate", "Mario Pirate" },
    { "MarioPoncho", "Mario Poncho" }, { "MarioPrimitiveMan", "Mario Primitive Man" },
    { "MarioSailor", "Mario Sailor" }, { "MarioScientist", "Mario Scientist" }, { "MarioShopman", "Mario Shopman" },
    { "MarioSnowSuit", "Mario Snow Suit" }, { "MarioSpaceSuit", "Mario Space Suit" }, { "MarioSuit", "Mario Suit" },
    { "MarioSwimwear", "Mario Swimwear" }, { "MarioTailCoat", "Mario Tail Coat" }, { "MarioTuxedo", "Mario Tuxedo" },
    { "MarioUnderwear", "Mario Underwear" },
};
static const Item CAPS[] = {
    { "Mario", "Mario" }, { "Mario64", "Mario 64" }, { "Mario64Metal", "Mario 64 Metal" },
    { "MarioAloha", "Mario Aloha" }, { "MarioArmor", "Mario Armor" }, { "MarioCaptain", "Mario Captain" },
    { "MarioClown", "Mario Clown" }, { "MarioColorClassic", "Mario Color Classic" },
    { "MarioColorGold", "Mario Color Gold" }, { "MarioColorLuigi", "Mario Color Luigi" },
    { "MarioColorWaluigi", "Mario Color Waluigi" }, { "MarioColorWario", "Mario Color Wario" },
    { "MarioDiddyKong", "Mario Diddy Kong" }, { "MarioDoctor", "Mario Doctor" }, { "MarioExplorer", "Mario Explorer" },
    { "MarioFootball", "Mario Football" }, { "MarioGolf", "Mario Golf" }, { "MarioGunman", "Mario Gunman" },
    { "MarioHappi", "Mario Happi" }, { "MarioInvisible", "Mario Invisible" }, { "MarioKing", "Mario King" },
    { "MarioKoopa", "Mario Koopa" }, { "MarioMaker", "Mario Maker" }, { "MarioMechanic", "Mario Mechanic" },
    { "MarioNew3DS", "Mario New 3DS" }, { "MarioPainter", "Mario Painter" }, { "MarioPeach", "Mario Peach" },
    { "MarioPilot", "Mario Pilot" }, { "MarioPirate", "Mario Pirate" }, { "MarioPoncho", "Mario Poncho" },
    { "MarioPrimitiveMan", "Mario Primitive Man" }, { "MarioSailor", "Mario Sailor" },
    { "MarioScientist", "Mario Scientist" }, { "MarioShopman", "Mario Shopman" },
    { "MarioSnowSuit", "Mario Snow Suit" }, { "MarioSpaceSuit", "Mario Space Suit" }, { "MarioSuit", "Mario Suit" },
    { "MarioSwimwear", "Mario Swimwear" }, { "MarioTailCoat", "Mario Tail Coat" }, { "MarioTuxedo", "Mario Tuxedo" },
};
static const Item STICKERS[] = {
    { "StickerCap", "Cap" }, { "StickerCity", "City" }, { "StickerClash", "Clash" }, { "StickerForest", "Forest" },
    { "StickerLake", "Lake" }, { "StickerLava", "Lava" }, { "StickerMoon", "Moon" }, { "StickerPeach", "Peach" },
    { "StickerPeachBlock", "Peach Block" }, { "StickerPeachBlockQuestion", "Peach ? Block" },
    { "StickerPeachCoin", "Peach Coin" }, { "StickerPeachDokan", "Peach Pipe" }, { "StickerSand", "Sand" },
    { "StickerSea", "Sea" }, { "StickerSky", "Sky" }, { "StickerSnow", "Snow" }, { "StickerWater", "Water" },
};
static const Item SOUVENIRS[] = {
    { "SouvenirCity1", "City 1" }, { "SouvenirCity2", "City 2" }, { "SouvenirCrash1", "Crash 1" },
    { "SouvenirCrash2", "Crash 2" }, { "SouvenirFall1", "Fall 1" }, { "SouvenirFall2", "Fall 2" },
    { "SouvenirForest1", "Forest 1" }, { "SouvenirForest2", "Forest 2" }, { "SouvenirHat1", "Hat 1" },
    { "SouvenirHat2", "Hat 2" }, { "SouvenirLake1", "Lake 1" }, { "SouvenirLake2", "Lake 2" },
    { "SouvenirLava1", "Lava 1" }, { "SouvenirLava2", "Lava 2" }, { "SouvenirMoon1", "Moon 1" },
    { "SouvenirMoon2", "Moon 2" }, { "SouvenirPeach1", "Peach 1" }, { "SouvenirPeach2", "Peach 2" },
    { "SouvenirSand1", "Sand 1" }, { "SouvenirSand2", "Sand 2" }, { "SouvenirSea1", "Sea 1" },
    { "SouvenirSea2", "Sea 2" }, { "SouvenirSky1", "Sky 1" }, { "SouvenirSky2", "Sky 2" },
    { "SouvenirSnow1", "Snow 1" }, { "SouvenirSnow2", "Snow 2" },
};

#define N(a) (int)(sizeof(a) / sizeof(*(a)))

typedef struct {
    const char *name, *key;
    const Item *items;
    int count;
} Cat;

static const Cat CATS[SMO_CAT_COUNT] = {
    [SMO_COINS]     = { "Coins", "CoinNum", NULL, 0 },
    [SMO_OUTFITS]   = { "Outfits", "ItemCloth", CLOTHES, N(CLOTHES) },
    [SMO_CAPS]      = { "Caps", "ItemCap", CAPS, N(CAPS) },
    [SMO_STICKERS]  = { "Stickers", "ItemSticker", STICKERS, N(STICKERS) },
    [SMO_SOUVENIRS] = { "Souvenirs", "ItemGift", SOUVENIRS, N(SOUVENIRS) },
};

#define SMO_MAX_COINS 9999 /* the most the game shows */

static u32 rd32le(const u8 *b) { return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24; }
static void wr32le(u8 *b, u32 v) { b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); }

bool smo_is_save_name(const char *n)
{
    if (strncmp(n, "File", 4)) return false;
    const char *p = n + 4;
    if (*p < '0' || *p > '9') return false;
    while (*p >= '0' && *p <= '9') p++;
    return !strcmp(p, ".bin");
}

bool smo_load(const u8 *buf, size_t size, SmoSave *s, char *err, size_t errsz)
{
    memset(s, 0, sizeof(*s));
    s->doc.root.type = BYML_NULL;
    if (size < SMO_HDR + 0x10) { snprintf(err, errsz, "The file is too small to be an Odyssey save."); return false; }
    u32 bsize = rd32le(buf + 0xC);
    if (bsize > size - SMO_HDR) { snprintf(err, errsz, "The header's size doesn't fit the file."); return false; }
    char why[96] = "";
    if (!byml_parse(buf + SMO_HDR, bsize, &s->doc, why, sizeof(why))) {
        snprintf(err, errsz, "The save data couldn't be read (%s).", why);
        return false;
    }
    if (s->doc.root.type != BYML_DICT) {
        byml_free(&s->doc);
        snprintf(err, errsz, "The save data isn't laid out as expected.");
        return false;
    }
    s->size = size;
    s->crc_ok = rd32le(buf) == crc32_calc(buf + 4, size - 4);
    return true;
}

bool smo_build(const SmoSave *s, const u8 *orig, u8 **out, char *err, size_t errsz)
{
    *out = NULL;
    u8 *b = NULL;
    size_t blen = 0;
    char why[96] = "";
    if (!byml_write(&s->doc, &b, &blen, why, sizeof(why))) {
        snprintf(err, errsz, "Couldn't build the save data (%s).", why);
        return false;
    }
    if (blen > s->size - SMO_HDR) {
        free(b);
        snprintf(err, errsz, "The changed data is %zu bytes too big for the file.", blen - (s->size - SMO_HDR));
        return false;
    }
    u8 *o = calloc(1, s->size);
    if (!o) { free(b); snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, orig, 0xC);
    wr32le(o + 0xC, (u32)blen);
    memcpy(o + SMO_HDR, b, blen);
    free(b);
    wr32le(o, crc32_calc(o + 4, s->size - 4));
    *out = o;
    return true;
}

void smo_free(SmoSave *s) { byml_free(&s->doc); }

const char *smo_cat_name(int cat) { return cat >= 0 && cat < SMO_CAT_COUNT ? CATS[cat].name : "?"; }

/* The item list for a category, if it's a list of names. */
static BymlNode *item_list(const SmoSave *s, int cat)
{
    BymlNode *a = byml_dict_get(&s->doc.root, CATS[cat].key);
    if (!a || a->type != BYML_ARRAY) return NULL;
    for (u32 i = 0; i < a->count; i++)
        if (a->kids[i].type != BYML_STR) return NULL;
    return a;
}

bool smo_cat_present(const SmoSave *s, int cat)
{
    if (cat < 0 || cat >= SMO_CAT_COUNT) return false;
    if (cat == SMO_COINS) {
        const BymlNode *c = byml_dict_get(&s->doc.root, "CoinNum");
        return c && c->type == BYML_INT;
    }
    return item_list(s, cat) != NULL;
}

static bool has_item(const BymlNode *a, const char *id)
{
    for (u32 i = 0; i < a->count; i++)
        if (!strcmp(a->kids[i].str, id)) return true;
    return false;
}

static bool known(const Cat *c, const char *id)
{
    for (int i = 0; i < c->count; i++)
        if (!strcmp(c->items[i].id, id)) return true;
    return false;
}

int smo_cat_fields(const SmoSave *s, int cat, Field **out)
{
    *out = NULL;
    if (!smo_cat_present(s, cat)) return 0;
    if (cat == SMO_COINS) {
        Field *f = calloc(1, sizeof(*f));
        if (!f) return -1;
        const BymlNode *c = byml_dict_get(&s->doc.root, "CoinNum");
        if (!c) { free(f); return 0; }
        snprintf(f->label, sizeof(f->label), "Coins");
        snprintf(f->id, sizeof(f->id), "CoinNum");
        f->kind = FIELD_INT;
        f->value = c->v.i;
        f->max = SMO_MAX_COINS;
        f->bulk = true;
        *out = f;
        return 1;
    }
    const Cat *c = &CATS[cat];
    const BymlNode *a = item_list(s, cat);
    if (!a) return 0;
    Field *f = calloc((size_t)c->count + a->count, sizeof(*f));
    if (!f) return -1;
    int n = 0;
    for (int i = 0; i < c->count; i++, n++) {
        snprintf(f[n].label, sizeof(f[n].label), "%s", c->items[i].label);
        snprintf(f[n].id, sizeof(f[n].id), "%s", c->items[i].id);
        f[n].kind = FIELD_BOOL;
        f[n].value = has_item(a, c->items[i].id);
        f[n].max = 1;
        f[n].bulk = true;
    }
    /* Names in the save that the list above doesn't have: shown so they can be seen or removed. */
    for (u32 i = 0; i < a->count; i++) {
        const char *id = a->kids[i].str;
        if (!id[0] || known(c, id) || strlen(id) >= sizeof(f->id)) continue;
        bool dup = false;
        for (int j = c->count; j < n; j++) dup |= !strcmp(f[j].id, id);
        if (dup) continue;
        saves_copy_name(f[n].label, sizeof(f[n].label), id, 200);
        snprintf(f[n].id, sizeof(f[n].id), "%s", id);
        f[n].kind = FIELD_BOOL;
        f[n].value = 1;
        f[n].max = 1;
        n++;
    }
    *out = f;
    return n;
}

static void remove_item(BymlNode *a, const char *id)
{
    if (!id[0]) return;
    for (u32 i = 0; i < a->count; i++) {
        if (strcmp(a->kids[i].str, id)) continue;
        /* Same as EdiZon: drop it and add an empty slot at the end, so the list keeps its length. */
        char *old = a->kids[i].str;
        memmove(&a->kids[i], &a->kids[i + 1], (a->count - i - 1) * sizeof(*a->kids));
        a->kids[a->count - 1] = (BymlNode){ .type = BYML_STR, .str = old };
        old[0] = '\0';
        i--;
    }
}

static int add_item(BymlNode *a, const char *id)
{
    if (has_item(a, id)) return 0;
    for (u32 i = 0; i < a->count; i++)
        if (!a->kids[i].str[0]) return byml_set_str(&a->kids[i], id) ? 0 : -1;
    return 1; /* no free slot */
}

int smo_cat_apply(SmoSave *s, int cat, const Field *f, int n)
{
    if (!smo_cat_present(s, cat)) return 0;
    if (cat == SMO_COINS) {
        BymlNode *c = byml_dict_get(&s->doc.root, "CoinNum");
        if (c && n >= 1 && f[0].changed && f[0].value >= 0 && f[0].value <= SMO_MAX_COINS) c->v.i = (s32)f[0].value;
        return 0;
    }
    BymlNode *a = item_list(s, cat);
    if (!a) return 0;
    for (int i = 0; i < n; i++)
        if (f[i].changed && !f[i].value) remove_item(a, f[i].id);
    int missing = 0;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || !f[i].value) continue;
        int r = add_item(a, f[i].id);
        if (r < 0) return -1;
        missing += r;
    }
    return missing;
}
