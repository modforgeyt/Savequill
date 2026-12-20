/* Hades: ProfileN.sav and ProfileN_Temp.sav. The file is "SGB1", an Adler-32 of everything after it,
 * a small header and an LZ4 block holding the game's Lua state in luabins form. The layout is the
 * one the open Hades save editors read (version 16), checked on the NX_Saves samples: every
 * checksum matches and the Lua state parses to its last byte.
 *
 * The editor works on the decompressed Lua state and compresses it again when saving. A save that
 * wasn't changed is written back as it was. */
#include "hades.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HD_VERSION  16
#define HD_MAX_FILE (16u << 20)
#define HD_MAX_RAW  (16u << 20)
#define HD_ROOM     1024u        /* room for keys added to the Resources table */
#define HD_DEPTH    64
#define W_MAGIC     0x31574448u  /* "HDW1": the work buffer */
#define W_HEAD      16u          /* magic, file size, raw length, raw room */

u32 hades_adler32(const u8 *p, size_t n)
{
    u32 a = 1, b = 0;
    while (n) {
        size_t k = n < 3800 ? n : 3800;
        n -= k;
        while (k--) { a += *p++; b += a; }
        a %= 65521u;
        b %= 65521u;
    }
    return (b << 16) | a;
}

/* ---- LZ4 block ---- */

/* How many bytes the block decompresses to, or false if it isn't a whole, valid block. */
static bool lz4_size(const u8 *s, size_t sn, size_t *out)
{
    size_t i = 0, o = 0;
    while (i < sn) {
        u8 t = s[i++];
        size_t ll = t >> 4;
        if (ll == 15) {
            u8 x;
            do { if (i >= sn) return false; x = s[i++]; ll += x; } while (x == 255);
        }
        if (ll > sn - i) return false;
        i += ll;
        o += ll;
        if (o > HD_MAX_RAW) return false;
        if (i == sn) break; /* the last sequence has no match */
        if (sn - i < 2) return false;
        size_t off = s[i] | (size_t)s[i + 1] << 8;
        i += 2;
        if (off == 0 || off > o) return false;
        size_t ml = t & 15;
        if (ml == 15) {
            u8 x;
            do { if (i >= sn) return false; x = s[i++]; ml += x; } while (x == 255);
        }
        o += ml + 4;
        if (o > HD_MAX_RAW) return false;
    }
    *out = o;
    return true;
}

/* Decompresses a block that lz4_size accepted into d (exactly its size). */
static void lz4_decode(const u8 *s, size_t sn, u8 *d)
{
    size_t i = 0, o = 0;
    while (i < sn) {
        u8 t = s[i++];
        size_t ll = t >> 4;
        if (ll == 15) { u8 x; do { x = s[i++]; ll += x; } while (x == 255); }
        memcpy(d + o, s + i, ll);
        i += ll;
        o += ll;
        if (i == sn) break;
        size_t off = s[i] | (size_t)s[i + 1] << 8;
        i += 2;
        size_t ml = t & 15;
        if (ml == 15) { u8 x; do { x = s[i++]; ml += x; } while (x == 255); }
        ml += 4;
        for (size_t k = 0; k < ml; k++, o++) d[o] = d[o - off]; /* may overlap */
    }
}

static size_t lz4_bound(size_t n) { return n + n / 255 + 16; }

static u8 *put_len(u8 *d, size_t n)
{
    while (n >= 255) { *d++ = 255; n -= 255; }
    *d++ = (u8)n;
    return d;
}

static u8 *put_seq(u8 *d, const u8 *lit, size_t ll, size_t off, size_t ml)
{
    u8 *t = d++;
    *t = (u8)((ll >= 15 ? 15 : ll) << 4);
    if (ll >= 15) d = put_len(d, ll - 15);
    memcpy(d, lit, ll);
    d += ll;
    if (ml) {
        *d++ = (u8)off;
        *d++ = (u8)(off >> 8);
        ml -= 4;
        *t |= (u8)(ml >= 15 ? 15 : ml);
        if (ml >= 15) d = put_len(d, ml - 15);
    }
    return d;
}

/* Greedy LZ4 compressor. Keeps the format's end rules: the last 5 bytes are literals and no
 * match starts in the last 12. d must hold lz4_bound(n). Returns the compressed size. */
static size_t lz4_encode(const u8 *s, size_t n, u8 *d)
{
    enum { HBITS = 14 };
    static u32 tab[1u << HBITS];
    u8 *o = d;
    size_t anchor = 0, i = 0;
    if (n >= 13) {
        for (size_t k = 0; k < (1u << HBITS); k++) tab[k] = 0xFFFFFFFFu;
        size_t mflimit = n - 12, last = n - 5;
        while (i < mflimit) {
            u32 v;
            memcpy(&v, s + i, 4);
            u32 h = (v * 2654435761u) >> (32 - HBITS);
            u32 c = tab[h];
            tab[h] = (u32)i;
            if (c != 0xFFFFFFFFu && i - c <= 65535 && !memcmp(s + c, s + i, 4)) {
                size_t ml = 4;
                while (i + ml < last && s[c + ml] == s[i + ml]) ml++;
                o = put_seq(o, s + anchor, i - anchor, i - c, ml);
                i += ml;
                anchor = i;
            } else {
                i++;
            }
        }
    }
    o = put_seq(o, s + anchor, n - anchor, 0, 0);
    return (size_t)(o - d);
}

/* ---- the file ---- */

typedef struct { size_t lua_len_at, lua_at; u32 lua_len; } HdLayout;

static bool hd_pstr(const u8 *b, size_t size, size_t *o)
{
    if (size - *o < 4) return false;
    u32 n = le32(b + *o);
    if (n > 4096 || n > size - *o - 4) return false;
    *o += 4 + n;
    return true;
}

static bool hd_layout(const u8 *b, size_t size, HdLayout *L)
{
    if (size < 64 || size > HD_MAX_FILE || memcmp(b, "SGB1", 4) || le32(b + 8) != HD_VERSION) return false;
    size_t o = 20; /* magic, checksum, version, timestamp */
    if (!hd_pstr(b, size, &o)) return false;      /* location */
    if (size - o < 14) return false;
    o += 14;                                      /* runs, meta points, shrine points, god mode, hell mode */
    if (size - o < 4) return false;
    u32 keys = le32(b + o);
    o += 4;
    if (keys > 1024) return false;
    for (u32 k = 0; k < keys; k++) if (!hd_pstr(b, size, &o)) return false;
    if (!hd_pstr(b, size, &o) || !hd_pstr(b, size, &o)) return false; /* map names */
    if (size - o < 4) return false;
    L->lua_len_at = o;
    L->lua_len = le32(b + o);
    L->lua_at = o + 4;
    return L->lua_len == size - L->lua_at;
}

/* ---- luabins ---- */

/* Skips one value. false if it runs off the end, nests too deep or has an unknown type. */
static bool lb_skip(const u8 *b, size_t n, size_t *o, int depth)
{
    if (*o >= n || depth > HD_DEPTH) return false;
    u8 t = b[(*o)++];
    switch (t) {
        case '-': case '0': case '1': return true;
        case 'N': if (n - *o < 8) return false; *o += 8; return true;
        case 'S': {
            if (n - *o < 4) return false;
            u32 l = le32(b + *o);
            if (l > n - *o - 4) return false;
            *o += 4 + l;
            return true;
        }
        case 'T': {
            if (n - *o < 8) return false;
            u64 pairs = (u64)le32(b + *o) + le32(b + *o + 4);
            *o += 8;
            if (pairs > (n - *o) / 2) return false;
            for (u64 k = 0; k < pairs; k++)
                if (!lb_skip(b, n, o, depth + 1) || !lb_skip(b, n, o, depth + 1)) return false;
            return true;
        }
        default: return false;
    }
}

static bool lb_is_key(const u8 *b, size_t n, size_t o, const char *key)
{
    size_t kl = strlen(key);
    return n - o >= 5 + kl && b[o] == 'S' && le32(b + o + 1) == kl && !memcmp(b + o + 5, key, kl);
}

/* t is the offset of a 'T' value. Finds the value stored under the string key: its offset in *v.
 * false if it isn't there (or the table is damaged). */
static bool lb_get(const u8 *b, size_t n, size_t t, const char *key, size_t *v)
{
    if (t >= n || b[t] != 'T' || n - t < 9) return false;
    u64 pairs = (u64)le32(b + t + 1) + le32(b + t + 5);
    size_t o = t + 9;
    for (u64 k = 0; k < pairs; k++) {
        bool hit = lb_is_key(b, n, o, key);
        if (!lb_skip(b, n, &o, 1)) return false;
        if (hit) { *v = o; return true; }
        if (!lb_skip(b, n, &o, 1)) return false;
    }
    return false;
}

/* The Resources table in GameState, as an offset in the Lua state. */
static bool lb_resources(const u8 *b, size_t n, size_t *res)
{
    if (n < 2 || b[0] < 1) return false;
    size_t gs;
    return lb_get(b, n, 1, "GameState", &gs) && lb_get(b, n, gs, "Resources", res) && *res < n && b[*res] == 'T';
}

/* ---- work buffer: header, the file as it was, then the Lua state with room after it ---- */

static u8 *w_file(u8 *w) { return w + W_HEAD; }
static u8 *w_raw(u8 *w) { return w + W_HEAD + le32(w + 4); }
static bool w_ok(const u8 *w, size_t wn)
{
    return wn >= W_HEAD && le32(w) == W_MAGIC && (u64)W_HEAD + le32(w + 4) + le32(w + 12) == wn &&
           le32(w + 8) <= le32(w + 12);
}

static bool hd_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    HdLayout L;
    if (!hd_layout(b, size, &L)) {
        snprintf(err, errsz, "This file isn't a Hades profile (SGB1, version %d).", HD_VERSION);
        return false;
    }
    if (le32(b + 4) != hades_adler32(b + 8, size - 8)) {
        snprintf(err, errsz, "This profile's checksum doesn't match, so it's damaged or was changed by another tool.");
        return false;
    }
    size_t rn;
    if (!lz4_size(b + L.lua_at, L.lua_len, &rn)) {
        snprintf(err, errsz, "This profile's game data doesn't unpack.");
        return false;
    }
    return true;
}

static bool hd_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    HdLayout L;
    size_t rn;
    if (!hd_layout(b, size, &L) || !lz4_size(b + L.lua_at, L.lua_len, &rn)) {
        snprintf(err, errsz, "This profile's game data doesn't unpack.");
        return false;
    }
    size_t room = rn + HD_ROOM, wn = W_HEAD + size + room;
    u8 *w = calloc(1, wn);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    put32(w, W_MAGIC);
    put32(w + 4, (u32)size);
    put32(w + 8, (u32)rn);
    put32(w + 12, (u32)room);
    memcpy(w_file(w), b, size);
    lz4_decode(b + L.lua_at, L.lua_len, w_raw(w));
    size_t o = 1, res;
    bool whole = true;
    for (u8 k = 0; k < w_raw(w)[0] && whole; k++) whole = lb_skip(w_raw(w), rn, &o, 0);
    if (!whole || o != rn || !lb_resources(w_raw(w), rn, &res)) {
        free(w);
        snprintf(err, errsz, "This profile's game data has no Resources table the editor can read.");
        return false;
    }
    *out = w;
    *outn = wn;
    return true;
}

static bool hd_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (!w_ok(w, wn)) { snprintf(err, errsz, "The edited profile is damaged."); return false; }
    const u8 *f = w_file(w);
    size_t fsize = le32(w + 4), rn = le32(w + 8);
    HdLayout L;
    size_t on;
    if (!hd_layout(f, fsize, &L) || !lz4_size(f + L.lua_at, L.lua_len, &on)) {
        snprintf(err, errsz, "The edited profile is damaged.");
        return false;
    }
    u8 *orig = malloc(on ? on : 1);
    if (!orig) { snprintf(err, errsz, "Out of memory."); return false; }
    lz4_decode(f + L.lua_at, L.lua_len, orig);
    bool same = on == rn && !memcmp(orig, w_raw(w), rn);
    free(orig);
    if (same) { /* nothing changed: the file as it was */
        if (!(*out = malloc(fsize))) { snprintf(err, errsz, "Out of memory."); return false; }
        memcpy(*out, f, fsize);
        *outn = fsize;
        return true;
    }
    size_t cap = L.lua_at + lz4_bound(rn);
    u8 *o = malloc(cap);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, f, L.lua_at);
    size_t cn = lz4_encode(w_raw(w), rn, o + L.lua_at);
    put32(o + L.lua_len_at, (u32)cn);
    put32(o + 4, hades_adler32(o + 8, L.lua_at + cn - 8));
    *out = o;
    *outn = L.lua_at + cn;
    return true;
}

static const struct { const char *key, *name; } RES[] = {
    { "MetaPoints", "Darkness" }, { "Gems", "Gemstones" }, { "LockKeys", "Chthonic Keys" },
    { "GiftPoints", "Nectar" }, { "SuperLockKeys", "Titan Blood" }, { "SuperGems", "Diamonds" },
    { "SuperGiftPoints", "Ambrosia" },
};
#define NRES (int)(sizeof(RES) / sizeof(*RES))
#define RES_MAX 9999999

static double get_num(const u8 *p) { double d; memcpy(&d, p, 8); return d; }

static int hd_fields(const u8 *w, size_t wn, int g, Field **out)
{
    *out = NULL;
    if (g != 0 || !w_ok(w, wn)) return 0;
    const u8 *raw = w + W_HEAD + le32(w + 4);
    size_t rn = le32(w + 8), res;
    if (!lb_resources(raw, rn, &res)) return 0;
    Field *f = fields_alloc(NRES);
    if (!f) return -1;
    for (int k = 0; k < NRES; k++) {
        size_t v;
        s64 x = 0;
        if (lb_get(raw, rn, res, RES[k].key, &v)) {
            if (v >= rn || raw[v] != 'N' || rn - v < 9) { /* not a number: leave it alone */
                field_int(&f[k], RES[k].name, RES[k].key, 0, 0, 0, false);
                f[k].kind = FIELD_TEXT;
                snprintf(f[k].text, sizeof(f[k].text), "Not a number");
                continue;
            }
            double d = get_num(raw + v + 1);
            x = d >= 0 && d < 1e15 ? (s64)d : 0;
        }
        field_int(&f[k], RES[k].name, RES[k].key, x, 0, x > RES_MAX ? x : RES_MAX, true);
    }
    *out = f;
    return NRES;
}

static void hd_apply(u8 *w, size_t wn, int g, const Field *f, int n)
{
    if (g != 0 || !w_ok(w, wn)) return;
    u8 *raw = w_raw(w);
    size_t room = le32(w + 12);
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind != FIELD_INT || f[i].value < 0 || f[i].value > f[i].max) continue;
        int k = 0;
        while (k < NRES && strcmp(RES[k].key, f[i].id)) k++;
        if (k == NRES) continue;
        size_t rn = le32(w + 8), res, v;
        if (!lb_resources(raw, rn, &res)) return;
        double d = (double)f[i].value;
        if (lb_get(raw, rn, res, RES[k].key, &v)) {
            if (v < rn && raw[v] == 'N' && rn - v >= 9) memcpy(raw + v + 1, &d, 8);
            continue;
        }
        /* not there yet: add "key" = number as the table's first pair */
        size_t kl = strlen(RES[k].key), add = 1 + 4 + kl + 1 + 8, at = res + 9;
        if (rn + add > room || le32(raw + res + 5) == 0xFFFFFFFFu) continue;
        memmove(raw + at + add, raw + at, rn - at);
        u8 *p = raw + at;
        *p++ = 'S';
        put32(p, (u32)kl); p += 4;
        memcpy(p, RES[k].key, kl); p += kl;
        *p++ = 'N';
        memcpy(p, &d, 8);
        put32(raw + res + 5, le32(raw + res + 5) + 1); /* one more hash pair */
        put32(w + 8, (u32)(rn + add));
    }
}

static const char *const HD_GROUPS[] = { "Resources" };

const GameMod MOD_HADES = { "Hades", 1, HD_GROUPS, hd_check, hd_fields, hd_apply, "Max all",
                            "The game data is packed again and the checksum fixed before writing.", hd_load, hd_build };
