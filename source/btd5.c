/* Bloons TD 5 profile editor. See btd5.h for the file layout and its sources.
 *
 * Which values exist, and what they do, comes from btd5_nx's save tool (MIT), which watched them
 * change in real 4.7 saves and read the game's loader: Items.MonkeyMoney, Items.Tokens, Levels.Rank
 * (the game trusts it and doesn't recompute it from RankXP), Levels.RankXP, Levels.Towers[].XP,
 * UnlockedTowers, UnlockedTowerLevelUps.<tower>.PathA/PathB, UnlockedLevel4Upgrades, SandboxUnlocked,
 * FastTrackUnlocked, Mastery.UnlockedLevel (the game's own limit is 5) and Mastery.Enabled.
 * Left out on purpose, as btd5_nx does: the developers' "UnlockAll" and "BypassRanks" debug flags,
 * and paid extras (their Switch product names aren't known). */
#include "btd5.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NONE ((size_t)-1)
#define MAX_DEPTH 64

static const char MAGIC[6] = { 'D', 'G', 'D', 'A', 'T', 'A' };

/* ---------- file format ---------- */

u32 btd5_crc(const u8 *d, size_t n)
{
    u32 crc = 0;
    for (size_t i = 0; i < n; i++) {
        u32 x = (crc ^ d[i]) & 0xFF;
        for (int r = 0; r < 8; r++) {
            u32 s = (x >> 1) | (x & 0x80000000u);   /* arithmetic shift, as the game does */
            x = (x & 1) ? (s ^ 0xEDB88320u) : s;
        }
        crc = x ^ (crc >> 8);
    }
    return crc;
}

static int hexval(u8 c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool btd5_is_dgdata(const u8 *b, size_t n)
{
    if (n < BTD5_HDR || memcmp(b, MAGIC, 6) != 0) return false;
    for (int i = 6; i < BTD5_HDR; i++)
        if (hexval(b[i]) < 0) return false;
    return true;
}

static bool root_is_object(const char *j, size_t n);

int btd5_decode(const u8 *raw, size_t n, Btd5Work *w)
{
    memset(w, 0, sizeof(*w));
    if (n > BTD5_MAX_FILE) return BTD5_TOO_BIG;
    if (n <= BTD5_HDR || !btd5_is_dgdata(raw, n)) return BTD5_NOT_DGDATA;
    u32 stored = 0;
    for (int i = 6; i < BTD5_HDR; i++) stored = stored << 4 | (u32)hexval(raw[i]);
    size_t len = n - BTD5_HDR;
    char *j = malloc(len + BTD5_SLACK + 1);
    if (!j) return BTD5_NOMEM;
    for (size_t i = 0; i < len; i++) j[i] = (char)(u8)(raw[BTD5_HDR + i] - 21 - (i % 6));
    j[len] = 0;
    if (btd5_crc((const u8 *)j, len) != stored) { free(j); return BTD5_BAD_CHECK; }
    if (!btd5_json_valid(j, len) || !root_is_object(j, len)) { free(j); return BTD5_NOT_JSON; }
    w->j = j;
    w->n = len;
    w->cap = len + BTD5_SLACK + 1;
    w->upper_hex = false;
    for (int i = 6; i < BTD5_HDR; i++)
        if (raw[i] >= 'A' && raw[i] <= 'F') w->upper_hex = true;
    return BTD5_OK;
}

static u8 *encode(const char *j, size_t n, bool upper, size_t *outn)
{
    if (n > BTD5_MAX_FILE - BTD5_HDR) return NULL;
    u8 *out = malloc(n + BTD5_HDR);
    if (!out) return NULL;
    char hex[9];
    snprintf(hex, sizeof(hex), upper ? "%08X" : "%08x", (unsigned)btd5_crc((const u8 *)j, n));
    memcpy(out, MAGIC, 6);
    memcpy(out + 6, hex, 8);
    for (size_t i = 0; i < n; i++) out[BTD5_HDR + i] = (u8)((u8)j[i] + 21 + (i % 6));
    *outn = n + BTD5_HDR;
    return out;
}

int btd5_encode_checked(const char *j, size_t n, bool upper, u8 **out, size_t *outn)
{
    *out = NULL;
    *outn = 0;
    if (!btd5_json_valid(j, n) || !root_is_object(j, n)) return BTD5_NOT_JSON;
    size_t on = 0;
    u8 *o = encode(j, n, upper, &on);
    if (!o) return n > BTD5_MAX_FILE - BTD5_HDR ? BTD5_TOO_BIG : BTD5_NOMEM;
    Btd5Work back;
    int e = btd5_decode(o, on, &back);
    if (e == BTD5_OK && (back.n != n || memcmp(back.j, j, n) != 0)) e = BTD5_BAD_CHECK;
    free(back.j);
    if (e != BTD5_OK) { free(o); return e; }
    *out = o;
    *outn = on;
    return BTD5_OK;
}

const char *btd5_err(int e)
{
    switch (e) {
        case BTD5_OK: return "OK";
        case BTD5_NOT_DGDATA: return "This file isn't in Ninja Kiwi's DGDATA format.";
        case BTD5_BAD_CHECK: return "The file's checksum doesn't match its contents, so it may be damaged or in another format.";
        case BTD5_NOT_JSON: return "The file decoded, but its contents aren't a profile in the expected form.";
        case BTD5_TOO_BIG: return "The file is too big to be a profile.";
        case BTD5_NOMEM: return "Out of memory.";
        default: return "Unknown error.";
    }
}

/* ---------- JSON scanning (offsets into j[0..n)) ---------- */

static size_t ws(const char *j, size_t n, size_t p)
{
    while (p < n && (j[p] == ' ' || j[p] == '\t' || j[p] == '\n' || j[p] == '\r')) p++;
    return p;
}

static size_t skip_str(const char *j, size_t n, size_t p)
{
    if (p >= n || j[p] != '"') return NONE;
    for (p++; p < n; p++) {
        u8 c = (u8)j[p];
        if (c < 0x20) return NONE;
        if (c == '\\') {
            if (++p >= n) return NONE;
            continue;
        }
        if (c == '"') return p + 1;
    }
    return NONE;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

static size_t skip_num(const char *j, size_t n, size_t p)
{
    if (p < n && j[p] == '-') p++;
    if (p >= n || !is_digit(j[p])) return NONE;
    if (j[p] == '0') p++;
    else while (p < n && is_digit(j[p])) p++;
    if (p < n && j[p] == '.') {
        p++;
        if (p >= n || !is_digit(j[p])) return NONE;
        while (p < n && is_digit(j[p])) p++;
    }
    if (p < n && (j[p] == 'e' || j[p] == 'E')) {
        p++;
        if (p < n && (j[p] == '+' || j[p] == '-')) p++;
        if (p >= n || !is_digit(j[p])) return NONE;
        while (p < n && is_digit(j[p])) p++;
    }
    return p;
}

static bool lit(const char *j, size_t n, size_t p, const char *w)
{
    size_t l = strlen(w);
    return p <= n && n - p >= l && !memcmp(j + p, w, l);
}

static size_t skip_val(const char *j, size_t n, size_t p, int depth)
{
    p = ws(j, n, p);
    if (p >= n || depth > MAX_DEPTH) return NONE;
    char c = j[p];
    if (c == '{' || c == '[') {
        char close = c == '{' ? '}' : ']';
        p = ws(j, n, p + 1);
        if (p < n && j[p] == close) return p + 1;
        for (;;) {
            if (c == '{') {
                p = ws(j, n, p);
                if ((p = skip_str(j, n, p)) == NONE) return NONE;
                p = ws(j, n, p);
                if (p >= n || j[p] != ':') return NONE;
                p++;
            }
            if ((p = skip_val(j, n, p, depth + 1)) == NONE) return NONE;
            p = ws(j, n, p);
            if (p >= n) return NONE;
            if (j[p] == ',') { p++; continue; }
            if (j[p] == close) return p + 1;
            return NONE;
        }
    }
    if (c == '"') return skip_str(j, n, p);
    if (lit(j, n, p, "true")) return p + 4;
    if (lit(j, n, p, "false")) return p + 5;
    if (lit(j, n, p, "null")) return p + 4;
    return skip_num(j, n, p);
}

bool btd5_json_valid(const char *j, size_t n)
{
    if (!j) return false;
    size_t p = skip_val(j, n, 0, 0);
    return p != NONE && ws(j, n, p) == n;
}

static bool root_is_object(const char *j, size_t n)
{
    size_t p = ws(j, n, 0);
    return p < n && j[p] == '{';
}

/* Is the string token at p exactly "key"? key has no quotes or backslashes. */
static bool key_is(const char *j, size_t n, size_t p, const char *key, size_t kl)
{
    return p < n && j[p] == '"' && n - p > kl + 1 && !memcmp(j + p + 1, key, kl) && j[p + 1 + kl] == '"';
}

/* Value of member key in the object at p, or NONE. */
static size_t member(const char *j, size_t n, size_t p, const char *key, size_t kl)
{
    p = ws(j, n, p);
    if (p >= n || j[p] != '{') return NONE;
    p = ws(j, n, p + 1);
    if (p < n && j[p] == '}') return NONE;
    for (;;) {
        p = ws(j, n, p);
        bool hit = key_is(j, n, p, key, kl);
        if ((p = skip_str(j, n, p)) == NONE) return NONE;
        p = ws(j, n, p);
        if (p >= n || j[p] != ':') return NONE;
        p = ws(j, n, p + 1);
        if (hit) return p;
        if ((p = skip_val(j, n, p, 1)) == NONE) return NONE;
        p = ws(j, n, p);
        if (p >= n || j[p] != ',') return NONE;
        p++;
    }
}

/* idx-th element of the array at p (or idx-th member value of an object, with its name). */
static size_t nth(const char *j, size_t n, size_t p, size_t idx, size_t *name, size_t *namelen)
{
    p = ws(j, n, p);
    if (p >= n || (j[p] != '[' && j[p] != '{')) return NONE;
    bool obj = j[p] == '{';
    char close = obj ? '}' : ']';
    p = ws(j, n, p + 1);
    if (p < n && j[p] == close) return NONE;
    for (size_t i = 0;; i++) {
        p = ws(j, n, p);
        if (obj) {
            size_t s = p;
            if ((p = skip_str(j, n, p)) == NONE) return NONE;
            if (name) { *name = s + 1; *namelen = p - s - 2; }
            p = ws(j, n, p);
            if (p >= n || j[p] != ':') return NONE;
            p = ws(j, n, p + 1);
        }
        if (i == idx) return p;
        if ((p = skip_val(j, n, p, 1)) == NONE) return NONE;
        p = ws(j, n, p);
        if (p >= n || j[p] != ',') return NONE;
        p++;
    }
}

/* Follows a path of member names separated by dots, from the root. */
static size_t resolve(const char *j, size_t n, const char *path)
{
    size_t p = ws(j, n, 0);
    while (p != NONE && *path) {
        const char *dot = strchr(path, '.');
        size_t kl = dot ? (size_t)(dot - path) : strlen(path);
        p = member(j, n, p, path, kl);
        path += kl + (dot ? 1 : 0);
    }
    return p;
}

/* A whole number at p (no fraction or exponent, at most 18 digits). */
static bool int_at(const char *j, size_t n, size_t p, s64 *v, size_t *end)
{
    if (p == NONE || p >= n) return false;
    size_t e = skip_num(j, n, p);
    if (e == NONE) return false;
    bool neg = j[p] == '-';
    size_t d = p + (neg ? 1 : 0);
    if (e - d > 18) return false;
    s64 x = 0;
    for (size_t i = d; i < e; i++) {
        if (!is_digit(j[i])) return false;
        x = x * 10 + (j[i] - '0');
    }
    *v = neg ? -x : x;
    if (end) *end = e;
    return true;
}

/* 1 true, 0 false, -1 not a bool. */
static int bool_at(const char *j, size_t n, size_t p)
{
    if (p == NONE) return -1;
    if (lit(j, n, p, "true")) return 1;
    if (lit(j, n, p, "false")) return 0;
    return -1;
}

bool btd5_get_int(const char *j, size_t n, const char *path, s64 *out)
{
    return int_at(j, n, resolve(j, n, path), out, NULL);
}

/* Number of false entries in an array of bools at p; -1 if it's not a non-empty array of bools. */
static int count_false(const char *j, size_t n, size_t p)
{
    if (p == NONE) return -1;
    p = ws(j, n, p);
    if (p >= n || j[p] != '[') return -1;
    int f = 0, k = 0;
    for (size_t i = 0;; i++) {
        size_t e = nth(j, n, p, i, NULL, NULL);
        if (e == NONE) break;
        int b = bool_at(j, n, e);
        if (b < 0) return -1;
        f += b == 0;
        k++;
        if (k > 100000) return -1;
    }
    return k > 0 ? f : -1;
}

/* ---------- editing ---------- */

static bool replace(Btd5Work *w, size_t s, size_t e, const char *txt)
{
    size_t tl = strlen(txt);
    if (s > e || e > w->n) return false;
    size_t nn = w->n - (e - s) + tl;
    if (nn + 1 > w->cap) return false;
    memmove(w->j + s + tl, w->j + e, w->n - e + 1); /* with the NUL */
    memcpy(w->j + s, txt, tl);
    w->n = nn;
    return true;
}

static bool set_int(Btd5Work *w, size_t p, s64 v)
{
    s64 old;
    size_t e;
    if (!int_at(w->j, w->n, p, &old, &e)) return false;
    if (old == v) return true;
    char t[24];
    snprintf(t, sizeof(t), "%lld", (long long)v);
    return replace(w, p, e, t);
}

static bool set_bool(Btd5Work *w, size_t p, bool v)
{
    int b = bool_at(w->j, w->n, p);
    if (b < 0) return false;
    if (b == (int)v) return true;
    return replace(w, p, p + (b ? 4 : 5), v ? "true" : "false");
}

/* Turns every entry of the array of bools at path p on. */
static void all_true(Btd5Work *w, size_t arr)
{
    if (count_false(w->j, w->n, arr) <= 0) return;
    for (size_t i = 0;; i++) {
        size_t e = nth(w->j, w->n, arr, i, NULL, NULL);
        if (e == NONE) break;
        if (bool_at(w->j, w->n, e) == 0 && !replace(w, e, e + 5, "true")) break;
    }
}

/* ---------- the editor ---------- */

enum { G_MAIN, G_XP, G_UNLOCK, G_COUNT };
static const char *const BTD5_GROUPS[G_COUNT] = { "Monkey Money, rank and mastery", "Tower experience", "Unlocks" };

typedef struct { const char *path, *label, *id; s64 min, max; bool bulk; } NumDef;
static const NumDef NUMS[] = {
    { "Items.MonkeyMoney", "Monkey Money", "mm", 0, 9999999, true },
    { "Items.Tokens", "Tokens", "tok", 0, 99999, true },
    { "Levels.Rank", "Rank", "rank", 1, 999, false },
    { "Levels.RankXP", "Rank experience", "rxp", 0, 2000000000, false },
    { "Mastery.UnlockedLevel", "Mastery levels unlocked", "mlv", 0, 5, true },
};
#define NNUMS ((int)(sizeof(NUMS) / sizeof(*NUMS)))
#define XP_MAX 1000000

typedef struct { const char *path, *label, *id; bool array; } UnlockDef;
static const UnlockDef UNLOCKS[] = {
    { "UnlockedTowers", "All towers", "ut", true },
    { NULL, "All upgrade paths", "up", true },              /* UnlockedTowerLevelUps.<tower>.PathA/PathB */
    { "UnlockedLevel4Upgrades", "All tier 4 upgrades", "u4", true },
    { "SandboxUnlocked", "Sandbox mode", "sb", false },
    { "FastTrackUnlocked", "Fast track", "ft", false },
};
#define NUNLOCKS ((int)(sizeof(UNLOCKS) / sizeof(*UNLOCKS)))

static bool plain_name(const char *s, size_t l)
{
    if (l == 0 || l > 48) return false;
    for (size_t i = 0; i < l; i++) {
        char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || is_digit(c) || c == '_')) return false;
    }
    return true;
}

/* "DartMonkey" -> "Dart Monkey" */
static void words(const char *s, size_t l, char *out, size_t outsz)
{
    size_t o = 0;
    for (size_t i = 0; i < l && o + 2 < outsz; i++) {
        bool up = s[i] >= 'A' && s[i] <= 'Z';
        if (i > 0 && up && ((s[i - 1] >= 'a' && s[i - 1] <= 'z') || is_digit(s[i - 1]))) out[o++] = ' ';
        out[o++] = s[i] == '_' ? ' ' : s[i];
    }
    out[o] = 0;
}

/* Every tower's PathA and PathB under UnlockedTowerLevelUps, except the developers' TestTower.
 * Returns the false entries in all of them (turning them on if asked), or -1 if there are none. */
static int upgrade_paths(Btd5Work *w, bool turn_on)
{
    int total = -1;
    for (size_t i = 0; i < 1000; i++) {
        size_t root = resolve(w->j, w->n, "UnlockedTowerLevelUps");
        if (root == NONE) break;
        size_t nm = 0, nl = 0;
        size_t t = nth(w->j, w->n, root, i, &nm, &nl);
        if (t == NONE) break;
        if (!plain_name(w->j + nm, nl) || (nl == 9 && !memcmp(w->j + nm, "TestTower", 9))) continue;
        for (int k = 0; k < 2; k++) {
            t = nth(w->j, w->n, root, i, &nm, &nl);
            size_t a = member(w->j, w->n, t, k ? "PathB" : "PathA", 5);
            int c = count_false(w->j, w->n, a);
            if (c < 0) continue;
            if (total < 0) total = 0;
            total += c;
            if (turn_on) all_true(w, a);
        }
    }
    return total;
}

static Btd5Work *as_work(const u8 *b, size_t size)
{
    if (size != sizeof(Btd5Work)) return NULL;
    Btd5Work *w = (Btd5Work *)(void *)(uintptr_t)b;
    return w->j ? w : NULL;
}

static bool btd5_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    Btd5Work *w = as_work(b, size);
    if (!w || !btd5_json_valid(w->j, w->n) || !root_is_object(w->j, w->n)) {
        snprintf(err, errsz, "This isn't a Bloons TD 5 profile.");
        return false;
    }
    return true;
}

static int btd5_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    Btd5Work *w = as_work(b, size);
    if (!w) return 0;
    const char *j = w->j;
    size_t n = w->n;
    int cap = g == G_XP ? 256 : 16;
    Field *f = fields_alloc(cap);
    if (!f) return -1;
    int k = 0;
    if (g == G_MAIN) {
        for (int i = 0; i < NNUMS; i++) {
            s64 v;
            if (!btd5_get_int(j, n, NUMS[i].path, &v) || v < NUMS[i].min || v > 2000000000) continue;
            field_int(&f[k++], NUMS[i].label, NUMS[i].id, v, NUMS[i].min, v > NUMS[i].max ? v : NUMS[i].max, NUMS[i].bulk);
        }
        int on = bool_at(j, n, resolve(j, n, "Mastery.Enabled"));
        if (on >= 0) {
            field_int(&f[k], "Mastery mode on (harder matches)", "men", on, 0, 1, false);
            f[k++].kind = FIELD_BOOL;
        }
    } else if (g == G_XP) {
        size_t arr = resolve(j, n, "Levels.Towers");
        for (size_t i = 0; k < cap; i++) {
            size_t el = nth(j, n, arr, i, NULL, NULL);
            if (el == NONE) break;
            size_t t = member(j, n, el, "Type", 4);
            size_t te = skip_str(j, n, t == NONE ? n : t);
            s64 xp;
            if (te == NONE || !plain_name(j + t + 1, te - t - 2) || !int_at(j, n, member(j, n, el, "XP", 2), &xp, NULL) ||
                xp < 0 || xp > 2000000000)
                continue;
            char label[96], id[64];
            words(j + t + 1, te - t - 2, label, sizeof(label));
            snprintf(id, sizeof(id), "x%zu:%.*s", i, (int)(te - t - 2), j + t + 1);
            field_int(&f[k++], label, id, xp, 0, xp > XP_MAX ? xp : XP_MAX, true);
        }
    } else if (g == G_UNLOCK) {
        for (int i = 0; i < NUNLOCKS; i++) {
            int locked;
            if (!UNLOCKS[i].path) locked = upgrade_paths(w, false);
            else if (UNLOCKS[i].array) locked = count_false(j, n, resolve(j, n, UNLOCKS[i].path));
            else {
                int b2 = bool_at(j, n, resolve(j, n, UNLOCKS[i].path));
                locked = b2 < 0 ? -1 : !b2;
            }
            if (locked < 0) continue;
            Field *x = &f[k++];
            char label[96];
            if (UNLOCKS[i].array && locked > 0) snprintf(label, sizeof(label), "%s (%d locked)", UNLOCKS[i].label, locked);
            else snprintf(label, sizeof(label), "%s", UNLOCKS[i].label);
            field_int(x, label, UNLOCKS[i].id, 0, 0, 1, true);
            if (locked == 0) {
                x->kind = FIELD_TEXT;   /* already on; turning things off isn't offered */
                x->bulk = false;
                snprintf(x->text, sizeof(x->text), "Unlocked");
            } else {
                x->kind = FIELD_BOOL;
            }
        }
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

static void apply_one(Btd5Work *w, int g, const Field *x)
{
    if (!x->changed || x->value < x->min || x->value > x->max) return;
    if (g == G_MAIN) {
        for (int i = 0; i < NNUMS; i++)
            if (!strcmp(x->id, NUMS[i].id) && x->kind == FIELD_INT) set_int(w, resolve(w->j, w->n, NUMS[i].path), x->value);
        if (!strcmp(x->id, "men") && x->kind == FIELD_BOOL) {
            s64 lvl = 0;
            /* With no mastery level unlocked the game would look for a level 0 that doesn't exist. */
            if (x->value == 1 && (!btd5_get_int(w->j, w->n, "Mastery.UnlockedLevel", &lvl) || lvl < 1)) return;
            set_bool(w, resolve(w->j, w->n, "Mastery.Enabled"), x->value == 1);
        }
    } else if (g == G_XP) {
        char *end;
        unsigned long i = strtoul(x->id + 1, &end, 10);
        if (x->id[0] != 'x' || *end != ':' || x->kind != FIELD_INT) return;
        const char *type = end + 1;
        size_t tl = strlen(type);
        size_t el = nth(w->j, w->n, resolve(w->j, w->n, "Levels.Towers"), i, NULL, NULL);
        size_t t = member(w->j, w->n, el == NONE ? w->n : el, "Type", 4);
        if (t == NONE || !key_is(w->j, w->n, t, type, tl)) return;  /* not the same tower any more */
        set_int(w, member(w->j, w->n, el, "XP", 2), x->value);
    } else if (g == G_UNLOCK && x->kind == FIELD_BOOL && x->value == 1) {
        for (int i = 0; i < NUNLOCKS; i++) {
            if (strcmp(x->id, UNLOCKS[i].id)) continue;
            if (!UNLOCKS[i].path) upgrade_paths(w, true);
            else if (UNLOCKS[i].array) all_true(w, resolve(w->j, w->n, UNLOCKS[i].path));
            else set_bool(w, resolve(w->j, w->n, UNLOCKS[i].path), true);
        }
    }
}

static void btd5_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    Btd5Work *w = as_work(b, size);
    if (!w) return;
    char *keep = malloc(w->n + 1);
    if (!keep) return;
    memcpy(keep, w->j, w->n + 1);
    size_t keep_n = w->n;
    for (int i = 0; i < n; i++) apply_one(w, g, &f[i]);
    if (!btd5_json_valid(w->j, w->n) || !root_is_object(w->j, w->n)) {   /* never keep a broken document */
        memcpy(w->j, keep, keep_n + 1);
        w->n = keep_n;
    }
    free(keep);
}

const GameMod MOD_BTD5 = { "Bloons TD 5", G_COUNT, BTD5_GROUPS, btd5_check, btd5_fields, btd5_apply, "Max all",
                           "The game's checksum is fixed for you.", NULL, NULL };
