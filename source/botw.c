// The Legend of Zelda: Breath of the Wild (Switch) game_data.sav. Layout, hashes and limits from
// Marc Robledo's savegame-editors (MIT License): a u32 version at 0, 0xFFFFFFFF at 4, then
// (u32 hash, u32 value) pairs from 0x0C. Arrays repeat their hash once per element. Little-endian
// on Switch. No checksum.
#include "games.h"
#include "zelda_names.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const u32 VERSIONS[] = { 0x24e2, 0x24ee, 0x2588, 0x29c0, 0x2a46, 0x2f8e, 0x3ef8, 0x3ef9,
                                0x471a, 0x471b, 0x471e, 0x0f423d, 0x0f423e, 0x0f423f, 0x4730 };
#define MIN_SIZE 896976u
#define MAX_SIZE 1500000u /* mods make the file bigger */

enum { H_RUPEES, H_MONS, H_HEARTS, H_STAMINA, H_GERUDO, H_GORON, H_RITO, H_CYCLE, H_ITEMS, H_QTY, H_COUNT };
static const u32 HASH[H_COUNT] = { 0x23149bf8, 0xce7afed3, 0x2906f327, 0x3adff047, 0x97f925c3,
                                   0xf1cf4807, 0xfda0cde4, 0xc9328299, 0x5f283289, 0x6a09fc59 };
#define MAX_ITEMS 420
#define NAME_STRIDE 0x80 /* 16 entries of 8 bytes, 4 characters in each */

typedef struct { size_t off[H_COUNT]; } Offs; /* value offset of the first entry, 0 if missing */

static bool header_ok(const u8 *b, size_t size)
{
    if (size < MIN_SIZE || size > MAX_SIZE || le32(b + 4) != 0xFFFFFFFFu) return false;
    u32 v = le32(b);
    for (size_t i = 0; i < sizeof(VERSIONS) / sizeof(*VERSIONS); i++) if (VERSIONS[i] == v) return true;
    return false;
}

static void find_all(const u8 *b, size_t size, Offs *o)
{
    memset(o, 0, sizeof(*o));
    int left = H_COUNT;
    for (size_t p = 0x0C; p + 8 <= size && left; p += 8) {
        u32 h = le32(b + p);
        for (int i = 0; i < H_COUNT; i++)
            if (h == HASH[i] && !o->off[i]) { o->off[i] = p + 4; left--; }
    }
}

/* Reads item i's name. Each 4-byte piece must sit after the items hash, or the name is rejected. */
static bool item_name(const u8 *b, size_t size, const Offs *o, int i, char out[65])
{
    out[0] = 0;
    if (!o->off[H_ITEMS]) return false;
    size_t base = o->off[H_ITEMS] + (size_t)i * NAME_STRIDE;
    for (int j = 0; j < 16; j++) {
        size_t e = base + (size_t)j * 8;
        if (e + 4 > size || le32(b + e - 4) != HASH[H_ITEMS]) return false;
        memcpy(out + j * 4, b + e, 4);
    }
    out[64] = 0;
    for (int k = 0; out[k]; k++) if ((u8)out[k] < 0x20 || (u8)out[k] > 0x7E) return false;
    return true;
}

static size_t qty_off(const u8 *b, size_t size, const Offs *o, int i)
{
    if (!o->off[H_QTY]) return 0;
    size_t q = o->off[H_QTY] + (size_t)i * 8;
    return q + 4 <= size && le32(b + q - 4) == HASH[H_QTY] ? q : 0;
}

static bool ends_with(const char *s, const char *t)
{
    size_t a = strlen(s), c = strlen(t);
    return a >= c && !strcmp(s + a - c, t);
}

/* Highest count for items whose count is a real number of things, else 0 (durability, dye
 * colour, meals with their own effects and so on are left alone). */
static u32 item_max(const char *id)
{
    if (!strcmp(id, "Obj_KorokNuts")) return 900;
    if (!strcmp(id, "Obj_DungeonClearSeal")) return 120;
    if (!strncmp(id, "Item_Cook_", 10)) return 0; /* each meal is its own slot */
    if (ends_with(id, "Arrow") || ends_with(id, "Arrow_A")) return 999;
    const ZeldaName *z = zelda_name(BOTW_NAMES, BOTW_NAMES_COUNT, id);
    return z && (z->cat == ZN_MATERIAL || z->cat == ZN_FOOD) ? 999 : 0;
}

static const char *item_label(const char *id)
{
    if (!strcmp(id, "Obj_KorokNuts")) return "Korok Seed";
    if (!strcmp(id, "Obj_DungeonClearSeal")) return "Spirit Orb";
    const ZeldaName *z = zelda_name(BOTW_NAMES, BOTW_NAMES_COUNT, id);
    return z ? z->name : id;
}

static bool botw_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (!header_ok(b, size)) {
        snprintf(err, errsz, "This game_data.sav has a version or size this editor doesn't know (%zu bytes). "
                 "Only Switch saves are supported.", size);
        return false;
    }
    Offs o;
    find_all(b, size, &o);
    if (!o.off[H_RUPEES] || !o.off[H_HEARTS]) { snprintf(err, errsz, "Couldn't find the rupee and heart values."); return false; }
    return true;
}

enum { G_STATS, G_ITEMS, G_ADD };

/* Items that can be added: materials, food that isn't a cooked meal, and arrows. */
static bool addable(const ZeldaName *z)
{
    if (z->cat == ZN_MATERIAL) return true;
    if (z->cat == ZN_FOOD) return strncmp(z->id, "Item_Cook_", 10) != 0;
    return z->cat == ZN_BOW && (ends_with(z->id, "Arrow") || ends_with(z->id, "Arrow_A"));
}

/* How many items the pouch holds (they sit one after another from slot 0), and whether id is one. */
static int item_count(const u8 *b, size_t size, const Offs *o, const char *id, bool *present)
{
    char name[65];
    int i = 0;
    if (present) *present = false;
    for (; i < MAX_ITEMS && item_name(b, size, o, i, name) && name[0]; i++)
        if (present && id && !strcmp(name, id)) *present = true;
    return i;
}

/* Writes id into slot i's 16 name records and sets its count, as Marc Robledo's editor does when
 * it adds an item. Every record and the count must sit after their own hash. */
static bool add_at(u8 *b, size_t size, const Offs *o, int i, const char *id, u32 count)
{
    char cur[65];
    size_t q = qty_off(b, size, o, i);
    if (i >= MAX_ITEMS || !q || !item_name(b, size, o, i, cur) || cur[0] || strlen(id) >= 64) return false;
    char pad[64] = { 0 };
    memcpy(pad, id, strlen(id));
    size_t base = o->off[H_ITEMS] + (size_t)i * NAME_STRIDE;
    for (int j = 0; j < 16; j++) memcpy(b + base + (size_t)j * 8, pad + j * 4, 4);
    put32(b + q, count);
    return true;
}

static float as_float(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static u32 float_bits(float f) { u32 v; memcpy(&v, &f, 4); return v; }

static int botw_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (!header_ok(b, size)) return 0;
    Offs o;
    find_all(b, size, &o);
    Field *f = fields_alloc(g == G_STATS ? 8 : g == G_ADD ? BOTW_NAMES_COUNT + 1 : MAX_ITEMS);
    if (!f) return -1;
    int n = 0;
    if (g == G_STATS) {
        static const struct { int h; const char *label; } NUM[] = {
            { H_RUPEES, "Rupees" }, { H_MONS, "Mons" },
            { H_GERUDO, "Urbosa's Fury uses left" }, { H_GORON, "Daruk's Protection uses left" },
            { H_RITO, "Revali's Gale uses left" },
        };
        for (size_t i = 0; i < sizeof(NUM) / sizeof(*NUM); i++) {
            size_t off = o.off[NUM[i].h];
            if (!off) continue;
            u32 v = le32(b + off), max = NUM[i].h <= H_MONS ? 999999 : 99;
            char id[8];
            snprintf(id, sizeof(id), "h%d", NUM[i].h);
            field_int(&f[n++], NUM[i].label, id, v, 0, v > max ? v : max, true);
        }
        if (o.off[H_HEARTS]) {
            u32 q = le32(b + o.off[H_HEARTS]);
            if (q % 4 == 0 && q >= 4 && q <= 120) field_int(&f[n++], "Heart containers", "hearts", q / 4, 1, 30, true);
            else if (q >= 4 && q <= 120) field_int(&f[n++], "Hearts, in quarters (4 = 1 heart)", "quarters", q, 4, 120, true);
        }
        if (o.off[H_STAMINA]) {
            float s = as_float(le32(b + o.off[H_STAMINA]));
            if (s >= 1000.0f && s <= 3000.0f && fmodf(s, 200.0f) == 0.0f)
                field_int(&f[n++], "Stamina, in fifths of a wheel (5 = 1 wheel)", "stamina", (s64)(s / 200.0f), 5, 15, true);
        }
        if (o.off[H_CYCLE]) {
            u32 v = le32(b + o.off[H_CYCLE]);
            if (v <= 1) {
                Field *x = &f[n++];
                field_int(x, "Master Cycle Zero (needs the DLC)", "cycle", v, 0, 1, false);
                x->kind = FIELD_BOOL;
            }
        }
    } else if (g == G_ADD) {
        int count = item_count(b, size, &o, NULL, NULL);
        char nm[65];
        if (count < MAX_ITEMS && qty_off(b, size, &o, count) && item_name(b, size, &o, count, nm)) {
            field_int(&f[n], "Free slots (items past this are left out)", "free", 0, 0, 0, false);
            f[n].kind = FIELD_TEXT;
            snprintf(f[n++].text, sizeof(f->text), "%d", MAX_ITEMS - count);
            for (int k = 0; k < BOTW_NAMES_COUNT; k++) {
                const ZeldaName *z = &BOTW_NAMES[k];
                bool present;
                if (!addable(z) || strlen(z->id) > 50) continue;
                item_count(b, size, &o, z->id, &present);
                if (present) continue;
                char id[64];
                snprintf(id, sizeof(id), "a:%s", z->id);
                /* Not in "Max all" or "Unlock all": the game's limits per pouch tab aren't documented. */
                field_int(&f[n++], item_label(z->id), id, 0, 0, item_max(z->id), false);
            }
            if (n == 1) n = 0;
        }
    } else {
        char name[65];
        for (int i = 0; i < MAX_ITEMS && item_name(b, size, &o, i, name) && name[0]; i++) {
            u32 max = item_max(name);
            size_t q = qty_off(b, size, &o, i);
            if (!max || !q || strlen(name) > 50) continue;
            u32 v = le32(b + q);
            if (v < 1) continue;
            char id[64];
            snprintf(id, sizeof(id), "%u:%.50s", (unsigned)i, name);
            field_int(&f[n++], item_label(name), id, v, 1, v > max ? v : max, true);
        }
    }
    if (!n) { free(f); return 0; }
    *out = f;
    return n;
}

static void botw_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (!header_ok(b, size)) return;
    Offs o;
    find_all(b, size, &o);
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || x->value < x->min || x->value > x->max || x->value > 0xFFFFFFFFLL || x->value < 0) continue;
        const char *id = x->id;
        if (g == G_STATS) {
            if (id[0] == 'h' && id[1] >= '0' && id[1] <= '9') {
                int h = atoi(id + 1);
                if ((h == H_RUPEES || h == H_MONS || h == H_GERUDO || h == H_GORON || h == H_RITO) && o.off[h])
                    put32(b + o.off[h], (u32)x->value);
            } else if (!strcmp(id, "hearts") && o.off[H_HEARTS] && x->value <= 30) {
                put32(b + o.off[H_HEARTS], (u32)x->value * 4);
            } else if (!strcmp(id, "quarters") && o.off[H_HEARTS]) {
                put32(b + o.off[H_HEARTS], (u32)x->value);
            } else if (!strcmp(id, "stamina") && o.off[H_STAMINA] && x->value <= 15) {
                put32(b + o.off[H_STAMINA], float_bits((float)x->value * 200.0f));
            } else if (!strcmp(id, "cycle") && o.off[H_CYCLE] && x->value <= 1) {
                put32(b + o.off[H_CYCLE], (u32)x->value);
            }
        } else if (g == G_ADD) {
            if (strncmp(id, "a:", 2) || x->value < 1) continue;
            const ZeldaName *z = zelda_name(BOTW_NAMES, BOTW_NAMES_COUNT, id + 2);
            bool present;
            if (!z || !addable(z) || x->value > item_max(z->id)) continue;
            int at = item_count(b, size, &o, z->id, &present);
            if (!present) add_at(b, size, &o, at, z->id, (u32)x->value);
        } else {
            char *end;
            long i = strtol(id, &end, 10);
            char name[65];
            if (*end != ':' || i < 0 || i >= MAX_ITEMS || !item_name(b, size, &o, (int)i, name) || strcmp(name, end + 1)) continue;
            size_t q = qty_off(b, size, &o, (int)i);
            if (q && x->value >= 1) put32(b + q, (u32)x->value);
        }
    }
}

static const char *const BOTW_GROUPS[] = { "Rupees, hearts and stamina", "Materials, food and arrows", "Add materials, food and arrows" };

const GameMod MOD_BOTW = { "Breath of the Wild", 3, BOTW_GROUPS, botw_check, botw_fields, botw_apply, "Max all", "", NULL, NULL };
