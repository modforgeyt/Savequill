// The Legend of Zelda: Tears of the Kingdom progress.sav (a gamedata .sav, see gdsav.h). Field
// names, limits and which key items have a count come from Marc Robledo's savegame-editors
// (MIT License). No checksum.
#include "games.h"
#include "gdsav.h"
#include "zelda_names.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { G_STATS, G_MATERIAL, G_FOOD, G_ARROW, G_ZONAI, G_KEY, G_ADD_MATERIAL, G_ADD_ARROW, G_ADD_ZONAI, G_COUNT };
static const char *const POUCH[G_COUNT] = { NULL, "Material", "Food", "Arrow", "SpecialParts", "KeyItem",
                                            "Material", "Arrow", "SpecialParts" };

/* The pouch an "add" group adds to, and which TOTK_ADDABLE entries belong to it. */
static bool add_group(int g) { return g == G_ADD_MATERIAL || g == G_ADD_ARROW || g == G_ADD_ZONAI; }
static ZeldaCat add_cat(int g) { return g == G_ADD_MATERIAL ? ZN_MATERIAL : g == G_ADD_ARROW ? ZN_BOW : ZN_OTHER; }
#define NAME_LEN 64

static const char *const KEY_COUNTABLE[] = {
    "CaveMasterMedal", "Energy_Material_01", "Item_Ore_L", "Item_Ore_M",
    "Item_StableHostelAccommodationCoupon_A", "MinusRupee_00", "Obj_AutoBuilderDraftAssassin_00",
    "Obj_AutoBuilderDraft_00", "Obj_DungeonClearSeal", "Obj_KorokNuts", "Obj_SageWill",
    "Obj_TreasureMap_00", "Obj_WarpDLC",
};

static bool is_key_countable(const char *id)
{
    for (size_t i = 0; i < sizeof(KEY_COUNTABLE) / sizeof(*KEY_COUNTABLE); i++) if (!strcmp(id, KEY_COUNTABLE[i])) return true;
    return false;
}

static u32 item_max(const char *id)
{
    static const struct { const char *id; u32 max; } M[] = {
        { "Item_Ore_L", 999999 }, { "Item_Ore_M", 999999 }, { "Energy_Material_01", 999999 },
        { "Obj_WarpDLC", 3 }, { "Obj_KorokNuts", 1000 }, { "MinusRupee_00", 999999 },
    };
    for (size_t i = 0; i < sizeof(M) / sizeof(*M); i++) if (!strcmp(id, M[i].id)) return M[i].max;
    return 999;
}

typedef struct { size_t names, nums; u32 count; } Pouch; /* first element offsets */

static bool pouch(const u8 *b, size_t size, int g, Pouch *p)
{
    char path[64];
    GdEntry en, eq;
    snprintf(path, sizeof(path), "Pouch.%s.Content.Name", POUCH[g]);
    if (!gd_find(b, size, gd_hash(path), &en) || en.type != GD_STRING64_ARRAY) return false;
    snprintf(path, sizeof(path), "Pouch.%s.Content.StockNum", POUCH[g]);
    if (!gd_find(b, size, gd_hash(path), &eq) || eq.type != GD_INT_ARRAY) return false;
    u32 cn, cq;
    if (!gd_array(b, size, &en, NAME_LEN, &p->names, &cn) || !gd_array(b, size, &eq, 4, &p->nums, &cq) || cn != cq) return false;
    p->count = cn;
    return true;
}

/* Copies element i's name. Rejects names that aren't plain text. */
static bool name_at(const u8 *b, const Pouch *p, u32 i, char out[NAME_LEN + 1])
{
    memcpy(out, b + p->names + (size_t)i * NAME_LEN, NAME_LEN);
    out[NAME_LEN] = 0;
    for (int k = 0; out[k]; k++) if ((u8)out[k] < 0x20 || (u8)out[k] > 0x7E) return false;
    return true;
}

/* Index of the first empty slot (or -1 if the pouch is full), and whether id is already there. */
static long first_free(const u8 *b, const Pouch *p, const char *id, bool *present)
{
    long free_at = -1;
    char name[NAME_LEN + 1];
    *present = false;
    for (u32 i = 0; i < p->count; i++) {
        if (!name_at(b, p, i, name)) continue;
        if (!name[0]) { if (free_at < 0) free_at = (long)i; continue; }
        if (id && !strcmp(name, id)) *present = true;
    }
    return free_at;
}

/* Sets element i of an int array of this pouch to v, if the array is there and as long as the pouch. */
static void set_order(u8 *b, size_t size, const char *pouch_name, const char *what, const Pouch *p, u32 i, u32 v)
{
    char path[80];
    GdEntry e;
    size_t first;
    u32 n;
    snprintf(path, sizeof(path), "Pouch.%s.Content.%s", pouch_name, what);
    if (gd_find(b, size, gd_hash(path), &e) && e.type == GD_INT_ARRAY && gd_array(b, size, &e, 4, &first, &n) && n == p->count)
        gd_set_u32(b, first + (size_t)i * 4, v);
}

/* Puts a new item in the first empty slot, the way Marc Robledo's editor does: name, count, and
 * GetOrder/UseOrder 0 where the pouch has them. Returns false if the pouch is full. */
static bool add_item(u8 *b, size_t size, int g, const Pouch *p, const char *id, u32 count)
{
    bool present;
    long i = first_free(b, p, id, &present);
    if (present || i < 0 || strlen(id) >= NAME_LEN) return false;
    memset(b + p->names + (size_t)i * NAME_LEN, 0, NAME_LEN);
    memcpy(b + p->names + (size_t)i * NAME_LEN, id, strlen(id));
    gd_set_u32(b, p->nums + (size_t)i * 4, count);
    if (g == G_ADD_MATERIAL) {
        set_order(b, size, POUCH[g], "GetOrder", p, (u32)i, 0);
        set_order(b, size, POUCH[g], "UseOrder", p, (u32)i, 0);
    } else if (g == G_ADD_ZONAI) {
        set_order(b, size, POUCH[g], "UseOrder", p, (u32)i, 0);
    }
    return true;
}

static const ZeldaName *addable(int g, const char *id)
{
    for (int k = 0; k < TOTK_ADDABLE_COUNT; k++)
        if (TOTK_ADDABLE[k].cat == add_cat(g) && !strcmp(TOTK_ADDABLE[k].id, id)) return &TOTK_ADDABLE[k];
    return NULL;
}

static bool countable(int g, const char *id)
{
    if (!id[0]) return false;
    if (g == G_FOOD && !strncmp(id, "Item_Cook_", 10)) return false; /* each meal keeps its own effects */
    if (g == G_KEY) return is_key_countable(id);
    return true;
}

static const struct { const char *path; int type; } STAT[] = {
    { "PlayerStatus.CurrentRupee", GD_INT }, { "PlayerStatus.MaxLife", GD_INT },
    { "PlayerStatus.MaxStamina", GD_FLOAT }, { "PlayerStatus.MaxEnergy", GD_FLOAT },
    { "HorseInnMemberPoint", GD_INT },
};
enum { S_RUPEE, S_LIFE, S_STAMINA, S_ENERGY, S_PONY, S_COUNT };

static bool stat(const u8 *b, size_t size, int s, GdEntry *e)
{
    return gd_find(b, size, gd_hash(STAT[s].path), e) && e->type == STAT[s].type;
}

static bool totk_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    GdEntry e;
    if (!gd_check(b, size)) { snprintf(err, errsz, "This isn't a gamedata save file (the header doesn't match)."); return false; }
    if (!stat(b, size, S_RUPEE, &e)) { snprintf(err, errsz, "progress.sav has no rupee value of the expected type."); return false; }
    return true;
}

static float as_float(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static u32 float_bits(float f) { u32 v; memcpy(&v, &f, 4); return v; }

static int totk_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (!gd_check(b, size) || g < 0 || g >= G_COUNT) return 0;
    Field *f = NULL;
    int n = 0;
    if (g == G_STATS) {
        if (!(f = fields_alloc(S_COUNT))) return -1;
        GdEntry e;
        if (stat(b, size, S_RUPEE, &e)) {
            s32 v = (s32)gd_u32(b, e.slot);
            if (v >= 0) field_int(&f[n++], "Rupees", STAT[S_RUPEE].path, v, 0, v > 999999 ? v : 999999, true);
        }
        if (stat(b, size, S_LIFE, &e)) {
            s32 q = (s32)gd_u32(b, e.slot);
            if (q % 4 == 0 && q >= 4 && q <= 160) field_int(&f[n++], "Heart containers", "hearts", q / 4, 1, 40, true);
            else if (q >= 4 && q <= 160) field_int(&f[n++], "Hearts, in quarters (4 = 1 heart)", "quarters", q, 4, 160, true);
        }
        if (stat(b, size, S_STAMINA, &e)) {
            float s = as_float(gd_u32(b, e.slot));
            if (s >= 1000.0f && s <= 3000.0f && fmodf(s, 200.0f) == 0.0f)
                field_int(&f[n++], "Stamina, in fifths of a wheel (5 = 1 wheel)", "stamina", (s64)(s / 200.0f), 5, 15, true);
        }
        if (stat(b, size, S_ENERGY, &e)) {
            float s = as_float(gd_u32(b, e.slot));
            if (s >= 3000.0f && s <= 48000.0f && fmodf(s, 1000.0f) == 0.0f)
                field_int(&f[n++], "Zonai battery cells", "energy", (s64)(s / 1000.0f), 3, 48, true);
        }
        if (stat(b, size, S_PONY, &e)) {
            s32 v = (s32)gd_u32(b, e.slot);
            if (v >= 0) field_int(&f[n++], "Pony Points", STAT[S_PONY].path, v, 0, v > 999999 ? v : 999999, true);
        }
    } else if (add_group(g)) {
        Pouch p;
        bool unused;
        if (!pouch(b, size, g, &p) || first_free(b, &p, NULL, &unused) < 0) return 0; /* full: nothing can be added */
        if (!(f = fields_alloc(TOTK_ADDABLE_COUNT + 1))) return -1;
        char id[64];
        u32 free_slots = 0;
        char nm[NAME_LEN + 1];
        for (u32 i = 0; i < p.count; i++) free_slots += name_at(b, &p, i, nm) && !nm[0];
        field_int(&f[n], "Free slots (items past this are left out)", "free", 0, 0, 0, false);
        f[n].kind = FIELD_TEXT;
        snprintf(f[n++].text, sizeof(f->text), "%u", (unsigned)free_slots);
        for (int k = 0; k < TOTK_ADDABLE_COUNT; k++) {
            const ZeldaName *z = &TOTK_ADDABLE[k];
            bool present;
            if (z->cat != add_cat(g)) continue;
            first_free(b, &p, z->id, &present);
            if (present) continue;
            snprintf(id, sizeof(id), "a:%.50s", z->id);
            field_int(&f[n++], z->name, id, 0, 0, item_max(z->id), true);
        }
        if (n == 1) n = 0; /* everything is already there */
    } else {
        Pouch p;
        if (!pouch(b, size, g, &p)) return 0;
        if (!(f = fields_alloc((int)(p.count < 4096 ? p.count : 4096)))) return -1;
        char name[NAME_LEN + 1], id[64];
        for (u32 i = 0; i < p.count && i < 4096; i++) {
            if (!name_at(b, &p, i, name) || !countable(g, name) || strlen(name) > 50) continue;
            s32 v = (s32)gd_u32(b, p.nums + (size_t)i * 4);
            if (v < 1) continue;
            u32 max = item_max(name);
            const ZeldaName *z = zelda_name(TOTK_NAMES, TOTK_NAMES_COUNT, name);
            snprintf(id, sizeof(id), "%u:%.50s", (unsigned)i, name);
            field_int(&f[n++], z ? z->name : name, id, v, 1, (u32)v > max ? (s64)v : (s64)max, true);
        }
    }
    if (!n) { free(f); return 0; }
    *out = f;
    return n;
}

static void totk_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (!gd_check(b, size) || g < 0 || g >= G_COUNT) return;
    Pouch p;
    bool have_pouch = g != G_STATS && pouch(b, size, g, &p);
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || x->value < x->min || x->value > x->max || x->value < 0 || x->value > 0x7FFFFFFF) continue;
        GdEntry e;
        if (g == G_STATS) {
            if (!strcmp(x->id, STAT[S_RUPEE].path) && stat(b, size, S_RUPEE, &e)) gd_set_u32(b, e.slot, (u32)x->value);
            else if (!strcmp(x->id, STAT[S_PONY].path) && stat(b, size, S_PONY, &e)) gd_set_u32(b, e.slot, (u32)x->value);
            else if (!strcmp(x->id, "hearts") && x->value <= 40 && stat(b, size, S_LIFE, &e)) gd_set_u32(b, e.slot, (u32)x->value * 4);
            else if (!strcmp(x->id, "quarters") && stat(b, size, S_LIFE, &e)) gd_set_u32(b, e.slot, (u32)x->value);
            else if (!strcmp(x->id, "stamina") && x->value <= 15 && stat(b, size, S_STAMINA, &e))
                gd_set_u32(b, e.slot, float_bits((float)x->value * 200.0f));
            else if (!strcmp(x->id, "energy") && x->value <= 48 && stat(b, size, S_ENERGY, &e))
                gd_set_u32(b, e.slot, float_bits((float)x->value * 1000.0f));
        } else if (have_pouch && add_group(g)) {
            if (x->value < 1 || strncmp(x->id, "a:", 2)) continue;
            const ZeldaName *z = addable(g, x->id + 2);
            if (z && x->value <= item_max(z->id)) add_item(b, size, g, &p, z->id, (u32)x->value);
        } else if (have_pouch) {
            char *end, name[NAME_LEN + 1];
            unsigned long i = strtoul(x->id, &end, 10);
            if (*end != ':' || i >= p.count || !name_at(b, &p, (u32)i, name) || strcmp(name, end + 1) || !countable(g, name)) continue;
            if (x->value >= 1) gd_set_u32(b, p.nums + i * 4, (u32)x->value);
        }
    }
}

static const char *const TOTK_GROUPS[G_COUNT] = {
    "Rupees, hearts, stamina and battery", "Materials", "Food (not meals)", "Arrows", "Zonai devices", "Key items with a count",
    "Add materials", "Add arrows", "Add Zonai devices",
};

const GameMod MOD_TOTK = { "Tears of the Kingdom", G_COUNT, TOTK_GROUPS, totk_check, totk_fields, totk_apply, "Max all", "", NULL, NULL };
