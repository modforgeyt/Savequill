// Paper Mario: The Origami King data00.bin (also data01.bin and data02.bin). The save is JSON
// text with the CRC-32 of that text written after it as 8 lowercase hex digits. Key names come
// from the EdiZon config by proendreeper (WerWolv/EdiZon_CheatsConfigsAndScripts,
// Configs/0100A3900C3E2000.json and Scripts/pmtok.lua) and were checked against two saves from
// Viren070/NX_Saves, where the CRC-32 matches. Values are changed in place and the file keeps
// its size: when a number gets longer, spaces between JSON values (which the game ignores) make
// room, so the 1.9 MB of photos and flags in the save are never rewritten.
// Collectible treasures, hidden Toads and not-bottomless holes are game flags with no public
// list, so they aren't editable.
#include "games.h"
#include "hexedit.h"
#include "jsontext.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PM_MIN_SIZE 64
#define PM_BAG_MAX  150
#define ITEM_MAX    99

enum { G_MARIO, G_ITEMS, G_WEAR, G_BOOKS, G_RECORDS, NGROUPS };

typedef struct { const char *id, *name; } Name;

static const Name ITEMS[] = {
    { "HAMMER", "Hammer" }, { "SILVER_HAMMER", "Shiny Hammer" }, { "SUPER_HAMMER", "Flashy Hammer" },
    { "GREAT_HAMMER", "Legendary Hammer" }, { "GOLDEN_HAMMER", "Gold Hammer" }, { "THROW_HAMMER", "Hurlhammer" },
    { "SUPER_THROW_HAMMER", "Flashy Hurlhammer" }, { "FIRE_HAMMER", "Fire Hammer" }, { "ICE_HAMMER", "Ice Hammer" },
    { "BOOTS", "Boots" }, { "SILVER_BOOTS", "Shiny Boots" }, { "SUPER_BOOTS", "Flashy Boots" },
    { "GREAT_BOOTS", "Legendary Boots" }, { "GOLD_BOOTS", "Gold Boots" }, { "IRON_BOOTS", "Iron Boots" },
    { "STEEL_BOOTS", "Shiny Iron Boots" }, { "SUPER_IRON_BOOTS", "Flashy Iron Boots" },
    { "SUPER_STEEL_BOOTS", "Legendary Iron Boots" },
    { "KINOKO", "Mushroom" }, { "SUPER_KINOKO", "Shiny Mushroom" }, { "GREAT_KINOKO", "Flashy Mushroom" },
    { "HEEL_KINOKO", "1-Up Mushroom" }, { "FIRE_FLOWER", "Fire Flower" }, { "SUPER_FIRE_FLOWER", "Shiny Fire Flower" },
    { "ICE_FLOWER", "Ice Flower" }, { "SUPER_ICE_FLOWER", "Shiny Ice Flower" }, { "TAIL", "Tail" },
    { "SUPER_TAIL", "Shiny Tail" }, { "POW_BLOCK", "POW Block" },
};

static const struct { const char *key, *name; s64 min, max; } STATS[] = {
    { "coin", "Coins", 0, 999999 },
    { "hp", "HP", 1, 999 },
    { "hp_max", "Max HP", 1, 999 },
    { "confetti_paper", "Confetti", 0, 9999999 },
    { "confetti_paper_max", "Confetti bag size", 0, 9999999 },
};

static const struct { const char *path, *name; s64 min, max; } RECORDS[] = {
    { "kinopio_point", "Toad points", 0, 999999 },
    { "use_coin", "Coins spent", 0, 999999999 },
    { "shop_cumulative_coin", "Coins used at shops", 0, 999999999 },
    { "footstep_count", "Footsteps", 0, 999999999 },
    { "puzzle_level", "Puzzle level", 0, 999999999 },
    { "record/game_over_count", "Game overs", 0, 999999 },
    { "record/olivia_hint_count", "Olivia hints", -999999999, 999999999 },
    { "record/take_photo_count", "Photos taken", 0, 999999999 },
    { "record/use_1up_kinoko_count", "1-Up Mushrooms used", 0, 999999999 },
    { "record/total_buy_item_coin", "Coins spent on items", 0, 999999999 },
    { "record/total_buy_accessory_coin", "Coins spent on accessories", 0, 999999999 },
    { "record/battle_encount_count", "Battles", 0, 999999999 },
    { "record/puzzle_success_count", "Battle puzzles solved", 0, 999999999 },
    { "record/cheer_count", "Times cheered on", 0, 999999999 },
    { "record/total_cheer_coin", "Coins from cheering", 0, 999999999 },
    { "record/add_time_count", "Battle time bought", 0, 999999999 },
    { "record/total_add_time_coin", "Coins spent on battle time", 0, 999999999 },
    { "record/battle_win_count", "Battles won", 0, 999999 },
    { "record/battle_win_coin", "Coins won in battle", 0, 999999999 },
    { "record/battle_kill_enemy_count", "Enemies beaten", 0, 999999999 },
    { "record/total_get_coin", "Coins collected", 0, 999999999 },
};

static const struct { const char *item, *name; } BOOKS[] = {
    { "O_BOOK_EARTH", "Earth Bibliofold" }, { "O_BOOK_WATER", "Water Bibliofold" },
    { "O_BOOK_FIRE", "Fire Bibliofold" }, { "O_BOOK_ICE", "Ice Bibliofold" },
};

#define NITEMS   ((int)(sizeof(ITEMS) / sizeof(*ITEMS)))
#define NSTATS   ((int)(sizeof(STATS) / sizeof(*STATS)))
#define NRECORDS ((int)(sizeof(RECORDS) / sizeof(*RECORDS)))
#define NBOOKS   ((int)(sizeof(BOOKS) / sizeof(*BOOKS)))

static const char *item_name(const char *id)
{
    for (int i = 0; i < NITEMS; i++) if (!strcmp(ITEMS[i].id, id)) return ITEMS[i].name;
    return id;
}

static int hexv(u8 c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* The CRC-32 written after the text, or false if the last 8 bytes aren't lowercase hex. */
static bool stored_crc(const u8 *b, size_t size, u32 *out)
{
    u32 v = 0;
    for (size_t i = size - 8; i < size; i++) {
        int h = hexv(b[i]);
        if (h < 0) return false;
        v = (v << 4) | (u32)h;
    }
    *out = v;
    return true;
}

static void write_crc(u8 *b, size_t size)
{
    static const char HEX[] = "0123456789abcdef";
    u32 c = crc32_calc(b, (size_t)size - 8);
    for (int i = 0; i < 8; i++) b[size - 8 + i] = (u8)HEX[(c >> (28 - 4 * i)) & 15];
}

static bool pm_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    u32 crc;
    JtTok t;
    if (size < PM_MIN_SIZE || size > HEX_MAX_FILE || !stored_crc(b, size, &crc) ||
        jt_ws(b, size - 8, 0) >= size - 8 || b[jt_ws(b, size - 8, 0)] != '{') {
        snprintf(err, errsz, "This isn't an Origami King save: it should be JSON text with a checksum after it.");
        return false;
    }
    if (crc32_calc(b, size - 8) != crc) {
        snprintf(err, errsz, "This save's checksum doesn't match its contents, so it may be damaged. Restore a backup first.");
        return false;
    }
    if (!jt_find(b, size - 8, "Pouch/coin", &t) || !jt_find(b, size - 8, "Pouch/equipment/bag", &t)) {
        snprintf(err, errsz, "The coin count or item bag isn't where the editor expects it in this save.");
        return false;
    }
    return true;
}

static bool get_int(const u8 *b, size_t n, const char *path, s64 *v)
{
    JtTok t;
    return jt_find(b, n, path, &t) && jt_int(b, &t, v);
}

/* A slot in the item bag: its type (0 hammer, 1 boots, 2 accessory, 4 item) and id. */
static bool bag_slot(const u8 *b, size_t n, int i, s64 *type, char *id, size_t idsz)
{
    char path[64];
    JtTok t;
    snprintf(path, sizeof(path), "Pouch/equipment/bag/%d/type", i);
    if (!get_int(b, n, path, type)) return false;
    snprintf(path, sizeof(path), "Pouch/equipment/bag/%d/itemId", i);
    return jt_find(b, n, path, &t) && jt_str(b, &t, id, idsz) && id[0];
}

static void raise_max(Field *x, s64 v, s64 min, s64 max, bool bulk, const char *label, const char *id)
{
    field_int(x, label, id, v, v < min ? v : min, v > max ? v : max, bulk);
}

static int pm_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (size < PM_MIN_SIZE) return 0;
    size_t n = size - 8;
    int cap = g == G_MARIO ? NSTATS : g == G_ITEMS || g == G_WEAR ? PM_BAG_MAX : g == G_BOOKS ? NBOOKS : NRECORDS;
    Field *f = fields_alloc(cap);
    if (!f) return -1;
    int k = 0;
    char path[64], label[96], id[48];
    s64 v, type;
    if (g == G_MARIO) {
        for (int i = 0; i < NSTATS; i++) {
            snprintf(path, sizeof(path), "Pouch/%s", STATS[i].key);
            if (get_int(b, n, path, &v)) raise_max(&f[k++], v, STATS[i].min, STATS[i].max, true, STATS[i].name, path);
        }
    } else if (g == G_ITEMS || g == G_WEAR) {
        for (int i = 0; i < PM_BAG_MAX; i++) {
            if (!bag_slot(b, n, i, &type, id, sizeof(id))) continue;
            if (g == G_ITEMS && type == 4) {
                snprintf(path, sizeof(path), "Pouch/equipment/bag/%d/stackCount", i);
                if (!get_int(b, n, path, &v)) continue;
                snprintf(label, sizeof(label), "%s (slot %d)", item_name(id), i + 1);
                raise_max(&f[k++], v, 1, ITEM_MAX, true, label, path);
            } else if (g == G_WEAR && (type == 0 || type == 1)) {
                snprintf(path, sizeof(path), "Pouch/equipment/bag/%d/usedEndurance", i);
                if (!get_int(b, n, path, &v) || v < 0) continue;
                snprintf(label, sizeof(label), "%s (slot %d) wear, 0 is like new", item_name(id), i + 1);
                /* Only lower: how much wear breaks each weapon isn't known. */
                field_int(&f[k++], label, path, v, 0, v, false);
            }
        }
    } else if (g == G_BOOKS) {
        for (int i = 0; i < NBOOKS; i++) {
            snprintf(path, sizeof(path), "Pouch/equipment/magic/%d/itemId", i);
            JtTok t;
            if (!jt_find(b, n, path, &t) || !jt_str(b, &t, id, sizeof(id))) continue;
            Field *x = &f[k++];
            snprintf(path, sizeof(path), "Pouch/equipment/magic/%d", i);
            field_int(x, BOOKS[i].name, path, 0, 0, 1, true);
            if (!strcmp(id, BOOKS[i].item)) {
                x->kind = FIELD_TEXT;
                x->bulk = false;
                snprintf(x->text, sizeof(x->text), "Have it");
            } else {
                x->kind = FIELD_BOOL;
            }
        }
    } else if (g == G_RECORDS) {
        for (int i = 0; i < NRECORDS; i++) {
            snprintf(path, sizeof(path), "Pouch/%s", RECORDS[i].path);
            if (get_int(b, n, path, &v)) raise_max(&f[k++], v, RECORDS[i].min, RECORDS[i].max, false, RECORDS[i].name, path);
        }
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

/* The bag slot number in "Pouch/equipment/bag/N/what", or -1. */
static int bag_index(const char *path, const char *what)
{
    static const char P[] = "Pouch/equipment/bag/";
    if (strncmp(path, P, sizeof(P) - 1)) return -1;
    const char *p = path + sizeof(P) - 1;
    int v = 0, d = 0;
    while (*p >= '0' && *p <= '9' && d < 4) { v = v * 10 + (*p++ - '0'); d++; }
    if (!d || *p != '/' || strcmp(p + 1, what) || v >= PM_BAG_MAX) return -1;
    return v;
}

static bool known_path(int g, const char *path)
{
    char want[64];
    if (g == G_MARIO) {
        for (int i = 0; i < NSTATS; i++) {
            snprintf(want, sizeof(want), "Pouch/%s", STATS[i].key);
            if (!strcmp(want, path)) return true;
        }
    } else if (g == G_RECORDS) {
        for (int i = 0; i < NRECORDS; i++) {
            snprintf(want, sizeof(want), "Pouch/%s", RECORDS[i].path);
            if (!strcmp(want, path)) return true;
        }
    }
    return false;
}

static void pm_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size < PM_MIN_SIZE) return;
    size_t body = size - 8;
    JtEdit e;
    if (!jt_edit_begin(&e, b, body, (size_t)n * 64 + 64)) return;
    bool ok = true;
    char text[48], id[48], path[64];
    s64 type, cur;
    for (int k = 0; k < n && ok; k++) {
        const Field *x = &f[k];
        if (!x->changed || (x->kind != FIELD_INT && x->kind != FIELD_BOOL) || x->value < x->min || x->value > x->max) continue;
        int i;
        if (g == G_MARIO || g == G_RECORDS) {
            if (!known_path(g, x->id) || !get_int(e.buf, e.len, x->id, &cur)) continue;
            JtTok t;
            bool dot = jt_find(e.buf, e.len, x->id, &t) && memchr(e.buf + t.off, '.', t.len);
            snprintf(text, sizeof(text), dot ? "%lld.0" : "%lld", (long long)x->value);
            ok = jt_edit_set(&e, x->id, text);
        } else if (g == G_ITEMS && (i = bag_index(x->id, "stackCount")) >= 0) {
            if (!bag_slot(e.buf, e.len, i, &type, id, sizeof(id)) || type != 4 || x->value < 1) continue;
            snprintf(text, sizeof(text), "%lld", (long long)x->value);
            ok = jt_edit_set(&e, x->id, text);
        } else if (g == G_WEAR && (i = bag_index(x->id, "usedEndurance")) >= 0) {
            if (!bag_slot(e.buf, e.len, i, &type, id, sizeof(id)) || (type != 0 && type != 1)) continue;
            if (!get_int(e.buf, e.len, x->id, &cur) || x->value > cur || x->value < 0) continue;
            snprintf(text, sizeof(text), "%lld", (long long)x->value);
            ok = jt_edit_set(&e, x->id, text);
        } else if (g == G_BOOKS && x->kind == FIELD_BOOL && x->value == 1) {
            for (i = 0; i < NBOOKS; i++) {
                snprintf(path, sizeof(path), "Pouch/equipment/magic/%d", i);
                if (strcmp(path, x->id)) continue;
                snprintf(path, sizeof(path), "Pouch/equipment/magic/%d/itemId", i);
                snprintf(text, sizeof(text), "\"%s\"", BOOKS[i].item);
                ok = jt_edit_set(&e, path, text);
                snprintf(path, sizeof(path), "Pouch/equipment/magic/%d/type", i);
                if (ok) ok = jt_edit_set(&e, path, "3");
            }
        }
    }
    /* HP can't be above max HP. */
    s64 hp, hpmax;
    if (ok && g == G_MARIO && get_int(e.buf, e.len, "Pouch/hp", &hp) && get_int(e.buf, e.len, "Pouch/hp_max", &hpmax) &&
        hp > hpmax && hpmax >= 1) {
        snprintf(text, sizeof(text), "%lld", (long long)hpmax);
        ok = jt_edit_set(&e, "Pouch/hp", text);
    }
    if (ok && e.any && jt_edit_finish(&e)) {
        memcpy(b, e.buf, body);
        write_crc(b, size);
    }
    jt_edit_free(&e);
}

static const char *const PM_GROUPS[] = { "Mario", "Items", "Weapon and boot wear", "Bibliofolds", "Records" };
_Static_assert(sizeof(PM_GROUPS) / sizeof(*PM_GROUPS) == NGROUPS, "groups");

const GameMod MOD_PMOK = { "Paper Mario: The Origami King", NGROUPS, PM_GROUPS, pm_check, pm_fields, pm_apply,
                           "Max all",
                           "The checksum at the end of the file is updated for you. Treasures, hidden Toads and "
                           "holes are game flags with no public list, so they can't be edited here.", NULL, NULL };
