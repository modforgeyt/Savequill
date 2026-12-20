// Pokemon Sword/Shield, Scarlet/Violet and Legends: Arceus keep everything in one file, "main",
// in the format PKHeX (kwsch, GPL-3.0) calls SwishCrypto, written here from its description:
//  - the whole file but its last 32 bytes is XORed with a fixed 127-byte pad;
//  - the last 32 bytes are SHA-256 of a fixed 64-byte intro, the padded data and a fixed outro;
//  - under the pad is a list of blocks: a u32 key (plain), then a type byte, for objects a u32
//    length, for arrays a u32 count and a type byte, then the data. Everything after the key is
//    XORed with a stream from a xorshift seeded by the key.
// Checked against real saves of all three games: an unedited save is written back byte for byte.
//
// The work buffer is the file without its hash, with the pad and every block's stream removed in
// place, so it has the same layout. Only money and points are edited; Pokemon and items are left
// to PKHeX.
#include "games.h"
#include "sha256.h"
#include "pkmn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PK_MAX (64u * 1024u * 1024u)

static const u8 INTRO[64] = {
    0x9E, 0xC9, 0x9C, 0xD7, 0x0E, 0xD3, 0x3C, 0x44, 0xFB, 0x93, 0x03, 0xDC, 0xEB, 0x39, 0xB4, 0x2A,
    0x19, 0x47, 0xE9, 0x63, 0x4B, 0xA2, 0x33, 0x44, 0x16, 0xBF, 0x82, 0xA2, 0xBA, 0x63, 0x55, 0xB6,
    0x3D, 0x9D, 0xF2, 0x4B, 0x5F, 0x7B, 0x6A, 0xB2, 0x62, 0x1D, 0xC2, 0x1B, 0x68, 0xE5, 0xC8, 0xB5,
    0x3A, 0x05, 0x90, 0x00, 0xE8, 0xA8, 0x10, 0x3D, 0xE2, 0xEC, 0xF0, 0x0C, 0xB2, 0xED, 0x4F, 0x6D,
};
static const u8 OUTRO[64] = {
    0xD6, 0xC0, 0x1C, 0x59, 0x8B, 0xC8, 0xB8, 0xCB, 0x46, 0xE1, 0x53, 0xFC, 0x82, 0x8C, 0x75, 0x75,
    0x13, 0xE0, 0x45, 0xDF, 0x32, 0x69, 0x3C, 0x75, 0xF0, 0x59, 0xF8, 0xD9, 0xA2, 0x5F, 0xB2, 0x17,
    0xE0, 0x80, 0x52, 0xDB, 0xEA, 0x89, 0x73, 0x99, 0x75, 0x79, 0xAF, 0xCB, 0x2E, 0x80, 0x07, 0xE6,
    0xF1, 0x26, 0xE0, 0x03, 0x0A, 0xE6, 0x6F, 0xF6, 0x41, 0xBF, 0x7E, 0x59, 0xC2, 0xAE, 0x55, 0xFD,
};
static const u8 XP[0x7F] = {
    0xA0, 0x92, 0xD1, 0x06, 0x07, 0xDB, 0x32, 0xA1, 0xAE, 0x01, 0xF5, 0xC5, 0x1E, 0x84, 0x4F, 0xE3,
    0x53, 0xCA, 0x37, 0xF4, 0xA7, 0xB0, 0x4D, 0xA0, 0x18, 0xB7, 0xC2, 0x97, 0xDA, 0x5F, 0x53, 0x2B,
    0x75, 0xFA, 0x48, 0x16, 0xF8, 0xD4, 0x8A, 0x6F, 0x61, 0x05, 0xF4, 0xE2, 0xFD, 0x04, 0xB5, 0xA3,
    0x0F, 0xFC, 0x44, 0x92, 0xCB, 0x32, 0xE6, 0x1B, 0xB9, 0xB1, 0x2E, 0x01, 0xB0, 0x56, 0x53, 0x36,
    0xD2, 0xD1, 0x50, 0x3D, 0xDE, 0x5B, 0x2E, 0x0E, 0x52, 0xFD, 0xDF, 0x2F, 0x7B, 0xCA, 0x63, 0x50,
    0xA4, 0x67, 0x5D, 0x23, 0x17, 0xC0, 0x52, 0xE1, 0xA6, 0x30, 0x7C, 0x2B, 0xB6, 0x70, 0x36, 0x5B,
    0x2A, 0x27, 0x69, 0x33, 0xF5, 0x63, 0x7B, 0x36, 0x3F, 0x26, 0x9B, 0xA3, 0xED, 0x7A, 0x53, 0x00,
    0xA4, 0x48, 0xB3, 0x50, 0x9E, 0x14, 0xA0, 0x52, 0xDE, 0x7E, 0x10, 0x2B, 0x1B, 0x77, 0x6E,
};

/* ---------- the key stream ---------- */

typedef struct { u32 state; int c; } Xs;

static u32 xs_adv(u32 x)
{
    x ^= x << 2;
    x ^= x >> 15;
    x ^= x << 13;
    return x;
}

static void xs_init(Xs *x, u32 key)
{
    u32 s = key;
    for (u32 k = key; k; k &= k - 1) s = xs_adv(s); /* once per set bit */
    x->state = s;
    x->c = 0;
}

static u8 xs_next(Xs *x)
{
    u8 r = (u8)(x->state >> (8 * x->c));
    if (++x->c == 4) {
        x->c = 0;
        x->state = xs_adv(x->state);
    }
    return r;
}

/* Size of one value of a type, 0 if it isn't a value type. */
static u32 type_size(u8 t)
{
    switch (t) {
    case 3: case 8: case 12: return 1;
    case 9: case 13: return 2;
    case 10: case 14: case 16: return 4;
    case 11: case 15: case 17: return 8;
    default: return 0;
    }
}

/* XORs a byte with the stream. dec: the plain value is the result (reading the file); otherwise
 * the plain value is what's there now (writing it). Returns the plain value. */
static u8 x1(u8 *p, Xs *x, bool dec)
{
    u8 before = *p;
    *p ^= xs_next(x);
    return dec ? *p : before;
}

static u32 x4(u8 *p, Xs *x, bool dec)
{
    u32 v = 0;
    for (int i = 0; i < 4; i++) v |= (u32)x1(p + i, x, dec) << (8 * i);
    return v;
}

/* Removes (dec) or adds every block's stream in place, checking the layout as it goes. */
static bool crypt_blocks(u8 *p, size_t n, bool dec, int *count)
{
    size_t o = 0;
    int c = 0;
    while (o < n) {
        if (n - o < 5) return false;
        Xs x;
        xs_init(&x, le32(p + o));
        o += 4;
        u8 t = x1(p + o++, &x, dec);
        u64 len;
        if (t >= 1 && t <= 3) {
            len = 0;
        } else if (t == 4) {
            if (n - o < 4) return false;
            len = x4(p + o, &x, dec);
            o += 4;
        } else if (t == 5) {
            if (n - o < 5) return false;
            u64 cnt = x4(p + o, &x, dec);
            o += 4;
            u32 sz = type_size(x1(p + o++, &x, dec));
            if (!sz) return false;
            len = cnt * sz;
        } else {
            len = type_size(t);
            if (!len || t == 3) return false;
        }
        if (len > n - o) return false;
        for (size_t i = 0; i < len; i++) p[o + i] ^= xs_next(&x);
        o += (size_t)len;
        c++;
    }
    if (count) *count = c;
    return true;
}

static void pad_xor(u8 *p, size_t n)
{
    for (size_t i = 0; i < n; i++) p[i] ^= XP[i % sizeof(XP)];
}

static void make_hash(const u8 *padded, size_t n, u8 out[32])
{
    Sha256 s;
    sha256_init(&s);
    sha256_update(&s, INTRO, sizeof(INTRO));
    sha256_update(&s, padded, n);
    sha256_update(&s, OUTRO, sizeof(OUTRO));
    sha256_final(&s, out);
}

/* ---------- load and build ---------- */

static bool pk_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    *out = NULL;
    if (size < 32 + 5 || size > PK_MAX) { snprintf(err, errsz, "This isn't a Pokemon main save."); return false; }
    u8 h[32];
    make_hash(b, size - 32, h);
    if (memcmp(h, b + size - 32, 32)) {
        snprintf(err, errsz, "This isn't a Pokemon main save, or it's damaged (its hash doesn't match).");
        return false;
    }
    size_t n = size - 32;
    u8 *w = malloc(n);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(w, b, n);
    pad_xor(w, n);
    int c = 0;
    if (!crypt_blocks(w, n, true, &c) || c == 0) {
        free(w);
        snprintf(err, errsz, "This save's blocks couldn't be read. It may be damaged.");
        return false;
    }
    *out = w;
    *outn = n;
    return true;
}

static bool pk_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    u8 *o = malloc(wn + 32);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, w, wn);
    if (!crypt_blocks(o, wn, false, NULL)) {
        free(o);
        snprintf(err, errsz, "The save's blocks are damaged, so nothing was written.");
        return false;
    }
    pad_xor(o, wn);
    make_hash(o, wn, o + wn);
    *out = o;
    *outn = wn + 32;
    return true;
}

static bool pk_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    u8 *w;
    size_t wn;
    if (!pk_load(b, size, &w, &wn, err, errsz)) return false;
    free(w);
    return true;
}

/* ---------- values ---------- */

/* Finds a block in the work buffer: its type and where its data is. */
static bool find_block(const u8 *w, size_t wn, u32 key, u8 *type, size_t *off, size_t *len)
{
    size_t o = 0;
    while (o < wn) {
        if (wn - o < 5) return false;
        u32 k = le32(w + o);
        u8 t = w[o + 4];
        o += 5;
        u64 l;
        if (t >= 1 && t <= 3) {
            l = 0;
        } else if (t == 4) {
            if (wn - o < 4) return false;
            l = le32(w + o);
            o += 4;
        } else if (t == 5) {
            if (wn - o < 5) return false;
            u64 cnt = le32(w + o);
            u32 sz = type_size(w[o + 4]);
            o += 5;
            if (!sz) return false;
            l = cnt * sz;
        } else {
            l = type_size(t);
            if (!l) return false;
        }
        if (l > wn - o) return false;
        if (k == key) {
            *type = t;
            *off = o;
            *len = (size_t)l;
            return true;
        }
        o += (size_t)l;
    }
    return false;
}

enum { SWSH, SV, LA, NONE };

typedef struct {
    int game;
    const char *id, *name;
    u32 key;
    u8 type;      /* 10: a u32 block; 4: a field inside an object block */
    u32 at, width;/* object: offset and size (2 or 4) of the value */
    s64 max;
    bool bulk;
} PkVal;

static const PkVal VALS[] = {
    /* Sword and Shield */
    { SWSH, "swsh_money", "Money", 0x1B882B09, 4, 0x04, 4, 9999999, true },
    { SWSH, "swsh_bp", "Battle Points", 0x1B882B09, 4, 0x11C, 2, 9999, true },
    { SWSH, "swsh_watts", "Watts", 0xF25C070E, 4, 0xD0, 4, 9999999, true },
    /* Scarlet and Violet */
    { SV, "sv_money", "Money", 0x4F35D0DD, 10, 0, 4, 9999999, true },
    { SV, "sv_lp", "League Points", 0xADB4FE17, 10, 0, 4, 9999999, false },
    { SV, "sv_bbp", "Blueberry Points", 0x66A33824, 10, 0, 4, 999999, false },
    /* Legends: Arceus */
    { LA, "la_money", "Money", 0x3279D927, 10, 0, 4, 9999999, true },
};
#define NVALS ((int)(sizeof(VALS) / sizeof(*VALS)))

/* Which game wrote the save. The games share some block keys (Legends: Arceus also has a short
 * KMyStatus), so values are only looked for in their own game. */
static int which_game(const u8 *w, size_t wn)
{
    u8 t;
    size_t off, len;
    if (find_block(w, wn, 0x1B882B09, &t, &off, &len) && t == 4) return SWSH; /* KMisc */
    if (find_block(w, wn, 0x4F35D0DD, &t, &off, &len) && t == 10) return SV;  /* KMoney */
    if (find_block(w, wn, 0x3279D927, &t, &off, &len) && t == 10) return LA;  /* KMoney */
    return NONE;
}

/* Where a value is, if this save has it in the expected shape. */
static bool locate(const u8 *w, size_t wn, const PkVal *v, size_t *at)
{
    u8 t;
    size_t off, len;
    if (which_game(w, wn) != v->game) return false;
    if (!find_block(w, wn, v->key, &t, &off, &len) || t != v->type) return false;
    if (t == 10) {
        if (len != 4) return false;
        *at = off;
        return true;
    }
    if (len < v->at + v->width) return false;
    *at = off + v->at;
    return true;
}

static s64 get_val(const u8 *w, size_t at, u32 width)
{
    return width == 2 ? le16(w + at) : le32(w + at);
}

static const char *const PK_GROUPS[] = { "Money and points" };

static int pk_fields(const u8 *w, size_t wn, int g, Field **out)
{
    *out = NULL;
    if (g != 0) return 0;
    Field *f = fields_alloc(NVALS);
    if (!f) return -1;
    int c = 0;
    for (int i = 0; i < NVALS; i++) {
        size_t at;
        if (!locate(w, wn, &VALS[i], &at)) continue;
        s64 v = get_val(w, at, VALS[i].width);
        field_int(&f[c++], VALS[i].name, VALS[i].id, v, 0, v > VALS[i].max ? v : VALS[i].max, VALS[i].bulk);
    }
    if (!c) {
        free(f);
        return 0;
    }
    *out = f;
    return c;
}

static void pk_apply(u8 *w, size_t wn, int g, const Field *f, int n)
{
    if (g != 0) return;
    for (int j = 0; j < n; j++) {
        if (!f[j].changed) continue;
        for (int i = 0; i < NVALS; i++) {
            if (strcmp(f[j].id, VALS[i].id)) continue;
            size_t at;
            s64 v = f[j].value;
            if (!locate(w, wn, &VALS[i], &at)) break;
            s64 cur = get_val(w, at, VALS[i].width);
            if (v < 0 || v > (cur > VALS[i].max ? cur : VALS[i].max)) break; /* past what the game allows */
            if (VALS[i].width == 2) put16(w + at, (u16)v);
            else put32(w + at, (u32)v);
            break;
        }
    }
}

const GameMod MOD_PKMN = {
    .title = "Pokemon",
    .groups = 1,
    .group_names = PK_GROUPS,
    .check = pk_check,
    .fields = pk_fields,
    .apply = pk_apply,
    .bulk = "Max all",
    .save_note = "The save's SHA-256 hash is made again. Pokemon and items aren't changed (PKHeX can edit those).",
    .load = pk_load,
    .build = pk_build,
};

void pkmn_fix_hash(u8 *b, size_t size)
{
    if (size >= 32) make_hash(b, size - 32, b + size - 32);
}
