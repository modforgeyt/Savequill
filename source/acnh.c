// Animal Crossing: New Horizons player saves. Each player has VillagerN/personal.dat, encrypted
// with AES-128 in CTR mode; the key and counter come from a small random-number generator seeded
// by values in personalHeader.dat. Two regions of the decrypted file carry a Murmur3 hash each.
// Layouts, hash regions, the generator and the "encrypted number" format are facts from NHSE
// (Kurt "kwsch" and contributors, GPL-3.0, github.com/kwsch/NHSE), checked here against real
// saves from Viren070/NX_Saves.
//
// The editor keeps the header as it is and reuses its key, so only personal.dat is written, and an
// unedited save is written back byte for byte. main.dat (the island) is never touched.
#include "acnh.h"
#include "aes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- key, counter, cipher and hash ---------- */

typedef struct { u32 a, b, c, d; } Xs128;

static void xs_init(Xs128 *x, u32 seed)
{
    const u32 m = 0x6C078965u;
    x->a = m * (seed ^ (seed >> 30)) + 1;
    x->b = m * (x->a ^ (x->a >> 30)) + 2;
    x->c = m * (x->b ^ (x->b >> 30)) + 3;
    x->d = m * (x->c ^ (x->c >> 30)) + 4;
}

static u32 xs_next(Xs128 *x)
{
    u32 t = x->a;
    x->a = x->b;
    x->b = x->c;
    x->c = x->d;
    t ^= t << 11;
    t ^= t >> 8;
    x->d = t ^ x->d ^ (x->d >> 19);
    return x->d;
}

static void param(const u8 *hdr, int index, u8 out[16])
{
    u32 v[128];
    for (int i = 0; i < 128; i++) v[i] = le32(hdr + 0x100 + 4 * i);
    Xs128 x;
    xs_init(&x, v[v[index] & 0x7F]);
    u32 rolls = (v[v[index + 1] & 0x7F] & 0xF) + 1;
    for (u32 i = 0; i < rolls * 2; i++) xs_next(&x);
    for (int i = 0; i < 16; i++) out[i] = (u8)(xs_next(&x) >> 24);
}

void acnh_crypt(const u8 hdr[ACNH_HDR], u8 *data, size_t n)
{
    u8 key[16], ctr[16], ks[16];
    param(hdr, 0, key);
    param(hdr, 2, ctr);
    Aes128 a;
    aes128_init(&a, key);
    for (size_t off = 0; off < n; off += 16) {
        aes128_encrypt_block(&a, ctr, ks);
        size_t k = n - off < 16 ? n - off : 16;
        for (size_t i = 0; i < k; i++) data[off + i] ^= ks[i];
        for (int i = 15; i >= 0; i--) if (++ctr[i]) break;
    }
}

static u32 rotl(u32 v, int r) { return (v << r) | (v >> (32 - r)); }

u32 acnh_murmur3(const u8 *p, size_t n)
{
    u32 h = 0;
    for (size_t i = 0; i + 4 <= n; i += 4) {
        u32 k = le32(p + i) * 0xCC9E2D51u;
        h ^= rotl(k, 15) * 0x1B873593u;
        h = rotl(h, 13) * 5 + 0xE6546B64u;
    }
    h ^= (u32)n;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

/* ---------- layouts ---------- */

typedef struct {
    u32 size;                 /* personal.dat */
    u32 hash[2][2];           /* hash offset, length hashed after it */
    u32 pid, life, other, pocket, bank;
    u16 max_recipe;
    const char *game;         /* versions, for the screen */
} Layout;

enum { L10, L11, L12, L13, L14, L15, L16, L17, L19, L110, L111, L20, L30, NLAYOUTS };
static const Layout LAYOUTS[NLAYOUTS] = {
    [L10]  = { 0x6BC50, { { 0x108, 0x35AC4 }, { 0x35BD0, 0x3607C } }, 0x108 + 0xAF98, 0x108 + 0xBFD0, 0x35BD0, 0x04, 0x33014, 0x2A0, "1.0" },
    [L11]  = { 0x6BED0, { { 0x110, 0x35AFC }, { 0x35C10, 0x362BC } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x35C10, 0x10, 0x33024, 0x2C8, "1.1" },
    [L12]  = { 0x6D6C0, { { 0x110, 0x35D2C }, { 0x35E40, 0x3787C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x35E40, 0x10, 0x345E4, 0x2DA, "1.2" },
    [L13]  = { 0x6D6D0, { { 0x110, 0x35D2C }, { 0x35E40, 0x3788C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x35E40, 0x10, 0x345E4, 0x2DA, "1.3" },
    [L14]  = { 0x74420, { { 0x110, 0x35D2C }, { 0x35E40, 0x3E5DC } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x35E40, 0x10, 0x350C4, 0x2DA, "1.4" },
    [L15]  = { 0x76390, { { 0x110, 0x3693C }, { 0x36A50, 0x3F93C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x35244, 0x2E1, "1.5" },
    [L16]  = { 0x76CF0, { { 0x110, 0x3693C }, { 0x36A50, 0x4029C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x35244, 0x2E1, "1.6" },
    [L17]  = { 0x64140, { { 0x110, 0x3693C }, { 0x36A50, 0x2D6EC } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x22594, 0x308, "1.7 or 1.8" },
    [L19]  = { 0x64160, { { 0x110, 0x3693C }, { 0x36A50, 0x2D70C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x22594, 0x308, "1.9" },
    [L110] = { 0x64160, { { 0x110, 0x3693C }, { 0x36A50, 0x2D70C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x22594, 0x308, "1.10" },
    [L111] = { 0x64160, { { 0x110, 0x3693C }, { 0x36A50, 0x2D70C } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x22594, 0x3D6, "1.11" },
    [L20]  = { 0x6A520, { { 0x110, 0x3693C }, { 0x36A50, 0x33ACC } }, 0x110 + 0xAFA8, 0x110 + 0xBFE0, 0x36A50, 0x10, 0x24AFC, 0x430, "2.0" },
    [L30]  = { 0x74A40, { { 0x110, 0x37ACC }, { 0x37BE0, 0x3CE5C } }, 0x110 + 0xC138, 0x110 + 0xD170, 0x37BE0, 0x10, 0x2D69C, 0x430, "3.0" },
};

/* Header revision words: major, minor and the save revision range they cover. */
typedef struct { u32 major, minor; u16 rev_lo, rev_hi; u8 layout; } Rev;
static const Rev REVS[] = {
    { 0x00067, 0x0006F, 0, 0, L10 },   { 0x0006D, 0x00078, 1, 5, L11 },   { 0x20006, 0x20008, 6, 7, L12 },
    { 0x40002, 0x40008, 8, 9, L13 },   { 0x50001, 0x5000B, 10, 12, L14 }, { 0x60001, 0x6000C, 13, 14, L15 },
    { 0x70001, 0x70006, 15, 15, L16 }, { 0x74001, 0x74005, 16, 16, L17 }, { 0x78001, 0x78001, 17, 17, L17 },
    { 0x7C001, 0x7C006, 18, 18, L19 }, { 0x7D001, 0x7D004, 19, 19, L110 }, { 0x7E001, 0x7E001, 20, 21, L111 },
    { 0x80009, 0x80085, 22, 30, L20 }, { 0xA0002, 0xA0028, 31, 34, L30 },
};

static const Layout *layout_of(const u8 *hdr)
{
    u32 major = le32(hdr), minor = le32(hdr + 4);
    u16 unk1 = le16(hdr + 8), hrev = le16(hdr + 10), unk2 = le16(hdr + 12), rev = le16(hdr + 14);
    if (unk1 != 2 || hrev != 0 || unk2 != 2) return NULL;
    for (size_t i = 0; i < sizeof(REVS) / sizeof(*REVS); i++)
        if (REVS[i].major == major && REVS[i].minor == minor && rev >= REVS[i].rev_lo && rev <= REVS[i].rev_hi)
            return &LAYOUTS[REVS[i].layout];
    return NULL;
}

static bool hashes_ok(const u8 *d, const Layout *l)
{
    for (int i = 0; i < 2; i++)
        if (le32(d + l->hash[i][0]) != acnh_murmur3(d + l->hash[i][0] + 4, l->hash[i][1])) return false;
    return true;
}

static void hashes_fix(u8 *d, const Layout *l)
{
    for (int i = 0; i < 2; i++) put32(d + l->hash[i][0], acnh_murmur3(d + l->hash[i][0] + 4, l->hash[i][1]));
}

static u32 wallet_off(const Layout *l) { return l->other + l->pocket + 2 * (8 * 20 + 0x18); }
static u32 recipes_off(const Layout *l) { return l->other + l->bank + 0x10; }

/* ---------- encrypted numbers: value, adjust, shift, checksum ---------- */

static u8 enc_sum(u32 e) { return (u8)(e + (e >> 16) + (e >> 24) + (e >> 8) - 0x2D); }

static bool enc_read(const u8 *p, u32 *v)
{
    u32 e = le32(p);
    if (p[7] != enc_sum(e)) return false;
    int s = (p[6] + 3) & 31;
    *v = (s ? (e >> s) | (e << (32 - s)) : e) + 0x80E32B11u - le16(p + 4);
    return true;
}

static void enc_write(u8 *p, u32 v)
{
    u32 a = v + le16(p + 4) - 0x80E32B11u;
    int s = (p[6] + 3) & 31;
    u32 e = s ? (a << s) | (a >> (32 - s)) : a;
    put32(p, e);
    p[7] = enc_sum(e);
}

/* ---------- the editor ---------- */

static bool ac_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size < ACNH_HDR) { snprintf(err, errsz, "personalHeader.dat is missing or too short."); return false; }
    const Layout *l = layout_of(b);
    if (!l) { snprintf(err, errsz, "This game version isn't one the editor knows (it knows 1.0 to 3.0.3)."); return false; }
    if (size - ACNH_HDR != l->size) {
        snprintf(err, errsz, "personal.dat is %zu bytes, but version %s saves are %u bytes.", size - ACNH_HDR, l->game, (unsigned)l->size);
        return false;
    }
    u8 *d = malloc(l->size);
    if (!d) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(d, b + ACNH_HDR, l->size);
    acnh_crypt(b, d, l->size);
    bool ok = hashes_ok(d, l);
    free(d);
    if (!ok) snprintf(err, errsz, "personal.dat doesn't decrypt to a valid save (its checks don't match), so it was left alone.");
    return ok;
}

static bool ac_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    u8 *w = malloc(size);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(w, b, size);
    acnh_crypt(w, w + ACNH_HDR, size - ACNH_HDR);
    *out = w;
    *outn = size;
    return true;
}

static bool ac_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    const Layout *l = wn >= ACNH_HDR ? layout_of(w) : NULL;
    if (!l || wn - ACNH_HDR != l->size) { snprintf(err, errsz, "The edited copy is damaged."); return false; }
    u8 *o = malloc(l->size);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    hashes_fix(w + ACNH_HDR, l);
    memcpy(o, w + ACNH_HDR, l->size);
    acnh_crypt(w, o, l->size);
    *out = o;
    *outn = l->size;
    return true;
}

enum { G_MONEY, G_RECIPES, NGROUPS };

typedef struct { const char *id, *label; s64 max; bool bulk; } Money;
static const Money MONEY[] = {
    { "wallet", "Bells in the wallet", 99999, true },
    { "bank", "Bells in the bank (ABD)", 999999999, true },
    { "miles", "Nook Miles", 9999999, true },
    { "miles_total", "Nook Miles earned (total)", 9999999, false },
};
#define NMONEY ((int)(sizeof(MONEY) / sizeof(*MONEY)))

static u32 money_off(const Layout *l, int i)
{
    switch (i) {
        case 0: return wallet_off(l);
        case 1: return l->other + l->bank;
        case 2: return l->life + 0x5498;
        default: return l->life + 0x54A0;
    }
}

static bool recipe_skip(u16 id) { return id == 0x1CA || id == 0x1CD; } /* construction kits: story items */

static int ac_fields(const u8 *w, size_t wn, int g, Field **out)
{
    *out = NULL;
    const Layout *l = wn >= ACNH_HDR ? layout_of(w) : NULL;
    if (!l || wn - ACNH_HDR != l->size || g < 0 || g >= NGROUPS) return 0;
    const u8 *d = w + ACNH_HDR;
    Field *f = fields_alloc(g == G_MONEY ? NMONEY + 2 : ACNH_RECIPE_COUNT);
    if (!f) return -1;
    int c = 0;
    if (g == G_MONEY) {
        Field *x = &f[c++];
        x->kind = FIELD_TEXT;
        snprintf(x->label, sizeof(x->label), "Player");
        snprintf(x->id, sizeof(x->id), "name");
        /* UTF-16 name, up to 10 characters, shown as UTF-8 (pairs and control codes as '?'). */
        int k = 0;
        for (int i = 0; i < 10; i++) {
            u32 ch = le16(d + l->pid + 0x20 + 2 * i);
            if (!ch) break;
            if (ch < 0x20 || (ch >= 0xD800 && ch < 0xE000) || ch == 0x7F) ch = '?';
            if (ch < 0x80) {
                x->text[k++] = (char)ch;
            } else if (ch < 0x800) {
                x->text[k++] = (char)(0xC0 | (ch >> 6));
                x->text[k++] = (char)(0x80 | (ch & 0x3F));
            } else {
                x->text[k++] = (char)(0xE0 | (ch >> 12));
                x->text[k++] = (char)(0x80 | ((ch >> 6) & 0x3F));
                x->text[k++] = (char)(0x80 | (ch & 0x3F));
            }
        }
        x->text[k] = 0;   /* at most 30 bytes, and text holds 64 */
        x = &f[c++];
        x->kind = FIELD_TEXT;
        snprintf(x->label, sizeof(x->label), "Game version");
        snprintf(x->id, sizeof(x->id), "version");
        snprintf(x->text, sizeof(x->text), "%s", l->game);
        for (int i = 0; i < NMONEY; i++) {
            u32 v;
            x = &f[c++];
            if (!enc_read(d + money_off(l, i), &v)) {
                x->kind = FIELD_TEXT;
                snprintf(x->label, sizeof(x->label), "%s", MONEY[i].label);
                snprintf(x->id, sizeof(x->id), "%s", MONEY[i].id);
                snprintf(x->text, sizeof(x->text), "Can't read (left alone)");
                continue;
            }
            s64 max = MONEY[i].max > (s64)v ? MONEY[i].max : (s64)v;
            field_int(x, MONEY[i].label, MONEY[i].id, v, 0, max, MONEY[i].bulk);
        }
    } else {
        const u8 *bits = d + recipes_off(l);
        for (int i = 0; i < ACNH_RECIPE_COUNT; i++) {
            u16 id = ACNH_RECIPES[i].id;
            if (id > l->max_recipe || recipe_skip(id)) continue;
            Field *x = &f[c++];
            x->kind = FIELD_BOOL;
            x->value = (bits[id >> 3] >> (id & 7)) & 1;
            x->min = 0;
            x->max = 1;
            x->bulk = true;
            snprintf(x->label, sizeof(x->label), "%s", ACNH_RECIPES[i].name);
            snprintf(x->id, sizeof(x->id), "r%03X", id);
        }
    }
    if (c == 0) { free(f); return 0; }
    *out = f;
    return c;
}

static void ac_apply(u8 *w, size_t wn, int g, const Field *f, int n)
{
    const Layout *l = wn >= ACNH_HDR ? layout_of(w) : NULL;
    if (!l || wn - ACNH_HDR != l->size) return;
    u8 *d = w + ACNH_HDR;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].value < f[i].min || f[i].value > f[i].max) continue;
        if (g == G_MONEY && f[i].kind == FIELD_INT) {
            for (int k = 0; k < NMONEY; k++) {
                u32 old;
                if (strcmp(f[i].id, MONEY[k].id) != 0) continue;
                u8 *p = d + money_off(l, k);
                if (enc_read(p, &old) && f[i].value <= (MONEY[k].max > (s64)old ? MONEY[k].max : (s64)old))
                    enc_write(p, (u32)f[i].value);
            }
        } else if (g == G_RECIPES && f[i].kind == FIELD_BOOL && f[i].id[0] == 'r') {
            unsigned long id = strtoul(f[i].id + 1, NULL, 16);
            if (id > l->max_recipe || recipe_skip((u16)id)) continue;
            u8 *bits = d + recipes_off(l);
            u8 m = (u8)(1u << (id & 7));
            /* Known (first 0x100 bytes) and "new" (third 0x100 bytes), as the game marks a recipe it learns. */
            if (f[i].value) { bits[id >> 3] |= m; bits[0x200 + (id >> 3)] |= m; }
            else            { bits[id >> 3] &= (u8)~m; bits[0x200 + (id >> 3)] &= (u8)~m; }
        }
    }
}

static const char *const AC_GROUPS[] = { "Bells and Nook Miles", "DIY recipes" };
_Static_assert(sizeof(AC_GROUPS) / sizeof(*AC_GROUPS) == NGROUPS, "groups");

const GameMod MOD_ACNH = { "Animal Crossing: New Horizons", NGROUPS, AC_GROUPS, ac_check, ac_fields, ac_apply,
    "Max all",
    "Only this player's personal.dat is written, and its checks are fixed. Never go online with an edited island.",
    ac_load, ac_build };
