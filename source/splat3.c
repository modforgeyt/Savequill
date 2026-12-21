// Splatoon 3 save.dat.
//
// The format is from Kalamar's s3save.py (https://github.com/CyriacFR/Kalamar, MIT License,
// Copyright (c) 2026 The Kalamar contributors). This is a new C version of it. It agrees with
// shadowninja108's notes in ShortCircuit (https://github.com/shadowninja108/ShortCircuit): the
// body is MessagePack with hashed keys inside sead-based encryption. Field names and limits
// match Flexlion's Splatoon 3 save editor (https://github.com/flexlion/flexlion.github.io).
//
//   save.dat  = seed u32le | check u32le | AES-256-CTR(key, counter) of the plaintext
//   key, counter = the top byte of each of the first 48 outputs of
//               sead::Random(T[sead::Random(seed).getU32() >> 27]) (32 key bytes, then 16 counter bytes)
//   check     = MurmurHash3_x86_32(encrypted body, seed) + the first output of that second generator
//   plaintext = "MS" 00 04 | game version u32be | MessagePack maps; map keys are
//               MurmurHash3_x86_32(name, 0) stored as integers
//   T         = 32 u32 values in the game's main; read from the player's own copy at run time.
#include "splat3.h"
#include "aes.h"
#include "gdsav.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const u8 PLAIN_MAGIC[4] = { 'M', 'S', 0, 4 };
#define S3_HDR 8      /* seed + check */
#define PLAIN_HDR 8   /* magic + version */
#define MP_MAX_DEPTH 48

const char *splat3_err(int e)
{
    switch (e) {
        case S3_OK: return "OK";
        case S3_SHORT: return "The file is too small to be a Splatoon 3 save.";
        case S3_BAD_CHECK: return "The checksum doesn't match. Either this isn't a Splatoon 3 save, or the key table "
                                  "isn't from this game version.";
        case S3_BAD_MAGIC: return "The save decrypted, but its inner header isn't one this app knows.";
        case S3_BAD_DATA: return "The save decrypted, but its contents didn't read cleanly.";
        case S3_NOMEM: return "Out of memory.";
    }
    return "Unknown error.";
}

/* ---------- sead::Random (matches open-ead/sead's seadRandom.cpp) ---------- */

typedef struct { u32 x, y, z, w; } SRand;

static void srand_init(SRand *r, u32 seed)
{
    const u32 m = 0x6C078965u;
    r->x = m * (seed ^ (seed >> 30)) + 1;
    r->y = m * (r->x ^ (r->x >> 30)) + 2;
    r->z = m * (r->y ^ (r->y >> 30)) + 3;
    r->w = m * (r->z ^ (r->z >> 30)) + 4;
}

static u32 srand_u32(SRand *r)
{
    u32 t = r->x ^ (r->x << 11);
    r->x = r->y;
    r->y = r->z;
    r->z = r->w;
    r->w = r->w ^ (r->w >> 19) ^ t ^ (t >> 8);
    return r->w;
}

/* -> key, counter and the second generator's first output (added to the checksum). */
static u32 derive(const u32 table[S3_TABLE_N], u32 seed, u8 key[32], u8 ctr[16])
{
    SRand a, b;
    srand_init(&a, seed);
    srand_init(&b, table[srand_u32(&a) >> 27]);
    u32 first = 0;
    for (int i = 0; i < 48; i++) {
        u32 v = srand_u32(&b);
        if (i == 0) first = v;
        if (i < 32) key[i] = (u8)(v >> 24);
        else ctr[i - 32] = (u8)(v >> 24);
    }
    return first;
}

/* ---------- MessagePack (only checked and walked; values are copied byte for byte) ---------- */

static u64 be(const u8 *p, int k)
{
    u64 v = 0;
    for (int j = 0; j < k; j++) v = v << 8 | p[j];
    return v;
}

/* Is there an integer at i? Its value (fails for unsigned values above INT64_MAX), its length
 * in bytes and its first byte. */
static bool mp_int_at(const u8 *b, size_t n, size_t i, s64 *v, size_t *len, u8 *fmt)
{
    if (i >= n) return false;
    u8 t = b[i];
    int k;
    bool sign = false;
    if (t <= 0x7F) { *v = t; *len = 1; *fmt = t; return true; }
    if (t >= 0xE0) { *v = (s64)t - 256; *len = 1; *fmt = t; return true; }
    switch (t) {
        case 0xCC: k = 1; break;
        case 0xCD: k = 2; break;
        case 0xCE: k = 4; break;
        case 0xCF: k = 8; break;
        case 0xD0: k = 1; sign = true; break;
        case 0xD1: k = 2; sign = true; break;
        case 0xD2: k = 4; sign = true; break;
        case 0xD3: k = 8; sign = true; break;
        default: return false;
    }
    if ((size_t)k > n - i - 1) return false;
    u64 u = be(b + i + 1, k);
    if (sign) {
        int bits = 8 * k;
        if (bits < 64 && (u >> (bits - 1))) u |= ~(u64)0 << bits; /* sign-extend */
        *v = (s64)u;
    } else {
        if (u > (u64)INT64_MAX) return false;
        *v = (s64)u;
    }
    *len = 1 + (size_t)k;
    *fmt = t;
    return true;
}

/* Skips one value at *i, checking that it stays inside n. */
static bool mp_skip(const u8 *b, size_t n, size_t *ip, int depth)
{
    size_t i = *ip;
    if (i >= n || depth > MP_MAX_DEPTH) return false;
    u8 t = b[i];
    u64 len = 0, items = 0;
    int hdr = 1;
    bool container = false, is_map = false;
    if (t <= 0x7F || t >= 0xE0 || t == 0xC0 || t == 0xC2 || t == 0xC3) { *ip = i + 1; return true; }
    if (t >= 0x80 && t <= 0x8F) { items = t & 15; container = is_map = true; }
    else if (t >= 0x90 && t <= 0x9F) { items = t & 15; container = true; }
    else if (t >= 0xA0 && t <= 0xBF) { len = t & 31; }
    else {
        int k;
        switch (t) {
            case 0xC4: case 0xD9: k = 1; break;
            case 0xC5: case 0xDA: k = 2; break;
            case 0xC6: case 0xDB: k = 4; break;
            case 0xDC: k = 2; container = true; break;
            case 0xDD: k = 4; container = true; break;
            case 0xDE: k = 2; container = is_map = true; break;
            case 0xDF: k = 4; container = is_map = true; break;
            case 0xCC: case 0xD0: len = 1; k = 0; break;
            case 0xCD: case 0xD1: len = 2; k = 0; break;
            case 0xCA: case 0xCE: case 0xD2: len = 4; k = 0; break;
            case 0xCB: case 0xCF: case 0xD3: len = 8; k = 0; break;
            default: return false; /* ext types and unused bytes: not something this app expects */
        }
        if ((size_t)k > n - i - 1) return false;
        if (k) {
            u64 c = be(b + i + 1, k);
            if (container) items = c;
            else len = c;
        }
        hdr = 1 + k;
    }
    i += (size_t)hdr;
    if (!container) {
        if (len > n - i) return false;
        *ip = i + (size_t)len;
        return true;
    }
    if (is_map) {
        if (items > (n - i) / 2) return false; /* every key and value takes at least a byte */
        items *= 2;
    } else if (items > n - i) {
        return false;
    }
    for (u64 k = 0; k < items; k++)
        if (!mp_skip(b, n, &i, depth + 1)) return false;
    *ip = i;
    return true;
}

/* A map's entry count; moves *ip past the map's header. */
static bool mp_map_head(const u8 *b, size_t n, size_t *ip, u64 *count)
{
    size_t i = *ip;
    if (i >= n) return false;
    u8 t = b[i];
    if (t >= 0x80 && t <= 0x8F) { *count = t & 15; *ip = i + 1; return true; }
    if (t == 0xDE && n - i > 2) { *count = be(b + i + 1, 2); *ip = i + 3; return true; }
    if (t == 0xDF && n - i > 4) { *count = be(b + i + 1, 4); *ip = i + 5; return true; }
    return false;
}

bool splat3_parse(const u8 *plain, size_t pn)
{
    if (!plain || pn <= PLAIN_HDR || memcmp(plain, PLAIN_MAGIC, 4) != 0) return false;
    size_t i = PLAIN_HDR;
    while (i < pn)
        if (!mp_skip(plain, pn, &i, 0)) return false;
    return i == pn;
}

u32 splat3_version(const u8 *plain) { return (u32)be(plain + 4, 4); }

/* Counts the values at path h[0..nh) inside the map at mi. *out = offset of the last one. */
static int path_count(const u8 *b, size_t n, size_t mi, const u32 *h, int nh, size_t *out)
{
    size_t i = mi;
    u64 cnt;
    if (!mp_map_head(b, n, &i, &cnt)) return 0;
    int c = 0;
    for (u64 k = 0; k < cnt; k++) {
        s64 kv;
        size_t klen;
        u8 kf;
        bool match = mp_int_at(b, n, i, &kv, &klen, &kf) && kv == (s64)h[0];
        if (!mp_skip(b, n, &i, 0)) return 0;
        if (match) {
            if (nh == 1) { c++; *out = i; }
            else c += path_count(b, n, i, h + 1, nh - 1, out);
        }
        if (!mp_skip(b, n, &i, 0)) return 0;
    }
    return c;
}

/* Offset of the one value at this path across every top-level map, or false. */
static bool find_path(const u8 *plain, size_t pn, const char *const *path, int np, size_t *off)
{
    if (np < 1 || np > 4 || !splat3_parse(plain, pn)) return false;
    u32 h[4];
    for (int k = 0; k < np; k++) h[k] = gd_hash(path[k]);
    int total = 0;
    size_t i = PLAIN_HDR;
    while (i < pn) {
        total += path_count(plain, pn, i, h, np, off);
        if (!mp_skip(plain, pn, &i, 0)) return false;
    }
    return total == 1;
}

bool splat3_get(const u8 *plain, size_t pn, const char *const *path, int np, s64 *value)
{
    size_t off, len;
    u8 fmt;
    return find_path(plain, pn, path, np, &off) && mp_int_at(plain, pn, off, value, &len, &fmt);
}

/* Encodes v, keeping the old format when the value fits it, so the file usually keeps its size. */
static size_t mp_put_int(u8 out[9], s64 v, u8 fmt)
{
    if (fmt <= 0x7F && v >= 0 && v <= 0x7F) { out[0] = (u8)v; return 1; }
    if (fmt >= 0xE0 && v >= -32 && v < 0) { out[0] = (u8)v; return 1; }
    static const struct { u8 f; int k; s64 lo, hi; } F[] = {
        { 0xCC, 1, 0, 0xFF }, { 0xCD, 2, 0, 0xFFFF }, { 0xCE, 4, 0, 0xFFFFFFFFLL }, { 0xCF, 8, 0, INT64_MAX },
        { 0xD0, 1, -128, 127 }, { 0xD1, 2, -32768, 32767 }, { 0xD2, 4, INT32_MIN, INT32_MAX },
        { 0xD3, 8, INT64_MIN, INT64_MAX },
    };
    int pick = -1;
    for (int j = 0; j < 8; j++)
        if (F[j].f == fmt && v >= F[j].lo && v <= F[j].hi) pick = j;
    if (pick < 0) {
        if (v >= 0 && v <= 0x7F) { out[0] = (u8)v; return 1; }
        if (v >= -32 && v < 0) { out[0] = (u8)v; return 1; }
        for (int j = v >= 0 ? 0 : 4; j < (v >= 0 ? 4 : 8); j++)
            if (v >= F[j].lo && v <= F[j].hi) { pick = j; break; }
    }
    out[0] = F[pick].f;
    u64 u = (u64)v;
    for (int j = 0; j < F[pick].k; j++) out[1 + j] = (u8)(u >> (8 * (F[pick].k - 1 - j)));
    return 1 + (size_t)F[pick].k;
}

bool splat3_set(S3Work *w, const char *const *path, int np, s64 value)
{
    size_t off, len;
    s64 old;
    u8 fmt, enc[9];
    if (!w || !find_path(w->plain, w->pn, path, np, &off) || !mp_int_at(w->plain, w->pn, off, &old, &len, &fmt))
        return false;
    size_t el = mp_put_int(enc, value, fmt);
    size_t nn = w->pn - len + el;
    u8 *p = malloc(nn);
    if (!p) return false;
    memcpy(p, w->plain, off);
    memcpy(p + off, enc, el);
    memcpy(p + off + el, w->plain + off + len, w->pn - off - len);
    s64 back;
    if (!splat3_parse(p, nn) || !splat3_get(p, nn, path, np, &back) || back != value) { free(p); return false; }
    free(w->plain);
    w->plain = p;
    w->pn = nn;
    return true;
}

/* ---------- the file ---------- */

int splat3_decode(const u32 table[S3_TABLE_N], const u8 *file, size_t n, u8 **plain, size_t *pn)
{
    *plain = NULL;
    *pn = 0;
    if (!file || n < S3_HDR + PLAIN_HDR + 1) return S3_SHORT;
    u32 seed = le32(file), check = le32(file + 4);
    u8 key[32], ctr[16];
    u32 first = derive(table, seed, key, ctr);
    if (murmur3_32(file + S3_HDR, n - S3_HDR, seed) + first != check) return S3_BAD_CHECK;
    u8 *p = malloc(n - S3_HDR);
    if (!p) return S3_NOMEM;
    aes256_ctr(key, ctr, file + S3_HDR, p, n - S3_HDR);
    if (memcmp(p, PLAIN_MAGIC, 4) != 0) { free(p); return S3_BAD_MAGIC; }
    if (!splat3_parse(p, n - S3_HDR)) { free(p); return S3_BAD_DATA; }
    *plain = p;
    *pn = n - S3_HDR;
    return S3_OK;
}

int splat3_encode(const u32 table[S3_TABLE_N], u32 seed, const u8 *plain, size_t pn, u8 **out, size_t *outn)
{
    *out = NULL;
    *outn = 0;
    if (!splat3_parse(plain, pn)) return S3_BAD_DATA;
    u8 *f = malloc(pn + S3_HDR);
    if (!f) return S3_NOMEM;
    u8 key[32], ctr[16];
    u32 first = derive(table, seed, key, ctr);
    aes256_ctr(key, ctr, plain, f + S3_HDR, pn);
    put32(f, seed);
    put32(f + 4, murmur3_32(f + S3_HDR, pn, seed) + first);
    *out = f;
    *outn = pn + S3_HDR;
    return S3_OK;
}

int splat3_encode_checked(const u32 table[S3_TABLE_N], u32 seed, const u8 *plain, size_t pn, u8 **out, size_t *outn)
{
    int e = splat3_encode(table, seed, plain, pn, out, outn);
    if (e != S3_OK) return e;
    u8 *back = NULL;
    size_t bn = 0;
    e = splat3_decode(table, *out, *outn, &back, &bn);
    if (e == S3_OK && (bn != pn || memcmp(back, plain, pn) != 0)) e = S3_BAD_DATA;
    free(back);
    if (e != S3_OK) { free(*out); *out = NULL; *outn = 0; }
    return e;
}

/* ---------- finding the key table in main ---------- */

static bool lz4_block(const u8 *src, size_t sn, u8 *dst, size_t dn)
{
    size_t i = 0, o = 0;
    while (i < sn) {
        u8 t = src[i++];
        size_t lit = t >> 4;
        if (lit == 15) {
            u8 x;
            do {
                if (i >= sn) return false;
                x = src[i++];
                lit += x;
                if (lit > dn) return false;
            } while (x == 255);
        }
        if (lit > sn - i || lit > dn - o) return false;
        memcpy(dst + o, src + i, lit);
        o += lit;
        i += lit;
        if (i >= sn) break; /* the last sequence has no match */
        if (sn - i < 2) return false;
        size_t off = (size_t)src[i] | (size_t)src[i + 1] << 8;
        i += 2;
        if (off == 0 || off > o) return false;
        size_t m = t & 15;
        if (m == 15) {
            u8 x;
            do {
                if (i >= sn) return false;
                x = src[i++];
                m += x;
                if (m > dn) return false;
            } while (x == 255);
        }
        m += 4;
        if (m > dn - o) return false;
        for (size_t j = 0; j < m; j++, o++) dst[o] = dst[o - off];
    }
    return o == dn;
}

typedef struct { u32 file_off, mem_off, size, csize; bool compressed; } NsoSeg;

#define NSO_MAX_SEG (512u << 20)

static u8 *nso_segment(const u8 *nso, size_t n, const NsoSeg *s, char *err, size_t errsz)
{
    size_t stored = s->compressed ? s->csize : s->size;
    if (s->size == 0 || s->size > NSO_MAX_SEG || s->file_off > n || stored > n - s->file_off) {
        snprintf(err, errsz, "The main file is damaged or cut short.");
        return NULL;
    }
    u8 *d = malloc(s->size);
    if (!d) { snprintf(err, errsz, "Not enough memory to read the main file."); return NULL; }
    if (!s->compressed) memcpy(d, nso + s->file_off, s->size);
    else if (!lz4_block(nso + s->file_off, s->csize, d, s->size)) {
        free(d);
        snprintf(err, errsz, "The main file is damaged (a segment didn't unpack).");
        return NULL;
    }
    return d;
}

/* Finds the key table's address (as a memory offset in main) from the code segment. */
static bool find_table(const u8 *text, u32 text_mem_off, u32 text_size, u64 *addr, char *err, size_t errsz)
{
    /* The code that picks the table entry: lsr wN, wN, #27 then ldr wT, [xB, wN, uxtw #2], with xB
     * set by adrp + add, a little after a sead::Random initialiser (movk wX, #0x6c07, lsl #16). */
    u64 found[8];
    int nfound = 0;
    bool too_many = false;
    for (size_t a = 96; a + 8 <= text_size; a += 4) {
        u32 lsr = le32(text + a);
        if ((lsr & 0xFFFFFC00u) != 0x531B7C00u || (lsr & 31) != ((lsr >> 5) & 31)) continue;
        u32 reg = lsr & 31, ldr = le32(text + a + 4);
        if ((ldr & 0xFFE0FC00u) != 0xB8605800u || ((ldr >> 16) & 31) != reg) continue;
        u32 base = (ldr >> 5) & 31;
        bool movk = false;
        for (int k = 0; k < 24; k++)
            if ((le32(text + a - 96 + 4 * (size_t)k) & 0xFFFFFFE0u) == 0x72AD80E0u) movk = true;
        if (!movk) continue;
        bool have_lo = false, have_page = false;
        u64 lo = 0, page = 0;
        for (int k = 23; k >= 0; k--) {
            u32 w = le32(text + a - 96 + 4 * (size_t)k);
            u64 pc = (u64)text_mem_off + a - 96 + 4 * (u64)k;
            if (!have_lo && (w & 0xFFC00000u) == 0x91000000u && (w & 31) == base && ((w >> 5) & 31) == base) {
                lo = (w >> 10) & 0xFFF;
                have_lo = true;
            } else if (have_lo && (w & 0x9F00001Fu) == (0x90000000u | base)) {
                s64 imm = (s64)(((w >> 29) & 3) | (((w >> 5) & 0x7FFFF) << 2));
                if (imm & (1 << 20)) imm -= 1 << 21;
                page = (u64)((s64)(pc & ~(u64)0xFFF) + imm * 4096);
                have_page = true;
                break;
            }
        }
        if (!have_page) continue;
        u64 at = page + lo;
        bool seen = false;
        for (int j = 0; j < nfound; j++) if (found[j] == at) seen = true;
        if (!seen) {
            if (nfound < 8) found[nfound++] = at;
            else too_many = true;
        }
    }
    if (nfound != 1 || too_many) {
        snprintf(err, errsz, nfound == 0 ? "The key table wasn't found in the game's code. It may be from a game "
                                           "version this app doesn't know."
                                         : "The game's code has more than one place that looks like the key table.");
        return false;
    }
    *addr = found[0];
    return true;
}

/* Which segment holds 4 * S3_TABLE_N bytes at addr, or -1. */
static int table_segment(u64 addr, const u32 mem_off[3], const u32 size[3])
{
    for (int k = 0; k < 3; k++)
        if (addr >= mem_off[k] && addr + 4 * S3_TABLE_N <= (u64)mem_off[k] + size[k]) return k;
    return -1;
}

bool splat3_table_from_main(const u8 *nso, size_t n, u32 table[S3_TABLE_N], char *err, size_t errsz)
{
    if (!nso || n < 0x100 || memcmp(nso, "NSO0", 4) != 0) {
        snprintf(err, errsz, "This isn't the game's main file (it should start with NSO0).");
        return false;
    }
    u32 flags = le32(nso + 0xC);
    NsoSeg seg[3];
    u32 mo[3], sz[3];
    for (int k = 0; k < 3; k++) {
        seg[k].file_off = le32(nso + 0x10 + 0x10 * k);
        seg[k].mem_off = le32(nso + 0x14 + 0x10 * k);
        seg[k].size = le32(nso + 0x18 + 0x10 * k);
        seg[k].csize = le32(nso + 0x60 + 4 * k);
        seg[k].compressed = (flags >> k) & 1;
        mo[k] = seg[k].mem_off;
        sz[k] = seg[k].size;
    }
    u8 *text = nso_segment(nso, n, &seg[0], err, errsz);
    if (!text) return false;
    u64 addr;
    if (!find_table(text, seg[0].mem_off, seg[0].size, &addr, err, errsz)) { free(text); return false; }
    int sk = table_segment(addr, mo, sz);
    if (sk < 0) {
        free(text);
        snprintf(err, errsz, "The key table's address is outside the main file.");
        return false;
    }
    if (sk != 0) { /* free the code first, so less memory is in use at once */
        free(text);
        text = NULL;
    }
    u8 *d = sk == 0 ? text : nso_segment(nso, n, &seg[sk], err, errsz);
    if (!d) return false;
    size_t off = (size_t)(addr - seg[sk].mem_off);
    for (int k = 0; k < S3_TABLE_N; k++) table[k] = le32(d + off + 4 * (size_t)k);
    free(d);
    return true;
}

/* Checks that the segments lie inside the image and in order (code, read-only data, data). */
static bool image_ok(size_t n, const u32 off[3], const u32 size[3], char *err, size_t errsz)
{
    for (int k = 0; k < 3; k++)
        if (size[k] == 0 || off[k] > n || size[k] > n - off[k] || (k && off[k] < (u64)off[k - 1] + size[k - 1])) {
            snprintf(err, errsz, "The game's memory couldn't be read in full.");
            return false;
        }
    return true;
}

bool splat3_table_from_image(const u8 *img, size_t n, const u32 off[3], const u32 size[3], u32 table[S3_TABLE_N],
                             char *err, size_t errsz)
{
    if (!img || !image_ok(n, off, size, err, errsz)) return false;
    u64 addr;
    if (!find_table(img + off[0], off[0], size[0], &addr, err, errsz)) return false;
    int sk = table_segment(addr, off, size);
    if (sk < 0) { snprintf(err, errsz, "The key table's address is outside the game's code."); return false; }
    for (int k = 0; k < S3_TABLE_N; k++) table[k] = le32(img + (size_t)addr + 4 * (size_t)k);
    return true;
}

/* Looks for the ability list in one segment. 1 found, 0 not there, -1 damaged (err set). */
static int find_abilities(const u8 *d, size_t size, char *out, size_t outsz, char *err, size_t errsz)
{
    static const char FIRST[] = "None = -1 , MainInk_Save = 0";
    for (size_t i = 0; i + sizeof(FIRST) - 1 <= size; i++) {
        if (d[i] != 'N' || memcmp(d + i, FIRST, sizeof(FIRST) - 1) != 0) continue;
        size_t j = i;
        while (j < size && d[j] && j - i < outsz - 1 && d[j] >= 0x20 && d[j] < 0x7F) j++;
        if (j >= size || d[j] != 0) { snprintf(err, errsz, "The ability list in the game is cut short or too long."); return -1; }
        memcpy(out, d + i, j - i);
        out[j - i] = 0;
        return 1;
    }
    return 0;
}

bool splat3_abilities_from_main(const u8 *nso, size_t n, char *out, size_t outsz, char *err, size_t errsz)
{
    if (!nso || n < 0x100 || memcmp(nso, "NSO0", 4) != 0 || outsz < 2) {
        snprintf(err, errsz, "This isn't the game's main file (it should start with NSO0).");
        return false;
    }
    u32 flags = le32(nso + 0xC);
    for (int k = 1; k < 3; k++) { /* read-only data, then data */
        NsoSeg s = { le32(nso + 0x10 + 0x10 * k), le32(nso + 0x14 + 0x10 * k), le32(nso + 0x18 + 0x10 * k),
                     le32(nso + 0x60 + 4 * k), (flags >> k) & 1 };
        u8 *d = nso_segment(nso, n, &s, err, errsz);
        if (!d) return false;
        int r = find_abilities(d, s.size, out, outsz, err, errsz);
        free(d);
        if (r) return r > 0;
    }
    snprintf(err, errsz, "The ability list wasn't found in this main file.");
    return false;
}

bool splat3_abilities_from_image(const u8 *img, size_t n, const u32 off[3], const u32 size[3], char *out, size_t outsz,
                                 char *err, size_t errsz)
{
    if (!img || outsz < 2 || !image_ok(n, off, size, err, errsz)) return false;
    for (int k = 1; k < 3; k++) {
        int r = find_abilities(img + off[k], size[k], out, outsz, err, errsz);
        if (r) return r > 0;
    }
    snprintf(err, errsz, "The ability list wasn't found in the game's memory.");
    return false;
}

/* ---------- adding items to the ownership maps ---------- */

typedef struct { u8 *b; size_t n, cap; bool bad; } Buf;

static void put(Buf *o, const void *p, size_t k)
{
    if (o->bad) return;
    if (k > o->cap - o->n) {
        size_t nc = o->cap ? o->cap : 4096;
        while (nc - o->n < k) {
            if (nc > ((size_t)1 << 30)) { o->bad = true; return; }
            nc *= 2;
        }
        u8 *g = realloc(o->b, nc);
        if (!g) { o->bad = true; return; }
        o->b = g;
        o->cap = nc;
    }
    memcpy(o->b + o->n, p, k);
    o->n += k;
}

static void put_int(Buf *o, s64 v, u8 fmt) /* fmt 0: the smallest encoding, as the game writes new values */
{
    u8 e[9];
    put(o, e, mp_put_int(e, v, fmt));
}

static void put_u8(Buf *o, u8 c) { put(o, &c, 1); }

static void put_key(Buf *o, const char *name) /* the game writes field-name keys as uint32 */
{
    u32 h = gd_hash(name);
    u8 e[5] = { 0xCE, (u8)(h >> 24), (u8)(h >> 16), (u8)(h >> 8), (u8)h };
    put(o, e, 5);
}

static void put_map_head(Buf *o, u64 count, u8 fmt)
{
    if (fmt == 0xDE && count <= 0xFFFF) { u8 e[3] = { 0xDE, (u8)(count >> 8), (u8)count }; put(o, e, 3); return; }
    if (fmt == 0xDF || count > 0xFFFF) {
        u8 e[5] = { 0xDF, (u8)(count >> 24), (u8)(count >> 16), (u8)(count >> 8), (u8)count };
        put(o, e, 5);
        return;
    }
    if (count <= 15) { put_u8(o, (u8)(0x80 | count)); return; }
    u8 e[3] = { 0xDE, (u8)(count >> 8), (u8)count };
    put(o, e, 3);
}

/* What a new entry's value is made from: the map's first entry (t, tn), or nothing (tn 0). */
typedef struct {
    int kind;          /* REC_* */
    s64 now;           /* REC_SEEN */
    s32 rarity, skill; /* REC_GEAR */
} RecSpec;
enum { REC_TRUE, REC_WEAPON, REC_BANNER, REC_SEEN, REC_GEAR };

/* Each key and value of a template map, as spans. */
static bool tmpl_next(const u8 *t, size_t tn, size_t *i, s64 *key, size_t *ks, size_t *vs, size_t *ve)
{
    u8 f;
    size_t kl;
    *ks = *i;
    if (!mp_int_at(t, tn, *i, key, &kl, &f)) *key = -1;  /* not an int key: copied as it is */
    if (!mp_skip(t, tn, i, 0)) return false;
    *vs = *i;
    if (!mp_skip(t, tn, i, 0)) return false;
    *ve = *i;
    return true;
}

static bool make_record(Buf *o, const u8 *t, size_t tn, const RecSpec *r)
{
    if (r->kind == REC_TRUE) { put_u8(o, 0xC3); return true; }
    if (tn == 0) { /* no template: the shape Kalamar writes */
        static const char *const W[] = { "TotalPaintTubo", "LastPlayDateTimeUtc", "RegularWinPoint", "RegularWinHighGrade",
                                         "Exp", "Level", "RewardAcceptLevel", "WinCount" };
        switch (r->kind) {
            case REC_WEAPON:
                put_map_head(o, 9, 0);
                for (int k = 0; k < 8; k++) { put_key(o, W[k]); put_u8(o, 0); }
                put_key(o, "MaxWeaponPower");
                { u8 f[5] = { 0xCA, 0, 0, 0, 0 }; put(o, f, 5); }
                return true;
            case REC_BANNER:
                put_map_head(o, 1, 0); put_key(o, "AcquiredDateTimeUtc"); put_u8(o, 0);
                return true;
            case REC_SEEN:
                put_map_head(o, 2, 0); put_key(o, "DateTimeUtc"); put_int(o, r->now, 0);
                put_key(o, "IsLookedCustomize"); put_u8(o, 0xC3);
                return true;
            default:
                return false; /* gear always copies an owned gear's record */
        }
    }
    size_t i = 0;
    u64 cnt;
    u8 fmt = t[0];
    if (!mp_map_head(t, tn, &i, &cnt)) return false;
    put_map_head(o, cnt, fmt);
    const u32 h_date = gd_hash("DateTimeUtc"), h_look = gd_hash("IsLookedCustomize");
    static const char *const GZ[] = { "Exp", "TotalExp", "LastPlayDateTimeUtc", "RandomContext" };
    for (u64 k = 0; k < cnt; k++) {
        s64 key;
        size_t ks, vs, ve;
        if (!tmpl_next(t, tn, &i, &key, &ks, &vs, &ve)) return false;
        put(o, t + ks, vs - ks);
        const u8 *v = t + vs;
        size_t vl = ve - vs;
        s64 iv;
        size_t il;
        u8 ifmt;
        bool is_int = mp_int_at(t, tn, vs, &iv, &il, &ifmt) && il == vl;
        bool done = true;
        switch (r->kind) {
            case REC_WEAPON:
            case REC_BANNER: /* every number back to zero; a banner's flags too */
                if (is_int) put_int(o, 0, ifmt);
                else if (v[0] == 0xCA) { u8 f[5] = { 0xCA, 0, 0, 0, 0 }; put(o, f, 5); }
                else if (v[0] == 0xCB) { u8 f[9] = { 0xCB, 0, 0, 0, 0, 0, 0, 0, 0 }; put(o, f, 9); }
                else if (r->kind == REC_BANNER && (v[0] == 0xC2 || v[0] == 0xC3)) put_u8(o, 0xC2);
                else done = false;
                break;
            case REC_SEEN:
                if (key == (s64)h_date && is_int) put_int(o, r->now, ifmt);
                else if (key == (s64)h_look && (v[0] == 0xC2 || v[0] == 0xC3)) put_u8(o, 0xC3);
                else if (key == (s64)h_look && is_int) put_int(o, 1, ifmt);
                else done = false;
                break;
            case REC_GEAR:
                done = false;
                for (int g = 0; g < 4; g++) if (key == (s64)gd_hash(GZ[g])) { put_u8(o, 0); done = true; }
                if (done) break;
                if (key == (s64)gd_hash("Rarity")) { put_int(o, r->rarity, 0); done = true; }
                else if (key == (s64)gd_hash("MainSkill")) { put_int(o, r->skill, 0); done = true; }
                else if (key == (s64)gd_hash("ExSkillArray")) { /* one empty (-1) slot per rarity step, plus one */
                    put_u8(o, (u8)(0x90 | (r->rarity + 1)));
                    for (int s = 0; s <= r->rarity; s++) put_u8(o, 0xFF);
                    done = true;
                }
                break;
            default:
                return false;
        }
        if (!done) put(o, v, vl);
    }
    return i == tn && !o->bad;
}

static int cmp_s64(const void *a, const void *b) { s64 x = *(const s64 *)a, y = *(const s64 *)b; return (x > y) - (x < y); }

/* Adds the keys that the map at path doesn't have yet (keys sorted, no repeats), with values
 * made by make_record. Returns how many were added, or -1 (nothing changed). */
static int map_add(S3Work *w, const char *const *path, int np, const s64 *keys, const RecSpec *specs, int nk)
{
    size_t off;
    if (!find_path(w->plain, w->pn, path, np, &off)) return -1;
    const u8 *b = w->plain;
    size_t i = off;
    u64 cnt;
    u8 fmt = b[off];
    if (!mp_map_head(b, w->pn, &i, &cnt) || cnt > w->pn) return -1;
    size_t first = i, ts = 0, te = 0;
    s64 *have = malloc((size_t)(cnt ? cnt : 1) * sizeof(*have));
    if (!have) return -1;
    int nh = 0;
    for (u64 k = 0; k < cnt; k++) {
        s64 kv;
        size_t kl;
        u8 kf;
        if (mp_int_at(b, w->pn, i, &kv, &kl, &kf)) have[nh++] = kv;
        if (!mp_skip(b, w->pn, &i, 0)) { free(have); return -1; }
        size_t vs = i;
        if (!mp_skip(b, w->pn, &i, 0)) { free(have); return -1; }
        if (k == 0) { ts = vs; te = i; }
    }
    size_t end = i;
    qsort(have, (size_t)nh, sizeof(*have), cmp_s64);

    Buf add = { 0 };
    int added = 0;
    for (int k = 0; k < nk; k++) {
        if (bsearch(&keys[k], have, (size_t)nh, sizeof(*have), cmp_s64)) continue;
        put_int(&add, keys[k], 0);
        if (!make_record(&add, b + ts, te - ts, &specs[k])) { free(have); free(add.b); return -1; }
        added++;
    }
    free(have);
    if (add.bad) { free(add.b); return -1; }
    if (added == 0) { free(add.b); return 0; }

    Buf o = { 0 };
    put(&o, b, off);
    put_map_head(&o, cnt + (u64)added, fmt);
    put(&o, b + first, end - first);
    put(&o, add.b, add.n);
    put(&o, b + end, w->pn - end);
    free(add.b);
    size_t chk;
    if (o.bad || !splat3_parse(o.b, o.n) || !find_path(o.b, o.n, path, np, &chk)) { free(o.b); return -1; }
    free(w->plain);
    w->plain = o.b;
    w->pn = o.n;
    return added;
}

/* ---------- unlocking ---------- */

static const char *const GEAR_MAPS[S3G_PARTS] = { "HaveGearHeadMap", "HaveGearClothesMap", "HaveGearShoesMap" };

/* The ownership maps a category writes: the player data's, then (when there is one) root 0's
 * Customize copy, which holds when each item was got and that its "new" mark was seen. */
typedef struct { const char *map; bool customize; int rec; } MapPlan;

static int plan_of(int what, int part, MapPlan p[2])
{
    switch (what) {
        case S3U_WEAPONS: p[0] = (MapPlan){ "HaveWeaponMap", false, REC_WEAPON }; p[1] = (MapPlan){ "HaveWeaponMap", true, REC_SEEN }; return 2;
        case S3U_GEAR: p[0] = (MapPlan){ GEAR_MAPS[part], false, REC_GEAR }; p[1] = (MapPlan){ GEAR_MAPS[part], true, REC_SEEN }; return 2;
        case S3U_BANNERS: p[0] = (MapPlan){ "HaveNamePlateBgMap", false, REC_BANNER }; return 1;
        case S3U_TITLES:
            p[0] = (MapPlan){ part == 0 ? "HaveBynameAdjectiveMap" : "HaveBynameSubjectMap", false, REC_TRUE };
            return 1;
        case S3U_EMOTES: p[0] = (MapPlan){ "HaveEmoteMap", false, REC_TRUE }; p[1] = (MapPlan){ "HaveEmoteMap", true, REC_SEEN }; return 2;
    }
    return 0;
}

static int parts_of(int what) { return what == S3U_GEAR ? S3G_PARTS : what == S3U_TITLES ? 2 : 1; }

static int list_of(const S3Items *it, int what, int part, const s32 **ids, const S3GearInfo **gear)
{
    *ids = NULL;
    *gear = NULL;
    switch (what) {
        case S3U_WEAPONS: *ids = it->ids[S3I_WEAPON]; return it->n[S3I_WEAPON];
        case S3U_GEAR: if (!it->gear_ok) return 0; *gear = it->gear[part]; return it->ngear[part];
        case S3U_BANNERS: *ids = it->ids[S3I_BANNER]; return it->n[S3I_BANNER];
        case S3U_TITLES: *ids = it->ids[part == 0 ? S3I_ADJECTIVE : S3I_SUBJECT]; return it->n[part == 0 ? S3I_ADJECTIVE : S3I_SUBJECT];
        case S3U_EMOTES: *ids = it->ids[S3I_EMOTE]; return it->n[S3I_EMOTE];
    }
    return 0;
}

static bool path_of(const MapPlan *m, const char *path[2], int *np)
{
    if (m->customize) { path[0] = "Customize"; path[1] = m->map; *np = 2; }
    else { path[0] = m->map; *np = 1; }
    return true;
}

int splat3_unlock_missing(const S3Work *w, int what, const S3Items *it)
{
    if (!w || !it) return -1;
    int missing = 0;
    for (int part = 0; part < parts_of(what); part++) {
        MapPlan plan[2] = { { NULL, false, 0 }, { NULL, false, 0 } };
        if (plan_of(what, part, plan) < 1) return -1;
        const char *path[2];
        int np;
        path_of(&plan[0], path, &np);
        size_t off;
        if (!find_path(w->plain, w->pn, path, np, &off)) return -1;
        const s32 *ids;
        const S3GearInfo *gear;
        int n = list_of(it, what, part, &ids, &gear);
        if (!ids && !gear) n = 0;
        size_t i = off;
        u64 cnt;
        if (!mp_map_head(w->plain, w->pn, &i, &cnt) || cnt > w->pn) return -1;
        if (what == S3U_GEAR && cnt == 0) return -2; /* a new gear record is copied from an owned one */
        s64 *have = malloc((size_t)(cnt ? cnt : 1) * sizeof(*have));
        if (!have) return -1;
        int nh = 0;
        for (u64 k = 0; k < cnt; k++) {
            s64 kv;
            size_t kl;
            u8 kf;
            if (mp_int_at(w->plain, w->pn, i, &kv, &kl, &kf)) have[nh++] = kv;
            if (!mp_skip(w->plain, w->pn, &i, 0) || !mp_skip(w->plain, w->pn, &i, 0)) { free(have); return -1; }
        }
        qsort(have, (size_t)nh, sizeof(*have), cmp_s64);
        for (int k = 0; k < n; k++) {
            s64 id = ids ? ids[k] : gear[k].id;
            if (!bsearch(&id, have, (size_t)nh, sizeof(*have), cmp_s64)) missing++;
        }
        free(have);
    }
    return missing;
}

int splat3_unlock(S3Work *w, int what, const S3Items *it, s64 now)
{
    if (!w || !it) return -1;
    S3Work t = { malloc(w->pn), w->pn, NULL, 0 };
    if (!t.plain) return -1;
    memcpy(t.plain, w->plain, w->pn);
    int total = 0;
    for (int part = 0; part < parts_of(what); part++) {
        const s32 *ids;
        const S3GearInfo *gear;
        int n = list_of(it, what, part, &ids, &gear);
        if (n <= 0 || (!ids && !gear)) continue;
        s64 *keys = malloc((size_t)n * sizeof(*keys));
        RecSpec *specs = malloc((size_t)n * sizeof(*specs));
        if (!keys || !specs) { free(keys); free(specs); free(t.plain); return -1; }
        MapPlan plan[2] = { { NULL, false, 0 }, { NULL, false, 0 } };
        int nplan = plan_of(what, part, plan);
        int first = 0;
        for (int m = 0; m < nplan; m++) {
            for (int k = 0; k < n; k++) {
                keys[k] = ids ? ids[k] : gear[k].id;
                specs[k] = (RecSpec){ plan[m].rec, now, gear ? gear[k].rarity : 0, gear ? gear[k].skill : 0 };
            }
            const char *path[2];
            int np;
            path_of(&plan[m], path, &np);
            int a = map_add(&t, path, np, keys, specs, n);
            if (a < 0) { free(keys); free(specs); free(t.plain); return -1; }
            if (m == 0) first = a;
        }
        total += first;
        free(keys);
        free(specs);
    }
    free(w->plain);
    w->plain = t.plain;
    w->pn = t.pn;
    return total;
}

/* ---------- the editor ---------- */

typedef struct {
    const char *label, *id;
    const char *path[3];
    int np;
    s64 max;
    int shown; /* added to the stored number when shown (level is stored from 0) */
    bool bulk; /* changed by "Max all" */
} S3Field;

static const S3Field S3F[2][3] = {
    {
        { "Money", "Money", { "Money" }, 1, 9999999, 0, true },
        { "Super Sea Snails", "Shell", { "Shell" }, 1, 999, 0, true },
        { "Level", "PlayerRank", { "PlayerRank" }, 1, 998, 1, false },
    },
    {
        { "Prlz", "JemNumInner", { "Sdodr", "Inventory", "JemNumInner" }, 3, 9999, 0, true },
        { "Locker Keys", "CoinLockerKeyNumInner", { "Sdodr", "Inventory", "CoinLockerKeyNumInner" }, 3, 99, 0, true },
        { NULL, NULL, { NULL }, 0, 0, 0, false },
    },
};

static const S3Work *work_of(const u8 *b, size_t size)
{
    return size == sizeof(S3Work) && b ? (const S3Work *)(const void *)b : NULL;
}

static bool s3_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    const S3Work *w = work_of(b, size);
    if (!w || !splat3_parse(w->plain, w->pn)) {
        snprintf(err, errsz, "The save's contents didn't read cleanly.");
        return false;
    }
    return true;
}

static const struct { int what; const char *label, *id; } S3U[] = {
    { S3U_WEAPONS, "All weapons", "uw" }, { S3U_GEAR, "All gear", "ug" }, { S3U_BANNERS, "All banners", "ub" },
    { S3U_TITLES, "All title words", "ut" }, { S3U_EMOTES, "All emotes", "ue" },
};
#define S3U_N ((int)(sizeof(S3U) / sizeof(S3U[0])))

static void text_field(Field *f, const char *label, const char *text)
{
    field_int(f, label, "", 0, 0, 1, false);
    f->kind = FIELD_TEXT;
    snprintf(f->text, sizeof(f->text), "%s", text);
}

static int unlock_fields(const S3Work *w, Field **out)
{
    Field *f = fields_alloc(S3U_N + 1);
    if (!f) return -1;
    int n = 0;
    if (!w->items) {
        text_field(&f[n++], "Copy the game's RSDB folder first", "Not set up");
        *out = f;
        return n;
    }
    text_field(&f[n++], "Nintendo can see unearned items online", "Careful");
    for (int k = 0; k < S3U_N; k++) {
        int miss = splat3_unlock_missing(w, S3U[k].what, w->items);
        char l[96];
        if (S3U[k].what == S3U_GEAR && !w->items->gear_ok) { text_field(&f[n++], S3U[k].label, "Needs main again"); continue; }
        if (miss == -2) { text_field(&f[n++], S3U[k].label, "Own a hat, top and shoes first"); continue; }
        if (miss < 0) { text_field(&f[n++], S3U[k].label, "Not in this save"); continue; }
        if (miss == 0) { text_field(&f[n++], S3U[k].label, "All owned"); continue; }
        snprintf(l, sizeof(l), "%s (%d to add)", S3U[k].label, miss);
        field_int(&f[n], l, S3U[k].id, 0, 0, 1, true);
        f[n++].kind = FIELD_BOOL;
    }
    *out = f;
    return n;
}

static int s3_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    const S3Work *w = work_of(b, size);
    if (!w || g < 0 || g > 2) return 0;
    if (g == 2) return unlock_fields(w, out);
    Field *f = fields_alloc(3);
    if (!f) return -1;
    int n = 0;
    for (int k = 0; k < 3 && S3F[g][k].label; k++) {
        const S3Field *d = &S3F[g][k];
        s64 v;
        if (!splat3_get(w->plain, w->pn, d->path, d->np, &v) || v < 0 || v > INT32_MAX) continue;
        s64 max = v > d->max ? v : d->max;
        field_int(&f[n++], d->label, d->id, v + d->shown, d->shown, max + d->shown, d->bulk);
    }
    if (n == 0) { free(f); return 0; }
    *out = f;
    return n;
}

static void s3_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size != sizeof(S3Work) || !b || g < 0 || g > 2) return;
    S3Work *w = (S3Work *)(void *)b;
    if (g == 2) {
        for (int i = 0; i < n; i++) {
            if (!f[i].changed || f[i].kind != FIELD_BOOL || f[i].value != 1 || !w->items) continue;
            for (int k = 0; k < S3U_N; k++)
                if (strcmp(f[i].id, S3U[k].id) == 0) splat3_unlock(w, S3U[k].what, w->items, w->now);
        }
        return;
    }
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].value < f[i].min || f[i].value > f[i].max) continue;
        for (int k = 0; k < 3 && S3F[g][k].label; k++) {
            const S3Field *d = &S3F[g][k];
            s64 old;
            if (strcmp(f[i].id, d->id) != 0 || !splat3_get(w->plain, w->pn, d->path, d->np, &old)) continue;
            splat3_set(w, d->path, d->np, f[i].value - d->shown);
        }
    }
}

static const char *const S3_GROUPS[] = { "Money, snails and level", "Side Order", "Unlock items" };

const GameMod MOD_SPLAT3 = { "Splatoon 3", 3, S3_GROUPS, s3_check, s3_fields, s3_apply, "Max all",
                             "The file is encrypted again with a new seed.", NULL, NULL };
