/* Pokemon: Let's Go, Pikachu! and Let's Go, Eevee!: money and the bag. The block table, pouch
 * offsets and item word come from PKHeX (SaveBlockAccessor7b.cs, PlayerBag7b.cs, InventoryItem7b.cs,
 * Misc7b.cs) and were checked against both NX_Saves samples (all 21 CRCs match). */
#include "lgpe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LG_BI      0xB8600u   /* block table: 0x14 bytes, then 21 entries of len u32, id u16, crc u16 */
#define LG_MAGIC   0x42454546u /* "FEEB" at LG_BI + 0x10 */
#define LG_NBLOCKS 21
#define O_MONEY    (0x4C00u + 4) /* Misc block + 4 */
#define MONEY_MAX  9999999
#define COUNT_MASK (0x3FFu << 15)
#define NEW_FLAG   0x40000000u
#define STACK_MAX  999

static const u32 LG_OFS[LG_NBLOCKS] = {
    0x00000, 0x00E00, 0x01000, 0x01200, 0x02A00, 0x04C00, 0x05600, 0x05800, 0x05A00, 0x05C00, 0x45400,
    0x45600, 0x46600, 0x47800, 0x47A00, 0x4DC00, 0x4DE00, 0x4E000, 0x4E200, 0xB7A00, 0xB7C00 };
static const u32 LG_LEN[LG_NBLOCKS] = {
    0xD90, 0x200, 0x168, 0x1800, 0x20E8, 0x930, 0x4, 0x130, 0x12, 0x3F7A0, 0x8,
    0xE90, 0x10A4, 0xF0, 0x6010, 0x200, 0x98, 0x68, 0x69780, 0xB0, 0x940 };

typedef struct { const char *name; u32 off; int slots; const u16 *ids; const int *n; } Pouch;
static const Pouch POUCH[7] = {
    { "Medicine", 0x0000, 60, LGPE_MED, &LGPE_NMED },
    { "TMs", 0x00F0, 108, LGPE_TM, &LGPE_NTM },
    { "Candies", 0x02A0, 200, LGPE_CANDY, &LGPE_NCANDY },
    { "Power-ups", 0x05C0, 150, LGPE_POWER, &LGPE_NPOWER },
    { "Poke Balls", 0x0818, 50, LGPE_BALL, &LGPE_NBALL },
    { "Battle items", 0x08E0, 150, LGPE_BATTLE, &LGPE_NBATTLE },
    { "Items", 0x0B38, 150, LGPE_GENERAL, &LGPE_NGENERAL },
};
#define NPOUCH 7

u16 lgpe_crc16(const u8 *p, size_t n)
{
    static u16 t[256];
    static bool ready;
    if (!ready) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xA001u : c >> 1;
            t[i] = (u16)c;
        }
        ready = true;
    }
    u16 c = 0;
    for (size_t i = 0; i < n; i++) c = (u16)(t[(p[i] ^ c) & 0xFF] ^ (c >> 8));
    return c;
}

void lgpe_fix(u8 *b, size_t size)
{
    if (size != LGPE_SIZE) return;
    for (int i = 0; i < LG_NBLOCKS; i++)
        put16(b + LG_BI + 0x14 + i * 8 + 6, lgpe_crc16(b + LG_OFS[i], LG_LEN[i]));
}

static bool lgpe_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size != LGPE_SIZE) {
        snprintf(err, errsz, "This file is %zu bytes. A Let's Go save (savedata.bin) is %u bytes.", size, LGPE_SIZE);
        return false;
    }
    if (le32(b + LG_BI + 0x10) != LG_MAGIC) {
        snprintf(err, errsz, "This file doesn't have the Let's Go block table, so it isn't a Let's Go save.");
        return false;
    }
    for (int i = 0; i < LG_NBLOCKS; i++) {
        const u8 *e = b + LG_BI + 0x14 + i * 8;
        if (le32(e) != LG_LEN[i] || le16(e + 4) != i) {
            snprintf(err, errsz, "Block %d of this save isn't laid out like the Let's Go saves this editor knows, so it wasn't opened.", i);
            return false;
        }
        if (le16(e + 6) != lgpe_crc16(b + LG_OFS[i], LG_LEN[i])) {
            snprintf(err, errsz, "Block %d's checksum doesn't match, so the save is damaged or was changed by another "
                                 "tool. The game won't load it as it is.", i);
            return false;
        }
    }
    return true;
}

static const char *item_name(u16 id)
{
    int lo = 0, hi = LGPE_NITEMS - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (LGPE_ITEMS[mid].id == id) return LGPE_ITEMS[mid].name;
        if (LGPE_ITEMS[mid].id < id) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

static bool in_list(const u16 *ids, int n, u16 id)
{
    for (int i = 0; i < n; i++) if (ids[i] == id) return true;
    return false;
}

/* Most of one item the pouch holds: TMs, Mega Stones (battle items above 100) and key items are one each. */
static int item_max(int p, u16 id)
{
    if (p == 1) return 1;
    if (p == 5 && id > 100) return 1;
    if (p == 6 && !in_list(LGPE_GENERAL, LGPE_NGENERAL, id)) return 1;
    return STACK_MAX;
}

static int last_used(const u8 *b, const Pouch *P)
{
    int last = -1;
    for (int s = 0; s < P->slots; s++) if (le32(b + P->off + s * 4)) last = s;
    return last;
}

static bool owned(const u8 *b, const Pouch *P, u16 id)
{
    for (int s = 0; s < P->slots; s++) {
        u32 e = le32(b + P->off + s * 4);
        if (e && (e & 0x7FF) == id) return true;
    }
    return false;
}

static int lgpe_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (size != LGPE_SIZE || g < 0 || g > NPOUCH) return 0;
    Field *f = fields_alloc(g == 0 ? 1 : POUCH[g - 1].slots + 2);
    if (!f) return -1;
    int n = 0;
    if (g == 0) {
        u32 m = le32(b + O_MONEY);
        field_int(&f[n++], "Money", "m", m, 0, m > MONEY_MAX ? m : MONEY_MAX, true);
        *out = f;
        return n;
    }
    int p = g - 1;
    const Pouch *P = &POUCH[p];
    int have = 0, total = *P->n;
    for (int i = 0; i < total; i++) have += owned(b, P, P->ids[i]);
    Field *x = &f[n++];
    field_int(x, "Owned", "o", 0, 0, 0, false);
    x->kind = FIELD_TEXT;
    snprintf(x->text, sizeof(x->text), "%d of %d", have, total);
    if (have < total) {
        x = &f[n++];
        field_int(x, P->slots - (last_used(b, P) + 1) >= total - have ? "Add every missing item" :
                     "Add missing items (not all fit)", "a", 0, 0, 1, true);
        x->kind = FIELD_BOOL;
    }
    char label[96], id[16];
    for (int s = 0; s < P->slots; s++) {
        u32 e = le32(b + P->off + s * 4);
        if (!e) continue;
        u16 item = (u16)(e & 0x7FF);
        s64 c = (e >> 15) & 0x3FF;
        const char *nm = item_name(item);
        if (nm) snprintf(label, sizeof(label), "%s", nm);
        else snprintf(label, sizeof(label), "Item %u", (unsigned)item);
        snprintf(id, sizeof(id), "c%d", s);
        int mx = item_max(p, item);
        x = &f[n++];
        if (mx == 1 && c == 1) {
            field_int(x, label, id, 0, 0, 0, false);
            x->kind = FIELD_TEXT;
            snprintf(x->text, sizeof(x->text), "Owned");
        } else {
            field_int(x, label, id, c, c < 1 ? c : 1, c > mx ? c : mx, mx > 1);
        }
    }
    *out = f;
    return n;
}

static void add_missing(u8 *b, int p)
{
    const Pouch *P = &POUCH[p];
    int s = last_used(b, P) + 1;
    for (int i = 0; i < *P->n && s < P->slots; i++) {
        u16 id = P->ids[i];
        if (owned(b, P, id)) continue;
        put32(b + P->off + s * 4, (u32)id | ((u32)item_max(p, id) << 15) | NEW_FLAG);
        s++;
    }
}

static void lgpe_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size != LGPE_SIZE || g < 0 || g > NPOUCH) return;
    bool add = false;
    for (int k = 0; k < n; k++) {
        if (!f[k].changed || f[k].kind == FIELD_TEXT || f[k].value < f[k].min || f[k].value > f[k].max) continue;
        s64 v = f[k].value;
        if (g == 0) {
            if (!strcmp(f[k].id, "m") && v >= 0 && v <= 0xFFFFFFFFLL) put32(b + O_MONEY, (u32)v);
            continue;
        }
        const Pouch *P = &POUCH[g - 1];
        if (!strcmp(f[k].id, "a")) {
            if (f[k].kind == FIELD_BOOL && v == 1) add = true;
            continue;
        }
        if (f[k].id[0] != 'c' || !f[k].id[1]) continue;
        char *end;
        long s = strtol(f[k].id + 1, &end, 10);
        if (*end || s < 0 || s >= P->slots || v < 1 || v > 0x3FF) continue;
        u8 *e = b + P->off + s * 4;
        u32 w = le32(e);
        if (!w) continue; /* the slot was emptied: nothing to count */
        put32(e, (w & ~COUNT_MASK) | ((u32)v << 15));
    }
    if (add) add_missing(b, g - 1); /* after the counts, so new items go after the ones already there */
    lgpe_fix(b, size);
}

static const char *const LGPE_GROUPS[] = { "Money", "Medicine", "TMs", "Candies", "Power-ups", "Poke Balls",
                                           "Battle items", "Items" };

const GameMod MOD_LGPE = { "Pokemon: Let's Go", 1 + NPOUCH, LGPE_GROUPS, lgpe_check, lgpe_fields, lgpe_apply,
                           "Max all", "The block checksums are fixed before writing.", NULL, NULL };
