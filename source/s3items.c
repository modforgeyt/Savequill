/* Splatoon 3 item ids from the player's own RomFS tables. See s3items.h.
 * BYML layout: zeldamods.org/wiki/Byml (the header and the array, dict and string-table nodes
 * that these tables use). Every offset is checked against the buffer before it's read. */
#include "s3items.h"
#include "games.h"
#include "fsutil.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zstd.h>

const char *const S3_RSDB_TABLES[] = {
    "WeaponInfoMain", "NamePlateBgInfo", "BynameAdjectiveInfo", "BynameSubjectInfo", "EmoteInfo",
    "GearInfoHead", "GearInfoClothes", "GearInfoShoes",
};
const int S3_RSDB_TABLES_N = (int)(sizeof(S3_RSDB_TABLES) / sizeof(S3_RSDB_TABLES[0]));

/* Gear the game drops from the ownership lists when a save lists it (found by Kalamar in game). */
static const s32 GEAR_DROPPED[S3G_PARTS][4] = { { 3007, -1 }, { 1030, 6003, -1 }, { 2011, 3009, 3012, -1 } };

#define MAX_ROWS 200000

/* ---------- BYML v7, in place ---------- */

static u32 le24(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16); }

static bool strtab(const u8 *b, size_t n, u32 off, u32 *count)
{
    *count = 0;
    if (off == 0) return true;
    if ((size_t)off > n || n - off < 4 || b[off] != 0xC2) return false;
    u32 c = le24(b + off + 1);
    if (4 + 4 * ((u64)c + 1) > (u64)(n - off)) return false;
    *count = c;
    return true;
}

static bool tab_str(const S3Byml *y, u32 off, u32 count, u32 i, const char **s, size_t *len)
{
    if (i >= count) return false;
    const u8 *t = y->b + off + 4 + 4 * (size_t)i;
    u32 a = le32(t), e = le32(t + 4);
    if (a > e || (u64)off + e > y->n) return false;
    const u8 *p = y->b + off + a;
    const u8 *z = memchr(p, 0, e - a);
    if (!z) return false;
    *s = (const char *)p;
    *len = (size_t)(z - p);
    return true;
}

bool s3byml_open(S3Byml *y, const u8 *b, size_t n)
{
    memset(y, 0, sizeof(*y));
    if (!b || n < 16 || b[0] != 'Y' || b[1] != 'B') return false;  /* little-endian only, as on Switch */
    u32 ver = (u32)b[2] | ((u32)b[3] << 8);
    if (ver < 2 || ver > 7) return false;
    y->b = b;
    y->n = n;
    y->koff = le32(b + 4);
    y->soff = le32(b + 8);
    return strtab(b, n, y->koff, &y->kcount) && strtab(b, n, y->soff, &y->scount);
}

static bool dict_at(const S3Byml *y, size_t off, u32 *cnt)
{
    if (off > y->n || y->n - off < 4 || y->b[off] != 0xC1) return false;
    u32 c = le24(y->b + off + 1);
    if (4 + 8 * (u64)c > (u64)(y->n - off)) return false;
    *cnt = c;
    return true;
}

bool s3byml_rows(const S3Byml *y, bool (*fn)(const S3Byml *, size_t, u32, void *), void *ctx)
{
    size_t ro = le32(y->b + 12);
    if (ro > y->n || y->n - ro < 4 || y->b[ro] != 0xC0) return false;
    u32 c = le24(y->b + ro + 1);
    if (c > MAX_ROWS) return false;
    size_t vals = ro + 4 + (((size_t)c + 3) & ~(size_t)3);
    if (vals > y->n || (u64)(y->n - vals) < 4 * (u64)c) return false;
    for (u32 i = 0; i < c; i++) {
        if (y->b[ro + 4 + i] != 0xC1) continue;
        size_t d = le32(y->b + vals + 4 * (size_t)i);
        u32 dc;
        if (!dict_at(y, d, &dc)) return false;
        if (!fn(y, d, dc, ctx)) return false;
    }
    return true;
}

/* The type and raw value of key in the dict, or false. */
static bool lookup(const S3Byml *y, size_t dict, u32 cnt, const char *key, u8 *type, u32 *val)
{
    size_t kl = strlen(key);
    for (u32 j = 0; j < cnt; j++) {
        const u8 *e = y->b + dict + 4 + 8 * (size_t)j;
        const char *s;
        size_t len;
        if (tab_str(y, y->koff, y->kcount, le24(e), &s, &len) && len == kl && memcmp(s, key, kl) == 0) {
            *type = e[3];
            *val = le32(e + 4);
            return true;
        }
    }
    return false;
}

bool s3byml_int(const S3Byml *y, size_t dict, u32 cnt, const char *key, s64 *v)
{
    u8 t;
    u32 raw;
    if (!lookup(y, dict, cnt, key, &t, &raw)) return false;
    if (t == 0xD1) { *v = (s32)raw; return true; }
    if (t == 0xD3) { *v = raw; return true; }
    if (t == 0xD4 || t == 0xD5) {
        if (raw > y->n || y->n - raw < 8) return false;
        u64 x = (u64)le32(y->b + raw) | ((u64)le32(y->b + raw + 4) << 32);
        if (t == 0xD5 && x > (u64)INT64_MAX) return false;
        *v = (s64)x;
        return true;
    }
    return false;
}

bool s3byml_str(const S3Byml *y, size_t dict, u32 cnt, const char *key, const char **s, size_t *len)
{
    u8 t;
    u32 raw;
    return lookup(y, dict, cnt, key, &t, &raw) && t == 0xA0 && tab_str(y, y->soff, y->scount, raw, s, len);
}

static bool str_is(const char *s, size_t len, const char *want)
{
    return len == strlen(want) && memcmp(s, want, len) == 0;
}

/* ---------- the ability enum text ---------- */

bool s3_enum_value(const char *text, const char *name, size_t namelen, s32 *value)
{
    if (!text || namelen == 0) return false;
    const char *p = text;
    while (*p) {
        const char *end = strchr(p, ',');
        if (!end) end = p + strlen(p);
        const char *eq = memchr(p, '=', (size_t)(end - p));
        if (eq) {
            const char *a = p, *b = eq;
            while (a < b && *a == ' ') a++;
            while (b > a && b[-1] == ' ') b--;
            if ((size_t)(b - a) == namelen && memcmp(a, name, namelen) == 0) {
                const char *v = eq + 1;
                while (v < end && *v == ' ') v++;
                bool neg = v < end && *v == '-';
                if (neg) v++;
                s64 x = 0;
                int digits = 0;
                while (v < end && *v >= '0' && *v <= '9' && digits < 9) { x = x * 10 + (*v - '0'); v++; digits++; }
                while (v < end && *v == ' ') v++;
                if (digits == 0 || v != end) return false;
                *value = (s32)(neg ? -x : x);
                return true;
            }
        }
        p = *end ? end + 1 : end;
    }
    return false;
}

/* ---------- files ---------- */

static u8 *read_small(const char *path, size_t max, size_t *n)
{
    struct stat st;
    *n = 0;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (u64)st.st_size > max) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    u8 *b = malloc((size_t)st.st_size);
    bool ok = b && fread(b, 1, (size_t)st.st_size, f) == (size_t)st.st_size;
    fclose(f);
    if (!ok) { free(b); return NULL; }
    *n = (size_t)st.st_size;
    return b;
}

static u8 *unzstd(const u8 *src, size_t sn, size_t *outn)
{
    *outn = 0;
    ZSTD_DCtx *d = ZSTD_createDCtx();
    if (!d) return NULL;
    ZSTD_DCtx_setParameter(d, ZSTD_d_windowLogMax, 25);
    size_t cap = 1u << 20, len = 0;
    u8 *out = malloc(cap);
    ZSTD_inBuffer in = { src, sn, 0 };
    bool ok = out != NULL;
    while (ok) {
        if (len == cap) {
            if (cap >= S3_RSDB_MAX_PLAIN) { ok = false; break; }
            size_t nc = cap * 2 > S3_RSDB_MAX_PLAIN ? S3_RSDB_MAX_PLAIN : cap * 2;
            u8 *g = realloc(out, nc);
            if (!g) { ok = false; break; }
            out = g;
            cap = nc;
        }
        ZSTD_outBuffer o = { out, cap, len };
        size_t r = ZSTD_decompressStream(d, &o, &in);
        if (ZSTD_isError(r)) { ok = false; break; }
        len = o.pos;
        if (r == 0) {
            if (in.pos == in.size) break;          /* every frame read */
        } else if (in.pos == in.size && o.pos < o.size) {
            ok = false;                            /* the frame is cut short */
        }
    }
    ZSTD_freeDCtx(d);
    if (!ok || len == 0) { free(out); return NULL; }
    *outn = len;
    return out;
}

/* The one file in dir for this table. */
static bool find_table(const char *dir, const char *name, char *path, size_t pathsz, char *err, size_t errsz)
{
    char prefix[64];
    const char *suffix = ".rstbl.byml.zs";
    snprintf(prefix, sizeof(prefix), "%s.Product.", name);
    size_t pl = strlen(prefix), sl = strlen(suffix);
    DIR *dp = opendir(dir);
    if (!dp) { snprintf(err, errsz, "The folder %s isn't there.", dir); return false; }
    int found = 0;
    struct dirent *e;
    while ((e = readdir(dp)) != NULL) {
        const char *f = e->d_name;
        size_t fl = strlen(f);
        if (fl <= pl + sl || strncmp(f, prefix, pl) != 0 || strcmp(f + fl - sl, suffix) != 0) continue;
        if (memchr(f + pl, '.', fl - pl - sl)) continue;   /* e.g. a .Product.<tag>.<other>.rstbl */
        if (++found == 1) {
            int r = snprintf(path, pathsz, "%s/%s", dir, f);
            if (r <= 0 || (size_t)r >= pathsz) found = 99;
        }
    }
    closedir(dp);
    if (found == 1) return true;
    if (found == 0) snprintf(err, errsz, "%s.Product.<version>.rstbl.byml.zs is missing from %s.", name, dir);
    else snprintf(err, errsz, "%s has more than one %s table. Copy the RSDB folder from one game version only.", dir, name);
    return false;
}

typedef struct {
    int kind;            /* S3I_* or 100 + S3G_* */
    const char *abil;
    s32 *ids;
    S3GearInfo *gear;
    int n, cap, unknown_skill;
} Collect;

static bool push(Collect *c, s32 id, s32 rarity, s32 skill)
{
    if (c->n >= MAX_ROWS) return false;
    if (c->n == c->cap) {
        int nc = c->cap ? c->cap * 2 : 256;
        if (c->kind >= 100) {
            S3GearInfo *g = realloc(c->gear, (size_t)nc * sizeof(*g));
            if (!g) return false;
            c->gear = g;
        } else {
            s32 *g = realloc(c->ids, (size_t)nc * sizeof(*g));
            if (!g) return false;
            c->ids = g;
        }
        c->cap = nc;
    }
    if (c->kind >= 100) c->gear[c->n++] = (S3GearInfo){ id, rarity, skill };
    else c->ids[c->n++] = id;
    return true;
}

static bool row(const S3Byml *y, size_t d, u32 cnt, void *ctx)
{
    Collect *c = ctx;
    s64 id;
    const char *s;
    size_t len;
    if (!s3byml_int(y, d, cnt, "Id", &id) || id < 0 || id > INT32_MAX) return true;
    if (c->kind == S3I_WEAPON)
        return !s3byml_str(y, d, cnt, "Type", &s, &len) || !str_is(s, len, "Versus") || push(c, (s32)id, 0, 0);
    if (c->kind < 100) return push(c, (s32)id, 0, 0);

    int part = c->kind - 100;
    s64 rarity;
    if (!s3byml_str(y, d, cnt, "HowToGet", &s, &len) || str_is(s, len, "Impossible")) return true;
    for (int k = 0; GEAR_DROPPED[part][k] >= 0; k++)
        if (GEAR_DROPPED[part][k] == id) return true;
    if (!s3byml_int(y, d, cnt, "Rarity", &rarity) || rarity < 0 || rarity > 14) return true;
    s32 skill;
    if (!s3byml_str(y, d, cnt, "Skill", &s, &len) || !s3_enum_value(c->abil, s, len, &skill) || skill < 0) {
        c->unknown_skill++;
        return true;
    }
    return push(c, (s32)id, (s32)rarity, skill);
}

static int cmp_s32(const void *a, const void *b) { s32 x = *(const s32 *)a, y = *(const s32 *)b; return (x > y) - (x < y); }
static int cmp_gear(const void *a, const void *b) { return cmp_s32(&((const S3GearInfo *)a)->id, &((const S3GearInfo *)b)->id); }

void s3items_free(S3Items *it)
{
    for (int k = 0; k < S3I_KINDS; k++) free(it->ids[k]);
    for (int k = 0; k < S3G_PARTS; k++) free(it->gear[k]);
    memset(it, 0, sizeof(*it));
}

bool s3items_load(const char *dir, const char *abilities, S3Items *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof(*out));
    out->gear_ok = abilities != NULL;
    for (int t = 0; t < S3_RSDB_TABLES_N; t++) {
        bool gear = t >= S3I_KINDS;
        if (gear && !out->gear_ok) break;
        char path[PATH_LEN];
        if (!find_table(dir, S3_RSDB_TABLES[t], path, sizeof(path), err, errsz)) goto fail;
        size_t zn, pn;
        u8 *z = read_small(path, S3_RSDB_MAX_FILE, &zn);
        if (!z) { snprintf(err, errsz, "%s couldn't be read (or it's over 16 MB).", path); goto fail; }
        u8 *p = unzstd(z, zn, &pn);
        free(z);
        if (!p) { snprintf(err, errsz, "%s didn't unpack. Copy it again from a fresh dump.", path); goto fail; }
        S3Byml y;
        Collect c = { gear ? 100 + (t - S3I_KINDS) : t, abilities, NULL, NULL, 0, 0, 0 };
        bool ok = s3byml_open(&y, p, pn) && s3byml_rows(&y, row, &c);
        free(p);
        if (ok && gear && c.n == 0 && c.unknown_skill > 0) {   /* the ability names don't fit these tables */
            free(c.gear);
            for (int k = 0; k < S3G_PARTS; k++) { free(out->gear[k]); out->gear[k] = NULL; out->ngear[k] = 0; }
            out->gear_ok = false;
            out->gear_unknown_skill = 0;
            break;
        }
        if (!ok || c.n == 0) {
            free(c.ids);
            free(c.gear);
            snprintf(err, errsz, "%s isn't a table this app can read%s.", path, ok ? " (it had no items)" : "");
            goto fail;
        }
        if (gear) {
            qsort(c.gear, (size_t)c.n, sizeof(*c.gear), cmp_gear);
            int m = 0;
            for (int i = 0; i < c.n; i++) if (m == 0 || c.gear[m - 1].id != c.gear[i].id) c.gear[m++] = c.gear[i];
            out->gear[t - S3I_KINDS] = c.gear;
            out->ngear[t - S3I_KINDS] = m;
            out->gear_unknown_skill += c.unknown_skill;
        } else {
            qsort(c.ids, (size_t)c.n, sizeof(*c.ids), cmp_s32);
            int m = 0;
            for (int i = 0; i < c.n; i++) if (m == 0 || c.ids[m - 1] != c.ids[i]) c.ids[m++] = c.ids[i];
            out->ids[t] = c.ids;
            out->n[t] = m;
        }
    }
    return true;
fail:
    s3items_free(out);
    return false;
}
