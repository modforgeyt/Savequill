#include "art.h"
#include "plat.h"
#include "texdec.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zstd.h>

#define ART_MAX          8000            /* icons indexed */
#define WALK_MAX         20000           /* directory entries looked at */
#define WALK_DEPTH       8
#define FILE_MAX         (16u << 20)     /* largest file or unpacked archive read */
#define ARC_MAX          32
#define ARC_TOTAL        (32u << 20)
#define KEEP_MAX         (16u << 20)     /* decoded pictures kept in memory */
#define PEEK_MAX         64              /* "...icon..." pictures opened while indexing */
#define POOL_MAX         (2u << 20)
#define DICT_MAX         16
#define DECODES_PER_FRAME 3
#define HASH_SIZE        16384           /* power of two, > 2 * ART_MAX */

typedef struct {
    u32 key;      /* pool offset: lowercase name */
    u32 src;      /* pool offset of the file path, or the entry number in archive arc */
    u32 tex;      /* pool offset of the texture name inside the BNTX, 0 = the first */
    s32 arc;      /* -1 = a file of its own */
    u8 state;     /* 0 not decoded or dropped, 1 kept, 2 can't be decoded */
    u8 *rgba;
    int w, h;
} Art;

static Art *s_art;
static int s_n;
static char *s_pool;
static u32 s_pool_n, s_pool_cap;
static int *s_hash;
static struct { u8 *buf; size_t n; } s_arc[ARC_MAX];
static int s_arc_n;
static size_t s_arc_total, s_kept;
static ZSTD_DDict *s_dict[DICT_MAX];
static int s_dict_n;
static ZSTD_DCtx *s_dctx;
static u8 *s_spare;                     /* a picture that didn't fit in KEEP_MAX */
static int s_budget, s_walked, s_peeks;
static bool s_open;
static char s_root[512];

/* ---------- helpers ---------- */

static u32 pool_add(const char *s)
{
    size_t n = strlen(s) + 1, need = n + (s_pool_n ? 0 : 1);   /* offset 0 is kept for "" */
    if (need > POOL_MAX || s_pool_n > POOL_MAX - need) return 0;
    if (s_pool_n + need > s_pool_cap) {
        u32 cap = s_pool_cap ? s_pool_cap : 65536;
        while (cap < s_pool_n + need) cap *= 2;
        char *p = realloc(s_pool, cap);
        if (!p) return 0;
        s_pool = p;
        s_pool_cap = cap;
    }
    if (s_pool_n == 0) s_pool[s_pool_n++] = '\0';
    u32 at = s_pool_n;
    memcpy(s_pool + at, s, n);
    s_pool_n += (u32)n;
    return at;
}

static const char *pool(u32 off) { return s_pool && off < s_pool_n ? s_pool + off : ""; }

static void lower_copy(char *dst, size_t dstsz, const char *src, size_t n)
{
    size_t k = 0;
    for (; k < n && src[k] && k + 1 < dstsz; k++) {
        char c = src[k];
        dst[k] = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
    }
    dst[k] = '\0';
}

static bool ends_with(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    return a >= b && !strcmp(s + a - b, suf);
}

static u32 hash_str(const char *s)
{
    u32 h = 2166136261u;
    while (*s) h = (h ^ (u8)*s++) * 16777619u;
    return h;
}

static int hash_get(const char *key)
{
    if (!s_hash || !key[0]) return -1;
    for (u32 i = hash_str(key) & (HASH_SIZE - 1), probe = 0; probe < HASH_SIZE; probe++, i = (i + 1) & (HASH_SIZE - 1)) {
        int v = s_hash[i];
        if (v < 0) return -1;
        if (!strcmp(pool(s_art[v].key), key)) return v;
    }
    return -1;
}

static void hash_put(int idx)
{
    const char *key = pool(s_art[idx].key);
    for (u32 i = hash_str(key) & (HASH_SIZE - 1), probe = 0; probe < HASH_SIZE; probe++, i = (i + 1) & (HASH_SIZE - 1)) {
        if (s_hash[i] < 0) { s_hash[i] = idx; return; }
        if (!strcmp(pool(s_art[s_hash[i]].key), key)) return;   /* the first one found wins */
    }
}

/* key: a name, cut at its first '.', lowercase */
static bool add_art(const char *name, u32 src, s32 arc, const char *tex)
{
    if (s_n >= ART_MAX || !s_hash) return false;
    const char *dot = strchr(name, '.');
    char key[64];
    lower_copy(key, sizeof(key), name, dot ? (size_t)(dot - name) : strlen(name));
    if (!key[0] || hash_get(key) >= 0) return false;
    u32 k = pool_add(key), t = tex && tex[0] ? pool_add(tex) : 0;
    if (!k || (tex && tex[0] && !t)) return false;
    s_art[s_n] = (Art){ k, src, t, arc, 0, NULL, 0, 0 };
    hash_put(s_n);
    s_n++;
    return true;
}

static u8 *read_file(const char *path, size_t max, size_t *n)
{
    *n = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    u8 *b = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long sz = ftell(f);
        if (sz > 0 && (unsigned long)sz <= max && fseek(f, 0, SEEK_SET) == 0 && (b = malloc((size_t)sz))) {
            if (fread(b, 1, (size_t)sz, f) == (size_t)sz) *n = (size_t)sz;
            else { free(b); b = NULL; }
        }
    }
    fclose(f);
    return b;
}

/* ---------- unpacking ---------- */

typedef struct { const u8 *p; size_t n; u8 *own; } Blob;

static void blob_set(Blob *b, u8 *p, size_t n)
{
    free(b->own);
    b->own = p;
    b->p = p;
    b->n = n;
}

static u8 *zs_decode(const u8 *src, size_t n, size_t *outn)
{
    *outn = 0;
    unsigned long long sz = ZSTD_getFrameContentSize(src, n);
    if (sz == ZSTD_CONTENTSIZE_UNKNOWN || sz == ZSTD_CONTENTSIZE_ERROR || sz == 0 || sz > FILE_MAX) return NULL;
    if (!s_dctx && !(s_dctx = ZSTD_createDCtx())) return NULL;
    unsigned id = ZSTD_getDictID_fromFrame(src, n);
    const ZSTD_DDict *dict = NULL;
    if (id) {
        for (int i = 0; i < s_dict_n && !dict; i++)
            if (ZSTD_getDictID_fromDDict(s_dict[i]) == id) dict = s_dict[i];
        if (!dict) return NULL;
    }
    u8 *o = malloc((size_t)sz);
    if (!o) return NULL;
    size_t r = dict ? ZSTD_decompress_usingDDict(s_dctx, o, (size_t)sz, src, n, dict)
                    : ZSTD_decompressDCtx(s_dctx, o, (size_t)sz, src, n);
    if (ZSTD_isError(r) || r != sz) { free(o); return NULL; }
    *outn = (size_t)sz;
    return o;
}

/* Takes off zstd and Yaz0 wrappers (at most three layers). */
static bool unwrap(Blob *b)
{
    for (int round = 0; round < 3; round++) {
        if (b->n >= 4 && b->p[0] == 0x28 && b->p[1] == 0xB5 && b->p[2] == 0x2F && b->p[3] == 0xFD) {
            size_t n;
            u8 *o = zs_decode(b->p, b->n, &n);
            if (!o) return false;
            blob_set(b, o, n);
        } else if (b->n >= 4 && !memcmp(b->p, "Yaz0", 4)) {
            u8 *o;
            size_t n;
            if (!yaz0_decode(b->p, b->n, &o, &n, FILE_MAX)) return false;
            blob_set(b, o, n);
        } else {
            return true;
        }
    }
    return false;
}

static bool is_icon_file(const char *lname)
{
    return ends_with(lname, ".sbitemico") || ends_with(lname, ".bitemico") || ends_with(lname, ".bntx") ||
           ends_with(lname, ".bntx.zs") || ends_with(lname, ".sbntx") || ends_with(lname, ".bntx.szs");
}

static bool is_archive(const char *lname)
{
    static const char *const ext[] = { ".sarc", ".sarc.zs", ".szs", ".blarc", ".blarc.zs", ".pack", ".pack.zs", ".bfarc", ".sbfarc" };
    for (size_t i = 0; i < sizeof(ext) / sizeof(*ext); i++)
        if (ends_with(lname, ext[i])) return true;
    return false;
}

/* Several pictures in one BNTX ("...Icon...bntx"): index each texture by its own name. */
static void index_bntx_textures(const u8 *b, size_t n, u32 src, s32 arc)
{
    if (n < 0x30 || memcmp(b, "BNTX", 4) || memcmp(b + 0x20, "NX  ", 4)) return;
    u32 count = (u32)b[0x24] | (u32)b[0x25] << 8 | (u32)b[0x26] << 16 | (u32)b[0x27] << 24;
    u64 info = 0;
    for (int i = 7; i >= 0; i--) info = info << 8 | b[0x28 + i];
    if (count < 2 || count > 4096 || info > n || (n - info) / 8 < count) return;
    for (u32 t = 0; t < count; t++) {
        u64 p = 0, name = 0;
        for (int i = 7; i >= 0; i--) p = p << 8 | b[info + t * 8 + (u32)i];
        if (p > n || n - p < 0x90 || memcmp(b + p, "BRTI", 4)) continue;
        for (int i = 7; i >= 0; i--) name = name << 8 | b[p + 0x60 + (u32)i];
        if (name > n || n - name < 2) continue;
        size_t len = (size_t)b[name] | (size_t)b[name + 1] << 8;
        if (len == 0 || len > 60 || len > n - name - 2) continue;
        char tn[64];
        memcpy(tn, b + name + 2, len);
        tn[len] = '\0';
        if (memchr(tn, '\0', len)) continue;
        add_art(tn, src, arc, tn);
    }
}

static void index_archive(const char *path)
{
    if (s_arc_n >= ARC_MAX) return;
    Blob b = { 0 };
    size_t n;
    u8 *raw = read_file(path, FILE_MAX, &n);
    if (!raw) return;
    blob_set(&b, raw, n);
    if (!unwrap(&b) || sarc_count(b.p, b.n) <= 0 || s_arc_total + b.n > ARC_TOTAL) { free(b.own); return; }
    if (b.own != b.p) { free(b.own); return; }   /* can't happen: unwrap always owns */
    int a = s_arc_n;
    s_arc[a].buf = b.own;
    s_arc[a].n = b.n;
    int count = sarc_count(b.p, b.n), added = 0;
    for (int i = 0; i < count; i++) {
        char name[256], lname[256];
        const u8 *d;
        size_t len;
        if (!sarc_entry(b.p, b.n, i, name, sizeof(name), &d, &len)) continue;
        const char *base = strrchr(name, '/');
        base = base ? base + 1 : name;
        lower_copy(lname, sizeof(lname), base, strlen(base));
        if (!is_icon_file(lname)) continue;
        if (add_art(base, (u32)i, a, NULL)) added++;
        if (strstr(lname, "icon") && len >= 4 && !memcmp(d, "BNTX", 4)) index_bntx_textures(d, len, (u32)i, a);
    }
    (void)added;
    s_arc_n++;
    s_arc_total += b.n;
}

static void walk(char *path, size_t len, size_t cap, int depth, bool top)
{
    if (depth > WALK_DEPTH) return;
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && s_walked < WALK_MAX && s_n < ART_MAX) {
        s_walked++;
        const char *nm = e->d_name;
        if (!nm[0] || !strcmp(nm, ".") || !strcmp(nm, "..") || strchr(nm, '/')) continue;
        size_t nl = strlen(nm);
        if (len + nl + 2 > cap) continue;
        memcpy(path + len, nm, nl + 1);
        bool dir;
#ifdef DT_DIR
        if (e->d_type == DT_DIR) dir = true;
        else if (e->d_type == DT_REG) dir = false;
        else
#endif
        {
            struct stat st;
            if (stat(path, &st) != 0) { path[len] = '\0'; continue; }
            dir = S_ISDIR(st.st_mode);
        }
        char lname[256];
        lower_copy(lname, sizeof(lname), nm, nl);
        if (dir) {
            /* At the top only the UI folders: the rest of a game is models, sound and maps. */
            if (!top || !strcmp(lname, "ui") || !strcmp(lname, "layout")) {
                path[len + nl] = '/';
                path[len + nl + 1] = '\0';
                walk(path, len + nl + 1, cap, depth + 1, false);
            }
        } else if (!top) {
            if (is_icon_file(lname)) {
                u32 src = pool_add(path);
                if (src) add_art(nm, src, -1, NULL);
                if (src && strstr(lname, "icon") && s_peeks < PEEK_MAX) {
                    s_peeks++;
                    Blob b = { 0 };
                    size_t n;
                    u8 *raw = read_file(path, FILE_MAX, &n);
                    if (raw) {
                        blob_set(&b, raw, n);
                        if (unwrap(&b)) index_bntx_textures(b.p, b.n, src, -1);
                        free(b.own);
                    }
                }
            } else if (is_archive(lname) && strstr(lname, "icon") && s_peeks < PEEK_MAX) {
                s_peeks++;
                index_archive(path);
            }
        }
        path[len] = '\0';
    }
    closedir(d);
}

/* TOTK and later games compress with zstd dictionaries kept in Pack/ZsDic.pack.zs. */
static void load_dicts(void)
{
    char path[600];
    snprintf(path, sizeof(path), "%sPack/ZsDic.pack.zs", s_root);
    size_t n;
    u8 *raw = read_file(path, FILE_MAX, &n);
    if (!raw) return;
    Blob b = { 0 };
    blob_set(&b, raw, n);
    if (unwrap(&b)) {
        int count = sarc_count(b.p, b.n);
        for (int i = 0; i < count && s_dict_n < DICT_MAX; i++) {
            char name[128];
            const u8 *d;
            size_t len;
            if (!sarc_entry(b.p, b.n, i, name, sizeof(name), &d, &len) || !ends_with(name, ".zsdic") || len < 8) continue;
            ZSTD_DDict *dd = ZSTD_createDDict(d, len);   /* copies the dictionary */
            if (dd && ZSTD_getDictID_fromDDict(dd)) s_dict[s_dict_n++] = dd;
            else if (dd) ZSTD_freeDDict(dd);
        }
    }
    free(b.own);
}

/* ---------- public ---------- */

bool art_open(u64 app_id)
{
    art_close();
    if (!plat_game_data_open(app_id, s_root, sizeof(s_root))) return false;
    s_open = true;
    s_art = calloc(ART_MAX, sizeof(Art));
    s_hash = malloc(HASH_SIZE * sizeof(int));
    if (!s_art || !s_hash) { art_close(); return false; }
    for (int i = 0; i < HASH_SIZE; i++) s_hash[i] = -1;
    load_dicts();
    char path[1024];
    snprintf(path, sizeof(path), "%s", s_root);
    walk(path, strlen(path), sizeof(path), 0, true);
    return true;
}

void art_close(void)
{
    for (int i = 0; s_art && i < s_n; i++) free(s_art[i].rgba);
    free(s_art);
    s_art = NULL;
    s_n = 0;
    free(s_hash);
    s_hash = NULL;
    free(s_pool);
    s_pool = NULL;
    s_pool_n = s_pool_cap = 0;
    for (int i = 0; i < s_arc_n; i++) free(s_arc[i].buf);
    s_arc_n = 0;
    s_arc_total = s_kept = 0;
    for (int i = 0; i < s_dict_n; i++) ZSTD_freeDDict(s_dict[i]);
    s_dict_n = 0;
    if (s_dctx) ZSTD_freeDCtx(s_dctx);
    s_dctx = NULL;
    free(s_spare);
    s_spare = NULL;
    s_walked = s_peeks = 0;
    if (s_open) plat_game_data_close();
    s_open = false;
}

int art_count(void) { return s_n; }

int art_find(const char *field_id)
{
    if (!field_id || !s_n) return -1;
    const char *k = strrchr(field_id, ':');
    k = k ? k + 1 : field_id;
    char key[64], alt[72];
    lower_copy(key, sizeof(key), k, strlen(k));
    int i = hash_get(key);
    if (i < 0) { snprintf(alt, sizeof(alt), "%s_icon", key); i = hash_get(alt); }
    if (i < 0) { snprintf(alt, sizeof(alt), "icon_%s", key); i = hash_get(alt); }
    return i < 0 ? -1 : ART_ID_BASE + i;
}

void art_new_frame(void) { s_budget = 0; }

static bool decode(Art *a, u8 **rgba, int *w, int *h)
{
    Blob b = { 0 };
    if (a->arc >= 0) {
        if (a->arc >= s_arc_n) return false;
        if (!sarc_entry(s_arc[a->arc].buf, s_arc[a->arc].n, (int)a->src, NULL, 0, &b.p, &b.n)) return false;
    } else {
        size_t n;
        u8 *raw = read_file(pool(a->src), FILE_MAX, &n);
        if (!raw) return false;
        blob_set(&b, raw, n);
    }
    bool ok = unwrap(&b);
    if (ok && sarc_count(b.p, b.n) > 0) {          /* a picture packed on its own in a SARC */
        int count = sarc_count(b.p, b.n);
        const u8 *d = NULL;
        size_t len = 0;
        for (int i = 0; i < count; i++) {
            char name[128];
            if (sarc_entry(b.p, b.n, i, name, sizeof(name), &d, &len) && len >= 4 && !memcmp(d, "BNTX", 4)) break;
            d = NULL;
        }
        if (d) {
            u8 *copy = malloc(len);
            if (copy) { memcpy(copy, d, len); blob_set(&b, copy, len); }
            else ok = false;
        } else ok = false;
    }
    u8 *px = NULL;
    ok = ok && bntx_decode(b.p, b.n, a->tex ? pool(a->tex) : NULL, &px, w, h);
    free(b.own);
    if (!ok) return false;
    if (*w > ART_PX || *h > ART_PX) {
        u8 *small = tex_shrink(px, w, h, ART_PX);
        free(px);
        if (!small) return false;
        px = small;
    }
    *rgba = px;
    return true;
}

const u8 *art_rgba(int id, int *w, int *h)
{
    int i = id - ART_ID_BASE;
    if (i < 0 || i >= s_n) return NULL;
    Art *a = &s_art[i];
    if (a->state == 1) { *w = a->w; *h = a->h; return a->rgba; }
    if (a->state == 2 || s_budget >= DECODES_PER_FRAME) return NULL;
    s_budget++;
    u8 *px;
    int pw, ph;
    if (!decode(a, &px, &pw, &ph)) { a->state = 2; return NULL; }
    size_t sz = (size_t)pw * (size_t)ph * 4;
    *w = pw;
    *h = ph;
    if (s_kept + sz <= KEEP_MAX) {
        a->rgba = px;
        a->w = pw;
        a->h = ph;
        a->state = 1;
        s_kept += sz;
        return px;
    }
    free(s_spare);                 /* too many kept: hand this one out once, decode again later */
    s_spare = px;
    return px;
}
