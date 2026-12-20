// Games that keep their numbers as plain text with no checksum, each checked against a save from
// Viren070/NX_Saves (see the README's table for which one). The editor finds a value by the name
// the save itself gives it (a JSON key, an XML tag or attribute, or a key=value line), changes only
// the digits, and keeps the rest of the file byte for byte, including quotes and decimals like
// "99.000000". Saves padded with zero bytes to a fixed size are padded the same way again.
// What each value means comes from those names; nobody has published these layouts.
#include "named.h"
#include "more.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { NF_JSON, NF_XEL, NF_XATTR, NF_LINE } NvFmt;
/* ONE: the name must appear exactly once. FIRST: the first one after `after`. ALL: every one. */
typedef enum { NM_ONE, NM_FIRST, NM_ALL } NvMode;

typedef struct {
    NvFmt fmt;
    NvMode mode;
    const char *key;   /* may hold one %d, for save slots 1 to NV_SLOTS */
    const char *label; /* may hold one %d too */
    s64 max;
    bool nonzero;      /* slots: only ones whose value isn't 0 (an empty slot is left alone) */
    const char *after; /* NM_FIRST: start looking after this text */
} NvSpec;

typedef struct {
    const char *name, *sig, *files, *group, *note;
    const NvSpec *spec;
    int nspec;
} NvGame;

#define NV_SLOTS 20
#define NV_MAX_SIZE (32u << 20)
#define NV_ROOM 4096
#define NV_HDR 16
#define NV_TOKS 256

/* ---------- the games ---------- */

static const NvSpec S_CADENCE[] = {
    { NF_XATTR, NM_ONE, "numCoins", "Rupees (numCoins)", 9999, false, NULL },
    { NF_XATTR, NM_ONE, "numDiamonds", "Diamonds (numDiamonds)", 9999, false, NULL },
};
static const NvSpec S_ROR2[] = {
    { NF_XEL, NM_ONE, "coins", "Lunar Coins (coins)", 999999999, false, NULL },
};
static const NvSpec S_CHOCOBO[] = {
    { NF_JSON, NM_FIRST, "mGil", "Gil (Cid's mGil)", 999999, false, "\"PLY\"" },
};
static const NvSpec S_BLEED[] = {
    { NF_XEL, NM_ONE, "Money", "Money", 9999999, false, NULL },
};
static const NvSpec S_HC2[] = {
    { NF_JSON, NM_ONE, "blueCoinsGeneralCounter", "Blue coins", 9999999, false, NULL },
    { NF_JSON, NM_ONE, "creditsCounter", "Credits", 9999999, false, NULL },
};
static const NvSpec S_TTR[] = {
    { NF_JSON, NM_ONE, "coins", "Coins", 9999999, false, NULL },
};
static const NvSpec S_SKTT[] = {
    { NF_LINE, NM_ONE, "uPlayerMoney_%d", "Gold, save %d", 999999, true, NULL },
};
static const NvSpec S_DEMONSTIER[] = {
    { NF_LINE, NM_ONE, "drop_dragoncoin", "Dragon coins", 999999999, false, NULL },
    { NF_LINE, NM_ONE, "key", "Keys", 99, false, NULL },
    { NF_LINE, NM_ONE, "silver_key", "Silver keys", 99, false, NULL },
    { NF_LINE, NM_ONE, "master_key", "Master keys", 99, false, NULL },
    { NF_LINE, NM_ONE, "healing_potion", "Healing potions", 99, false, NULL },
    { NF_LINE, NM_ONE, "potion", "Potions", 99, false, NULL },
    { NF_LINE, NM_ONE, "magical_rope", "Magical ropes", 99, false, NULL },
};
static const NvSpec S_YOOKA[] = {
    { NF_JSON, NM_ONE, "unspentPagies", "Pagies to spend (unspentPagies)", 145, false, NULL },
};
static const NvSpec S_SMBBM[] = {
    { NF_JSON, NM_ONE, "m_Point", "Points for the Point Shop", 9999999, false, NULL },
};
static const NvSpec S_DUCKGAME[] = {
    { NF_XEL, NM_ONE, "Tickets", "Tickets", 9999, false, NULL },
};
static const NvSpec S_KRCS[] = {
    { NF_XEL, NM_ALL, "NurturePoint", "Nurture points, each fighter", 99999, false, NULL },
};

#define NVG(id, nm, sig, files, group, note) \
    static const char *const GN_##id[] = { group }; \
    static const NvGame G_##id = { nm, sig, files, group, note, S_##id, (int)(sizeof(S_##id) / sizeof(*S_##id)) };
NVG(CADENCE, "cadence", "<COH>", "savedata.xml", "Currency",
    "Edit collectables changes Rupees and Diamonds in savedata.xml. No checksum.")
NVG(ROR2, "ror2", "<UserProfile>", "UserProfile", "Lunar Coins",
    "Edit collectables changes Lunar Coins in UserProfile. No checksum.")
NVG(CHOCOBO, "chocobo", "\"GMM\"", "000000|000001|000002|000003", "Gil",
    "Edit collectables changes Cid's gil in the save slot files (000000 and on). No checksum.")
NVG(BLEED, "bleed", "<SaveGameData", "bleed_*.dat", "Money",
    "Edit collectables changes money in each bleed_NNN.dat save. No checksum.")
NVG(HC2, "hc2", "\"blueCoinsGeneralCounter\"", "PlayerSaveData_*", "Currency",
    "Edit collectables changes blue coins and credits in PlayerSaveData. No checksum.")
NVG(TTR, "ttr", "\"defcoins\"", "Table Top Racing Save Data", "Coins",
    "Edit collectables changes coins in Table Top Racing Save Data. No checksum.")
NVG(SKTT, "sktt", "YCFS=", "saveData.bin", "Gold",
    "Edit collectables changes the gold of each save in use in saveData.bin. No checksum.")
NVG(DEMONSTIER, "demonstier", "[save]", "savedata.sav", "Coins and items",
    "Edit collectables changes dragon coins, keys, potions and ropes in savedata.sav. No checksum.")
NVG(YOOKA, "yooka", "\"unspentPagies\"", "slot*.dat", "Pagies",
    "Edit collectables changes the Pagies you can spend in each slotN.dat. No checksum.")
NVG(SMBBM, "smbbm", "\"pointShopParam\"", "user_param", "Points",
    "Edit collectables changes Point Shop points in user_param. No checksum.")
NVG(DUCKGAME, "duckgame", "<Profile>", "*.pro", "Tickets",
    "Edit collectables changes the tickets of each profile (.pro file). No checksum.")
NVG(KRCS, "krcs", "<NchSaveDataStruct", "SAVEDATA_CLIMAX_FIGHTERS", "Nurture points",
    "Edit collectables sets every fighter's nurture points in SAVEDATA_CLIMAX_FIGHTERS. No checksum.")

/* ---------- finding a number by its name ---------- */

typedef struct { size_t off, len; int dec; } NvTok; /* the digits; dec: digits after the point */

static bool is_ws(u8 c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

/* A number at p (optional '-', digits, optional '.' and digits). 0 if there is none. */
static size_t num_len(const u8 *b, size_t n, size_t p, int *dec)
{
    size_t q = p;
    if (q < n && b[q] == '-') q++;
    size_t d0 = q;
    while (q < n && b[q] >= '0' && b[q] <= '9' && q - d0 < 19) q++;
    if (q == d0 || (q < n && b[q] >= '0' && b[q] <= '9')) return 0;
    *dec = 0;
    if (q < n && b[q] == '.') {
        size_t f0 = ++q;
        while (q < n && b[q] >= '0' && b[q] <= '9' && q - f0 < 12) q++;
        if (q == f0 || (q < n && b[q] >= '0' && b[q] <= '9')) return 0;
        *dec = (int)(q - f0);
    }
    return q - p;
}

/* If the text at p is the value named key (p is where the name starts), the number's token. */
static bool tok_at(const u8 *b, size_t n, size_t p, NvFmt fmt, const char *key, size_t kl, NvTok *t)
{
    size_t q = p + kl;
    bool quote = false;
    switch (fmt) {
        case NF_JSON: /* "key" : 12 or "key":"12" */
            if (p < 1 || b[p - 1] != '"' || (p >= 2 && b[p - 2] == '\\') || q >= n || b[q] != '"') return false;
            q++;
            while (q < n && is_ws(b[q])) q++;
            if (q >= n || b[q] != ':') return false;
            q++;
            while (q < n && is_ws(b[q])) q++;
            break;
        case NF_XEL: /* <key>12</key> */
            if (p < 1 || b[p - 1] != '<' || q >= n || b[q] != '>') return false;
            q++;
            break;
        case NF_XATTR: /* key="12", after a space */
            if (p < 1 || !is_ws(b[p - 1]) || q + 1 >= n || b[q] != '=' || b[q + 1] != '"') return false;
            q += 2;
            quote = true;
            break;
        case NF_LINE: /* key=12 or key="12" at the start of a line */
            if ((p > 0 && b[p - 1] != '\n') || q >= n || b[q] != '=') return false;
            q++;
            break;
    }
    if (fmt != NF_XATTR && q < n && b[q] == '"') { quote = true; q++; }
    int dec;
    size_t l = num_len(b, n, q, &dec);
    if (!l) return false;
    size_t e = q + l;
    if (quote) { if (e >= n || b[e] != '"') return false; }
    else if (fmt == NF_XEL) {
        if (e + kl + 3 > n || b[e] != '<' || b[e + 1] != '/' || memcmp(b + e + 2, key, kl) || b[e + 2 + kl] != '>') return false;
    } else if (fmt == NF_JSON) {
        if (e < n && !is_ws(b[e]) && b[e] != ',' && b[e] != '}' && b[e] != ']') return false;
    } else if (e < n && b[e] != '\r' && b[e] != '\n') return false;
    t->off = q;
    t->len = l;
    t->dec = dec;
    return true;
}

/* Every value named key in b[0, n), at most cap of them in out. Returns how many there are. */
static int find_all(const u8 *b, size_t n, NvFmt fmt, const char *key, size_t from, NvTok *out, int cap)
{
    size_t kl = strlen(key);
    int c = 0;
    if (!kl || kl > n) return 0;
    for (size_t p = from; p + kl <= n; p++) {
        const u8 *hit = memchr(b + p, key[0], n - p - kl + 1);
        if (!hit) break;
        p = (size_t)(hit - b);
        NvTok t;
        if (!memcmp(b + p, key, kl) && tok_at(b, n, p, fmt, key, kl, &t)) {
            if (c < cap) out[c] = t;
            c++;
            p = t.off + t.len - 1;
        }
    }
    return c;
}

static size_t text_from(const u8 *b, size_t n, const char *after)
{
    if (!after || !*after) return 0;
    size_t al = strlen(after);
    for (size_t p = 0; p + al <= n; p++) if (!memcmp(b + p, after, al)) return p + al;
    return n;
}

/* The tokens one spec (with its slot's key) stands for: 0 if it isn't there as it should be. */
static int spec_toks(const u8 *b, size_t n, const NvSpec *s, const char *key, NvTok *out, int cap)
{
    NvTok all[NV_TOKS];
    int c = find_all(b, n, s->fmt, key, text_from(b, n, s->mode == NM_FIRST ? s->after : NULL), all, NV_TOKS);
    if (c <= 0) return 0;
    if (s->mode == NM_ONE && c != 1) return 0;
    if (s->mode == NM_FIRST) c = 1;
    if (c > NV_TOKS || c > cap) return 0;
    memcpy(out, all, (size_t)c * sizeof(*out));
    return c;
}

/* The whole part of a token, or false if it has a fraction or doesn't fit. */
static bool tok_int(const u8 *b, const NvTok *t, s64 *v)
{
    char tmp[40];
    if (t->len >= sizeof(tmp)) return false;
    memcpy(tmp, b + t->off, t->len);
    tmp[t->len] = '\0';
    char *dot = strchr(tmp, '.');
    if (dot) {
        for (char *p = dot + 1; *p; p++) if (*p != '0') return false;
        *dot = '\0';
    }
    char *end;
    long long x = strtoll(tmp, &end, 10);
    if (*end || end == tmp) return false;
    *v = x;
    return true;
}

static bool slot_key(const NvSpec *s, int slot, char *key, size_t ksz, char *label, size_t lsz)
{
    if (!strstr(s->key, "%d")) {
        if (slot) return false;
        snprintf(key, ksz, "%s", s->key);
        snprintf(label, lsz, "%s", s->label);
        return true;
    }
    if (slot < 1 || slot > NV_SLOTS) return false;
    /* The format strings are this file's own, each with exactly one %d. */
    _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wformat-nonliteral\"")
    snprintf(key, ksz, s->key, slot);
    snprintf(label, lsz, s->label, slot);
    _Pragma("GCC diagnostic pop")
    return true;
}

/* ---------- the work buffer: "NVW1", padded size (0: none), text length, then the text ---------- */

static bool hdr_ok(const u8 *w, size_t wn, size_t *len)
{
    if (wn < NV_HDR || memcmp(w, "NVW1", 4)) return false;
    size_t l = le32(w + 8);
    if (l > wn - NV_HDR) return false;
    *len = l;
    return true;
}

/* The text of a file: everything before the zero bytes it's padded with. */
static size_t file_text(const u8 *b, size_t size)
{
    size_t t = size;
    while (t && b[t - 1] == 0) t--;
    return t;
}

static bool nv_check(const NvGame *g, const u8 *b, size_t size, char *err, size_t errsz)
{
    size_t t = size <= NV_MAX_SIZE ? file_text(b, size) : 0;
    bool ok = t > 0 && !memchr(b, 0, t);
    size_t sl = strlen(g->sig);
    bool sig = false;
    for (size_t p = 0; ok && !sig && p + sl <= t; p++) sig = !memcmp(b + p, g->sig, sl);
    int found = 0;
    for (int i = 0; ok && sig && i < g->nspec; i++)
        for (int slot = 0; slot <= NV_SLOTS; slot++) {
            char key[64], label[96];
            NvTok tk[NV_TOKS];
            s64 v;
            /* a value the editor would show: a whole number, and not an empty slot */
            if (slot_key(&g->spec[i], slot, key, sizeof(key), label, sizeof(label)) &&
                spec_toks(b, t, &g->spec[i], key, tk, NV_TOKS) > 0 && tok_int(b, &tk[0], &v) &&
                !(g->spec[i].nonzero && v == 0)) found++;
        }
    if (!ok || !sig || !found) {
        snprintf(err, errsz, "This file doesn't look like the save the editor knows (%s).", g->files);
        return false;
    }
    return true;
}

static bool nv_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    size_t t = file_text(b, size);
    bool padded = t < size;
    size_t cap = padded ? size : size + NV_ROOM;
    u8 *w = calloc(1, NV_HDR + cap);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(w, "NVW1", 4);
    put32(w + 4, padded ? (u32)size : 0);
    put32(w + 8, (u32)t);
    memcpy(w + NV_HDR, b, t);
    *out = w;
    *outn = NV_HDR + cap;
    return true;
}

static bool nv_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    size_t len;
    if (!hdr_ok(w, wn, &len)) { snprintf(err, errsz, "The editor's copy of the save is damaged."); return false; }
    size_t pad = le32(w + 4), n = pad ? pad : len;
    if (pad && len > pad) { snprintf(err, errsz, "The new values don't fit in this save's size."); return false; }
    u8 *o = calloc(1, n ? n : 1);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, w + NV_HDR, len);
    *out = o;
    *outn = n;
    return true;
}

static int nv_fields(const NvGame *g, const u8 *w, size_t wn, int grp, Field **out)
{
    *out = NULL;
    size_t n;
    if (grp != 0 || !hdr_ok(w, wn, &n)) return 0;
    const u8 *b = w + NV_HDR;
    Field *f = fields_alloc(g->nspec * (NV_SLOTS + 1));
    if (!f) return -1;
    int c = 0;
    for (int i = 0; i < g->nspec; i++) {
        const NvSpec *s = &g->spec[i];
        for (int slot = 0; slot <= NV_SLOTS; slot++) {
            char key[64], label[96], id[32];
            NvTok tk[NV_TOKS];
            s64 v;
            if (!slot_key(s, slot, key, sizeof(key), label, sizeof(label))) continue;
            int k = spec_toks(b, n, s, key, tk, NV_TOKS);
            if (k <= 0 || !tok_int(b, &tk[0], &v) || (s->nonzero && v == 0)) continue;
            if (k > 1) {
                size_t l = strlen(label);
                snprintf(label + l, sizeof(label) - l, " (%d)", k);
            }
            snprintf(id, sizeof(id), "n%d_%d", i, slot);
            /* a slot's value can't go to 0, which would make the slot read as empty (and a save with no other
             * slot no longer open) */
            field_int(&f[c++], label, id, v, v < 0 ? v : s->nonzero ? 1 : 0, v > s->max ? v : s->max, true);
        }
    }
    *out = f;
    return c;
}

/* Puts text in place of the token, moving the rest of the text. */
static bool put_tok(u8 *w, size_t wn, const NvTok *t, const char *text)
{
    size_t len;
    if (!hdr_ok(w, wn, &len)) return false;
    u8 *b = w + NV_HDR;
    size_t cap = wn - NV_HDR, tl = strlen(text);
    if (t->off > len || t->len > len - t->off) return false;
    if (tl > t->len && tl - t->len > cap - len) return false;
    memmove(b + t->off + tl, b + t->off + t->len, len - t->off - t->len);
    memcpy(b + t->off, text, tl);
    size_t nl = len - t->len + tl;
    if (nl < len) memset(b + nl, 0, len - nl);
    put32(w + 8, (u32)nl);
    return true;
}

static void nv_apply(const NvGame *g, u8 *w, size_t wn, int grp, const Field *f, int nf)
{
    if (grp != 0) return;
    for (int i = 0; i < nf; i++) {
        int si, slot;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || f[i].value < f[i].min || f[i].value > f[i].max ||
            sscanf(f[i].id, "n%d_%d%c", &si, &slot, &tail) != 2 || si < 0 || si >= g->nspec) continue;
        const NvSpec *s = &g->spec[si];
        char key[64], label[96];
        if ((s->nonzero && f[i].value == 0) || !slot_key(s, slot, key, sizeof(key), label, sizeof(label))) continue;
        size_t n;
        NvTok tk[NV_TOKS];
        if (!hdr_ok(w, wn, &n)) return;
        int k = spec_toks(w + NV_HDR, n, s, key, tk, NV_TOKS);
        for (int j = 0; j < k; j++) {
            /* Earlier changes move later values, so each one is found again first. */
            if (j > 0) {
                if (!hdr_ok(w, wn, &n) || spec_toks(w + NV_HDR, n, s, key, tk, NV_TOKS) != k) break;
            }
            char num[48];
            int l = snprintf(num, sizeof(num), "%lld", (long long)f[i].value);
            if (tk[j].dec > 0 && l > 0 && (size_t)l + 1 + (size_t)tk[j].dec < sizeof(num)) {
                num[l] = '.';
                memset(num + l + 1, '0', (size_t)tk[j].dec);
                num[l + 1 + tk[j].dec] = '\0';
            }
            if (!put_tok(w, wn, &tk[j], num)) break;
        }
    }
}

/* ---------- one GameMod for each game ---------- */

#define NV(id, tid, title) \
    static bool id##_check(const u8 *b, size_t s, char *e, size_t es) { return nv_check(&G_##id, b, s, e, es); } \
    static int id##_fields(const u8 *b, size_t s, int g, Field **o) { return nv_fields(&G_##id, b, s, g, o); } \
    static void id##_apply(u8 *b, size_t s, int g, const Field *f, int n) { nv_apply(&G_##id, b, s, g, f, n); } \
    const GameMod MOD_NV_##id = { title, 1, GN_##id, id##_check, id##_fields, id##_apply, "Max all", \
                                  "This save has no checksum.", nv_load, nv_build };
#include "named_list.h"
#undef NV

static const struct { GameKind kind; const GameMod *mod; const NvGame *g; } NV_ALL[] = {
#define NV(id, tid, title) { GAME_##id, &MOD_NV_##id, &G_##id },
#include "named_list.h"
#undef NV
};
#define NV_COUNT (sizeof(NV_ALL) / sizeof(*NV_ALL))

const GameMod *named_mod(GameKind kind, const char **files)
{
    for (size_t i = 0; i < NV_COUNT; i++)
        if (NV_ALL[i].kind == kind) {
            if (files) *files = NV_ALL[i].g->files;
            return NV_ALL[i].mod;
        }
    return more_mod(kind, files);
}

const char *named_note(GameKind kind)
{
    for (size_t i = 0; i < NV_COUNT; i++) if (NV_ALL[i].kind == kind) return NV_ALL[i].g->note;
    return more_note(kind);
}

bool named_kind(GameKind kind) { return named_mod(kind, NULL) != NULL; }

const GameMod *named_by_name(const char *name)
{
    for (size_t i = 0; i < NV_COUNT; i++) if (!strcmp(NV_ALL[i].g->name, name)) return NV_ALL[i].mod;
    return more_by_name(name);
}
