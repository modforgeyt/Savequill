// Tomodachi Life: Living the Dream, Player.sav (a gamedata .sav, see gdsav.h). The field names,
// the item lists and the way an item is given (quantity, then State = "Obtained" the first time)
// come from alexislours/ltd-save-editor and the TLModding web editor (AGPL-3.0); the code is
// our own and the lists are generated into ltd_lists.c.
#include "games.h"
#include "gdsav.h"
#include "ltd_lists.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LTD_MONEY "Player.Money"
#define LTD_MONEY_MAX 99999999 /* in cents: 999,999.99 */
#define LTD_QTY_MAX 99         /* our own limit; the game's isn't documented */
#define LTD_SLOTS 16           /* colour slots per clothing item and per clothing set */

enum { G_MONEY, G_FOOD, G_TREASURE, G_CLOTHES, G_SETS, G_ROOMS, G_COUNT };

static bool money(const u8 *b, size_t size, GdEntry *e)
{
    return gd_check(b, size) && gd_find(b, size, gd_hash(LTD_MONEY), e) && e->type == GD_UINT;
}

static bool ltd_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    GdEntry e;
    if (!gd_check(b, size)) { snprintf(err, errsz, "This isn't a gamedata save file (the header doesn't match)."); return false; }
    if (!money(b, size, &e)) { snprintf(err, errsz, "Player.sav has no money value of the expected type."); return false; }
    return true;
}

static u32 obtained(void) { return gd_hash("Obtained"); }

/* ---- items kept in two arrays: Player.<base>.State (enum hashes) and .OwnNum (ints) ---- */

typedef struct { size_t state, qty; u32 n; } Arrays;

static bool arrays(const u8 *b, size_t size, const char *base, Arrays *a)
{
    char path[96];
    GdEntry s, q;
    u32 ns, nq;
    snprintf(path, sizeof(path), "Player.%s.State", base);
    if (!gd_find(b, size, gd_hash(path), &s) || s.type != GD_ENUM_ARRAY) return false;
    snprintf(path, sizeof(path), "Player.%s.OwnNum", base);
    if (!gd_find(b, size, gd_hash(path), &q) || q.type != GD_INT_ARRAY) return false;
    if (!gd_array(b, size, &s, 4, &a->state, &ns) || !gd_array(b, size, &q, 4, &a->qty, &nq)) return false;
    a->n = ns < nq ? ns : nq;
    return true;
}

static s32 qty_at(const u8 *b, const Arrays *a, u32 i) { return (s32)gd_u32(b, a->qty + 4 * (size_t)i); }

/* Gives slot i the quantity v; the first time it's given, marks it obtained, as the game does. */
static void give_at(u8 *b, const Arrays *a, u32 i, s32 v)
{
    s32 prev = qty_at(b, a, i);
    gd_set_u32(b, a->qty + 4 * (size_t)i, (u32)v);
    if (prev <= 0 && v > 0) gd_set_u32(b, a->state + 4 * (size_t)i, obtained());
}

/* ---- items with their own entries: Player.<group>.<key>.State, .OwnNum, .IsNewlyOwned ---- */

typedef struct { GdEntry state, qty, fresh, seen; bool has_fresh, has_seen; } Own;

static bool own(const u8 *b, size_t size, const char *group, const LtdKeyed *k, Own *o)
{
    char path[128];
    snprintf(path, sizeof(path), "Player.%s.%s.State", group, k->key);
    if (!gd_find(b, size, gd_hash(path), &o->state) || o->state.type != GD_ENUM) return false;
    snprintf(path, sizeof(path), "Player.%s.%s.OwnNum", group, k->key);
    if (!gd_find(b, size, gd_hash(path), &o->qty) || o->qty.type != GD_INT) return false;
    snprintf(path, sizeof(path), "Player.%s.%s.IsNewlyOwned", group, k->key);
    o->has_fresh = gd_find(b, size, gd_hash(path), &o->fresh) && o->fresh.type == GD_BOOL;
    o->has_seen = k->mystery && gd_find(b, size, k->mystery, &o->seen) && o->seen.type == GD_BOOL;
    return true;
}

static void give_own(u8 *b, const Own *o, s32 v, bool rooms)
{
    s32 prev = (s32)gd_u32(b, o->qty.slot);
    gd_set_u32(b, o->qty.slot, (u32)v);
    if (prev <= 0 && v > 0) gd_set_u32(b, o->state.slot, obtained());
    if (rooms) {  /* the editor this follows also clears "new" and sets the first-seen switch */
        if (o->has_fresh) gd_set_u32(b, o->fresh.slot, 0);
        if (o->has_seen) gd_set_u32(b, o->seen.slot, 1);
    }
}

/* ---- fields ---- */

static void own_switch(Field *f, const char *label, const char *id, int have, int of)
{
    char l[96];
    if (of > 1 && have > 0 && have < of) snprintf(l, sizeof(l), "%s (%d of %d colours)", label, have, of);
    else snprintf(l, sizeof(l), "%s", label);
    field_int(f, l, id, 0, 0, 1, true);
    if (have >= of) {
        f->kind = FIELD_TEXT;  /* already owned; taking items away isn't offered */
        f->bulk = false;
        snprintf(f->text, sizeof(f->text), "Owned");
    } else {
        f->kind = FIELD_BOOL;
    }
}

static const char *array_base(int g) { return g == G_FOOD ? "FoodInfo" : g == G_CLOTHES ? "ClothInfo.OwnInfoArray" : "CoordinateInfo.OwnInfoArray"; }
static const LtdIndexed *array_list(int g, int *n)
{
    if (g == G_FOOD) { *n = LTD_FOODS_COUNT; return LTD_FOODS; }
    if (g == G_CLOTHES) { *n = LTD_CLOTHES_COUNT; return LTD_CLOTHES; }
    *n = LTD_SETS_COUNT;
    return LTD_SETS;
}

/* First slot of item it in its arrays, and how many slots it has; false if outside the arrays. */
static bool slots_of(int g, const LtdIndexed *it, const Arrays *a, u32 *first, int *count)
{
    u32 per = g == G_FOOD ? 1 : LTD_SLOTS;
    int c = g == G_FOOD ? 1 : it->colors;
    u64 end = (u64)it->index * per + (u64)c;
    if (c < 1 || end > a->n) return false;
    *first = it->index * per;
    *count = c;
    return true;
}

static int ltd_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    GdEntry e;
    if (!money(b, size, &e)) return 0;
    char id[24];
    if (g == G_MONEY) {
        Field *f = fields_alloc(1);
        if (!f) return -1;
        u32 v = gd_u32(b, e.slot);
        field_int(f, "Money, in cents (12345 = 123.45)", LTD_MONEY, v, 0, v > LTD_MONEY_MAX ? v : LTD_MONEY_MAX, true);
        *out = f;
        return 1;
    }
    if (g == G_FOOD || g == G_CLOTHES || g == G_SETS) {
        Arrays a;
        if (!arrays(b, size, array_base(g), &a)) return 0;
        int ln;
        const LtdIndexed *list = array_list(g, &ln);
        Field *f = fields_alloc(ln);
        if (!f) return -1;
        int n = 0;
        for (int k = 0; k < ln; k++) {
            u32 first;
            int c;
            if (!slots_of(g, &list[k], &a, &first, &c)) continue;
            snprintf(id, sizeof(id), "%c%d", g == G_FOOD ? 'f' : g == G_CLOTHES ? 'c' : 's', k);
            if (g == G_FOOD) {
                s32 v = qty_at(b, &a, first);
                if (v < 0) v = 0;
                field_int(&f[n++], list[k].name, id, v, 0, v > LTD_QTY_MAX ? v : LTD_QTY_MAX, true);
            } else {
                int have = 0;
                for (int j = 0; j < c; j++) have += qty_at(b, &a, first + (u32)j) > 0;
                own_switch(&f[n++], list[k].name, id, have, c);
            }
        }
        *out = f;
        return n;
    }
    if (g == G_TREASURE || g == G_ROOMS) {
        const LtdKeyed *list = g == G_TREASURE ? LTD_TREASURES : LTD_ROOMS;
        int ln = g == G_TREASURE ? LTD_TREASURES_COUNT : LTD_ROOMS_COUNT;
        Field *f = fields_alloc(ln);
        if (!f) return -1;
        int n = 0;
        for (int k = 0; k < ln; k++) {
            Own o;
            if (!own(b, size, g == G_TREASURE ? "GoodsInfo2" : "InteriorRoomStyleInfo", &list[k], &o)) continue;
            s32 v = (s32)gd_u32(b, o.qty.slot);
            if (v < 0) v = 0;
            snprintf(id, sizeof(id), "%c%d", g == G_TREASURE ? 't' : 'r', k);
            if (g == G_TREASURE) field_int(&f[n++], list[k].name, id, v, 0, v > LTD_QTY_MAX ? v : LTD_QTY_MAX, true);
            else own_switch(&f[n++], list[k].name, id, v > 0, 1);
        }
        *out = f;
        return n;
    }
    return 0;
}

static void ltd_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    GdEntry e;
    if (!money(b, size, &e)) return;
    Arrays a;
    bool have_arrays = (g == G_FOOD || g == G_CLOTHES || g == G_SETS) && arrays(b, size, array_base(g), &a);
    for (int i = 0; i < n; i++) {
        const Field *x = &f[i];
        if (!x->changed || x->value < x->min || x->value > x->max) continue;
        if (g == G_MONEY) {
            if (!strcmp(x->id, LTD_MONEY) && x->value <= 0xFFFFFFFFLL) gd_set_u32(b, e.slot, (u32)x->value);
            continue;
        }
        char *end;
        long k = strtol(x->id + 1, &end, 10);
        if (*end || k < 0 || x->value > 0x7FFFFFFF) continue;
        if (have_arrays) {
            int ln;
            const LtdIndexed *list = array_list(g, &ln);
            char want = g == G_FOOD ? 'f' : g == G_CLOTHES ? 'c' : 's';
            u32 first;
            int c;
            if (x->id[0] != want || k >= ln || !slots_of(g, &list[k], &a, &first, &c)) continue;
            if (g == G_FOOD) give_at(b, &a, first, (s32)x->value);
            else if (x->kind == FIELD_BOOL && x->value == 1)
                for (int j = 0; j < c; j++)
                    if (qty_at(b, &a, first + (u32)j) <= 0) give_at(b, &a, first + (u32)j, 1);
        } else if (g == G_TREASURE || g == G_ROOMS) {
            const LtdKeyed *list = g == G_TREASURE ? LTD_TREASURES : LTD_ROOMS;
            int ln = g == G_TREASURE ? LTD_TREASURES_COUNT : LTD_ROOMS_COUNT;
            Own o;
            if (x->id[0] != (g == G_TREASURE ? 't' : 'r') || k >= ln ||
                !own(b, size, g == G_TREASURE ? "GoodsInfo2" : "InteriorRoomStyleInfo", &list[k], &o)) continue;
            if (g == G_TREASURE) give_own(b, &o, (s32)x->value, false);
            else if (x->kind == FIELD_BOOL && x->value == 1 && (s32)gd_u32(b, o.qty.slot) <= 0) give_own(b, &o, 1, true);
        }
    }
}

static const char *const LTD_GROUPS[] = { "Money", "Food", "Treasures", "Clothes", "Clothing sets", "Interiors" };

const GameMod MOD_LTD = { "Tomodachi Life", G_COUNT, LTD_GROUPS, ltd_check, ltd_fields, ltd_apply, "Max all", "", NULL, NULL };
