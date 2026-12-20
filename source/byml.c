#include "byml.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALIGN4(x) (((x) + 3u) & ~(size_t)3u)

static void set_err(char *err, size_t errsz, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void set_err(char *err, size_t errsz, const char *fmt, ...)
{
    if (!err || !errsz) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errsz, fmt, ap);
    va_end(ap);
}

bool byml_is_container(const BymlNode *n) { return n && (n->type == BYML_ARRAY || n->type == BYML_DICT); }

static void free_node(BymlNode *n)
{
    free(n->str);
    if (n->kids)
        for (u32 i = 0; i < n->count; i++) free_node(&n->kids[i]);
    if (n->keys)
        for (u32 i = 0; i < n->count; i++) free(n->keys[i]);
    free(n->kids);
    free(n->keys);
    memset(n, 0, sizeof(*n));
}

void byml_free(BymlDoc *doc)
{
    if (!doc) return;
    free_node(&doc->root);
    doc->root.type = BYML_NULL;
}

/* ---------- reading ---------- */

typedef struct {
    const u8 *b;
    size_t n;
    bool be;
    const char **keys;
    u32 nkeys;
    const char **strs;
    u32 nstrs;
    size_t nodes, text;
    char *err;
    size_t errsz;
} Reader;

static u32 r16(const Reader *p, size_t o) { const u8 *b = p->b + o; return p->be ? (u32)(b[0] << 8 | b[1]) : (u32)(b[1] << 8 | b[0]); }
static u32 r24(const Reader *p, size_t o)
{
    const u8 *b = p->b + o;
    return p->be ? ((u32)b[0] << 16 | (u32)b[1] << 8 | b[2]) : ((u32)b[2] << 16 | (u32)b[1] << 8 | b[0]);
}
static u32 r32(const Reader *p, size_t o)
{
    const u8 *b = p->b + o;
    return p->be ? ((u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3])
                 : ((u32)b[3] << 24 | (u32)b[2] << 16 | (u32)b[1] << 8 | b[0]);
}
static u64 r64(const Reader *p, size_t o)
{
    u64 hi = r32(p, p->be ? o : o + 4), lo = r32(p, p->be ? o + 4 : o);
    return hi << 32 | lo;
}

static bool in_file(const Reader *p, u64 off, u64 len) { return off <= p->n && len <= p->n - off; }

static char *copy_text(Reader *p, const char *s)
{
    size_t len = strlen(s) + 1;
    if (len > BYML_MAX_TEXT - p->text) { set_err(p->err, p->errsz, "too much text"); return NULL; }
    p->text += len;
    char *c = malloc(len);
    if (!c) { set_err(p->err, p->errsz, "out of memory"); return NULL; }
    memcpy(c, s, len);
    return c;
}

static bool read_table(Reader *p, u32 off, const char ***out, u32 *count, const char *what)
{
    *out = NULL;
    *count = 0;
    if (off == 0) return true;
    if (!in_file(p, off, 4) || p->b[off] != 0xC2) {
        set_err(p->err, p->errsz, "bad %s table", what);
        return false;
    }
    u32 cnt = r24(p, off + 1);
    if (!in_file(p, (u64)off + 4, 4 * ((u64)cnt + 1))) {
        set_err(p->err, p->errsz, "%s table runs past the end", what);
        return false;
    }
    if (cnt == 0) return true;
    const char **t = calloc(cnt, sizeof(*t));
    if (!t) { set_err(p->err, p->errsz, "out of memory"); return false; }
    for (u32 i = 0; i < cnt; i++) {
        u64 s = (u64)off + r32(p, off + 4 + 4 * (size_t)i);
        if (s >= p->n || !memchr(p->b + s, 0, p->n - (size_t)s)) {
            free(t);
            set_err(p->err, p->errsz, "%s %u is outside the file", what, i);
            return false;
        }
        t[i] = (const char *)(p->b + s);
    }
    *out = t;
    *count = cnt;
    return true;
}

static bool read_container(Reader *p, u8 type, u32 off, BymlNode *out, int depth);

static bool read_value(Reader *p, u8 type, u32 word, BymlNode *out, int depth)
{
    if (++p->nodes > BYML_MAX_NODES) { set_err(p->err, p->errsz, "too many values"); return false; }
    out->type = type;
    switch (type) {
        case BYML_STR:
            if (word >= p->nstrs) { set_err(p->err, p->errsz, "string %u doesn't exist", word); return false; }
            return (out->str = copy_text(p, p->strs[word])) != NULL;
        case BYML_BOOL:  out->v.b = word != 0; return true;
        case BYML_INT:   out->v.i = (s32)word; return true;
        case BYML_FLOAT:
        case BYML_UINT:  out->v.u = word; return true;
        case BYML_NULL:  return true;
        case BYML_INT64:
        case BYML_UINT64:
        case BYML_DOUBLE:
            if (!in_file(p, word, 8)) { set_err(p->err, p->errsz, "64-bit value is outside the file"); return false; }
            out->v.u64 = r64(p, word);
            return true;
        case BYML_ARRAY:
        case BYML_DICT:
            return read_container(p, type, word, out, depth + 1);
        default:
            set_err(p->err, p->errsz, "unsupported value type 0x%02X", type);
            return false;
    }
}

typedef struct { const char *k; u32 i; } KeyIdx;

static int cmp_keyidx(const void *a, const void *b)
{
    int c = strcmp(((const KeyIdx *)a)->k, ((const KeyIdx *)b)->k);
    if (c) return c;
    u32 x = ((const KeyIdx *)a)->i, y = ((const KeyIdx *)b)->i;
    return x < y ? -1 : x > y;
}

/* Child indexes of a dict in key order. Returns false on a repeated key or out of memory. */
static bool dict_order(const BymlNode *d, u32 *idx)
{
    if (d->count < 2) {
        if (d->count) idx[0] = 0;
        return true;
    }
    KeyIdx *ki = malloc(d->count * sizeof(*ki));
    if (!ki) return false;
    for (u32 i = 0; i < d->count; i++) ki[i] = (KeyIdx){ d->keys[i], i };
    qsort(ki, d->count, sizeof(*ki), cmp_keyidx);
    bool ok = true;
    for (u32 i = 0; i < d->count; i++) {
        idx[i] = ki[i].i;
        if (i && !strcmp(ki[i - 1].k, ki[i].k)) ok = false;
    }
    free(ki);
    return ok;
}

static bool read_container(Reader *p, u8 type, u32 off, BymlNode *out, int depth)
{
    if (depth > BYML_MAX_DEPTH) { set_err(p->err, p->errsz, "nested too deeply"); return false; }
    if (!in_file(p, off, 4) || p->b[off] != type) {
        set_err(p->err, p->errsz, "bad container at 0x%X", off);
        return false;
    }
    u32 cnt = r24(p, off + 1);
    size_t vals = type == BYML_ARRAY ? off + 4 + ALIGN4((size_t)cnt) : off + 4;
    u64 need = type == BYML_ARRAY ? 4 * (u64)cnt : 8 * (u64)cnt;
    if (!in_file(p, vals, need)) { set_err(p->err, p->errsz, "container at 0x%X runs past the end", off); return false; }
    if (cnt > BYML_MAX_NODES - p->nodes) { set_err(p->err, p->errsz, "too many values"); return false; }
    out->type = type;
    if (cnt == 0) return true;
    out->kids = calloc(cnt, sizeof(*out->kids));
    if (type == BYML_DICT) out->keys = calloc(cnt, sizeof(*out->keys));
    if (!out->kids || (type == BYML_DICT && !out->keys)) { set_err(p->err, p->errsz, "out of memory"); return false; }
    out->count = cnt;
    for (u32 i = 0; i < cnt; i++) {
        u8 t;
        u32 w;
        if (type == BYML_ARRAY) {
            t = p->b[off + 4 + i];
            w = r32(p, vals + 4 * (size_t)i);
        } else {
            size_t e = off + 4 + 8 * (size_t)i;
            u32 k = r24(p, e);
            t = p->b[e + 3];
            w = r32(p, e + 4);
            if (k >= p->nkeys) { set_err(p->err, p->errsz, "key %u doesn't exist", k); return false; }
            if (!(out->keys[i] = copy_text(p, p->keys[k]))) return false;
        }
        if (!read_value(p, t, w, &out->kids[i], depth)) return false;
    }
    if (type == BYML_DICT) {
        u32 *idx = malloc(cnt * sizeof(*idx));
        bool ok = idx && dict_order(out, idx);
        free(idx);
        if (!ok) { set_err(p->err, p->errsz, "a key is repeated (or out of memory)"); return false; }
    }
    return true;
}

bool byml_parse(const u8 *buf, size_t size, BymlDoc *doc, char *err, size_t errsz)
{
    memset(doc, 0, sizeof(*doc));
    doc->root.type = BYML_NULL;
    Reader p = { .b = buf, .n = size, .err = err, .errsz = errsz };
    if (size < 0x10) { set_err(err, errsz, "too small"); return false; }
    if (buf[0] == 'B' && buf[1] == 'Y') p.be = true;
    else if (!(buf[0] == 'Y' && buf[1] == 'B')) { set_err(err, errsz, "not a BYML file"); return false; }
    doc->big_endian = p.be;
    doc->version = (u16)r16(&p, 2);
    if (doc->version < 2 || doc->version > 4) {
        set_err(err, errsz, "BYML version %u isn't supported", doc->version);
        return false;
    }
    bool ok = read_table(&p, r32(&p, 4), &p.keys, &p.nkeys, "key") &&
              read_table(&p, r32(&p, 8), &p.strs, &p.nstrs, "string");
    u32 root = r32(&p, 0xC);
    if (ok && root) {
        if (!in_file(&p, root, 1) || (buf[root] != BYML_ARRAY && buf[root] != BYML_DICT)) {
            set_err(err, errsz, "bad root");
            ok = false;
        } else {
            p.nodes = 1;
            ok = read_container(&p, buf[root], root, &doc->root, 1);
        }
    }
    free(p.keys);
    free(p.strs);
    if (!ok) byml_free(doc);
    return ok;
}

/* ---------- writing ---------- */

typedef struct {
    u8 *b;
    size_t len, cap;
    bool be, oom;
    const char **keys;
    size_t nkeys, keycap;
    const char **strs;
    size_t nstrs, strcap;
    char *err;
    size_t errsz;
} Writer;

static size_t w_add(Writer *w, size_t n)
{
    if (w->oom) return SIZE_MAX;
    if (n > UINT32_MAX || w->len > UINT32_MAX - n) { w->oom = true; set_err(w->err, w->errsz, "file too large"); return SIZE_MAX; }
    if (w->len + n > w->cap) {
        size_t c = w->cap ? w->cap : 4096;
        while (c < w->len + n) c *= 2;
        u8 *nb = realloc(w->b, c);
        if (!nb) { w->oom = true; set_err(w->err, w->errsz, "out of memory"); return SIZE_MAX; }
        w->b = nb;
        w->cap = c;
    }
    size_t at = w->len;
    memset(w->b + at, 0, n);
    w->len += n;
    return at;
}

static void w_align(Writer *w, size_t a)
{
    size_t pad = (a - w->len % a) % a;
    if (pad) w_add(w, pad);
}

static void put24(Writer *w, size_t o, u32 v)
{
    u8 *b = w->b + o;
    if (w->be) { b[0] = (u8)(v >> 16); b[1] = (u8)(v >> 8); b[2] = (u8)v; }
    else { b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); }
}
static void put32(Writer *w, size_t o, u32 v)
{
    u8 *b = w->b + o;
    if (w->be) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }
    else { b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); }
}
static void put16(Writer *w, size_t o, u32 v)
{
    u8 *b = w->b + o;
    if (w->be) { b[0] = (u8)(v >> 8); b[1] = (u8)v; }
    else { b[0] = (u8)v; b[1] = (u8)(v >> 8); }
}

static bool push(Writer *w, const char ***arr, size_t *n, size_t *cap, const char *s)
{
    if (*n == *cap) {
        size_t c = *cap ? *cap * 2 : 256;
        const char **na = realloc(*arr, c * sizeof(*na));
        if (!na) { set_err(w->err, w->errsz, "out of memory"); return false; }
        *arr = na;
        *cap = c;
    }
    (*arr)[(*n)++] = s;
    return true;
}

static bool collect(Writer *w, const BymlNode *n, int depth)
{
    if (depth > BYML_MAX_DEPTH) { set_err(w->err, w->errsz, "nested too deeply"); return false; }
    if (n->type == BYML_STR) {
        if (!n->str) { set_err(w->err, w->errsz, "empty string node"); return false; }
        return push(w, &w->strs, &w->nstrs, &w->strcap, n->str);
    }
    if (!byml_is_container(n)) return true;
    for (u32 i = 0; i < n->count; i++) {
        if (n->type == BYML_DICT && !push(w, &w->keys, &w->nkeys, &w->keycap, n->keys[i])) return false;
        if (!collect(w, &n->kids[i], depth + 1)) return false;
    }
    return true;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

static size_t sort_unique(const char **a, size_t n)
{
    if (n < 2) return n;
    qsort(a, n, sizeof(*a), cmp_str);
    size_t o = 1;
    for (size_t i = 1; i < n; i++)
        if (strcmp(a[i], a[o - 1])) a[o++] = a[i];
    return o;
}

static u32 find(const char **a, size_t n, const char *s)
{
    const char **f = bsearch(&s, a, n, sizeof(*a), cmp_str);
    return f ? (u32)(f - a) : UINT32_MAX;
}

static u32 write_table(Writer *w, const char **t, size_t n)
{
    if (!n) return 0;
    w_align(w, 4);
    size_t off = w_add(w, 4 + 4 * (n + 1));
    if (off == SIZE_MAX) return 0;
    w->b[off] = 0xC2;
    put24(w, off + 1, (u32)n);
    for (size_t i = 0; i < n; i++) {
        size_t len = strlen(t[i]) + 1;
        size_t at = w_add(w, len);
        if (at == SIZE_MAX) return 0;
        memcpy(w->b + at, t[i], len);
        put32(w, off + 4 + 4 * i, (u32)(at - off));
    }
    put32(w, off + 4 + 4 * n, (u32)(w->len - off));
    w_align(w, 4);
    return (u32)off;
}

static bool write_container(Writer *w, const BymlNode *n, int depth, u32 *off_out);

static bool write_value(Writer *w, const BymlNode *n, int depth, u32 *word)
{
    switch (n->type) {
        case BYML_STR:
            *word = find(w->strs, w->nstrs, n->str);
            return *word != UINT32_MAX;
        case BYML_BOOL:  *word = n->v.b ? 1 : 0; return true;
        case BYML_INT:
        case BYML_UINT:
        case BYML_FLOAT: *word = n->v.u; return true;
        case BYML_NULL:  *word = 0; return true;
        case BYML_INT64:
        case BYML_UINT64:
        case BYML_DOUBLE: {
            w_align(w, 8);
            size_t at = w_add(w, 8);
            if (at == SIZE_MAX) return false;
            u32 hi = (u32)(n->v.u64 >> 32), lo = (u32)n->v.u64;
            put32(w, at, w->be ? hi : lo);
            put32(w, at + 4, w->be ? lo : hi);
            *word = (u32)at;
            return true;
        }
        case BYML_ARRAY:
        case BYML_DICT:
            return write_container(w, n, depth + 1, word);
        default:
            set_err(w->err, w->errsz, "unsupported value type 0x%02X", n->type);
            return false;
    }
}

static bool write_container(Writer *w, const BymlNode *n, int depth, u32 *off_out)
{
    if (depth > BYML_MAX_DEPTH) { set_err(w->err, w->errsz, "nested too deeply"); return false; }
    if (n->count >= (1u << 24)) { set_err(w->err, w->errsz, "too many items in one list"); return false; }
    w_align(w, 4);
    size_t cnt = n->count;
    size_t body = n->type == BYML_ARRAY ? ALIGN4(cnt) + 4 * cnt : 8 * cnt;
    size_t off = w_add(w, 4 + body);
    if (off == SIZE_MAX) return false;
    w->b[off] = n->type;
    put24(w, off + 1, (u32)cnt);
    *off_out = (u32)off;
    if (n->type == BYML_ARRAY) {
        size_t vals = off + 4 + ALIGN4(cnt);
        for (size_t i = 0; i < cnt; i++) {
            u32 word;
            if (!write_value(w, &n->kids[i], depth, &word)) return false;
            w->b[off + 4 + i] = n->kids[i].type;
            put32(w, vals + 4 * i, word);
        }
        return true;
    }
    u32 *idx = cnt ? malloc(cnt * sizeof(*idx)) : NULL;
    if (cnt && (!idx || !dict_order(n, idx))) {
        free(idx);
        set_err(w->err, w->errsz, "a key is repeated (or out of memory)");
        return false;
    }
    bool ok = true;
    for (size_t j = 0; j < cnt && ok; j++) {
        const BymlNode *kid = &n->kids[idx[j]];
        u32 key = find(w->keys, w->nkeys, n->keys[idx[j]]), word;
        ok = key != UINT32_MAX && write_value(w, kid, depth, &word);
        if (ok) {
            size_t e = off + 4 + 8 * j;
            put24(w, e, key);
            w->b[e + 3] = kid->type;
            put32(w, e + 4, word);
        }
    }
    free(idx);
    return ok;
}

bool byml_write(const BymlDoc *doc, u8 **out, size_t *outlen, char *err, size_t errsz)
{
    *out = NULL;
    *outlen = 0;
    Writer w = { .be = doc->big_endian, .err = err, .errsz = errsz };
    if (doc->root.type != BYML_NULL && !byml_is_container(&doc->root)) {
        set_err(err, errsz, "the root must be a list or a dictionary");
        return false;
    }
    bool ok = collect(&w, &doc->root, 1);
    if (ok) {
        w.nkeys = sort_unique(w.keys, w.nkeys);
        w.nstrs = sort_unique(w.strs, w.nstrs);
        if (w.nkeys >= (1u << 24) || w.nstrs >= (1u << 24)) { set_err(err, errsz, "too many strings"); ok = false; }
    }
    if (ok && w_add(&w, 0x10) != SIZE_MAX) {
        w.b[0] = w.be ? 'B' : 'Y';
        w.b[1] = w.be ? 'Y' : 'B';
        put16(&w, 2, doc->version);
        u32 k = write_table(&w, w.keys, w.nkeys);
        u32 s = write_table(&w, w.strs, w.nstrs);
        u32 root = 0;
        if (doc->root.type != BYML_NULL) ok = write_container(&w, &doc->root, 1, &root);
        if (ok && !w.oom) {
            put32(&w, 4, k);
            put32(&w, 8, s);
            put32(&w, 0xC, root);
        }
    }
    ok = ok && !w.oom;
    free(w.keys);
    free(w.strs);
    if (!ok) {
        if (err && !err[0]) set_err(err, errsz, "couldn't write the file");
        free(w.b);
        return false;
    }
    *out = w.b;
    *outlen = w.len;
    return true;
}

/* ---------- helpers ---------- */

BymlNode *byml_dict_get(const BymlNode *dict, const char *key)
{
    if (!dict || dict->type != BYML_DICT) return NULL;
    for (u32 i = 0; i < dict->count; i++)
        if (!strcmp(dict->keys[i], key)) return &dict->kids[i];
    return NULL;
}

bool byml_set_str(BymlNode *n, const char *s)
{
    size_t len = strlen(s) + 1;
    char *c = malloc(len);
    if (!c) return false;
    memcpy(c, s, len);
    free(n->str);
    n->str = c;
    n->type = BYML_STR;
    return true;
}

float byml_float(const BymlNode *n) { float f; memcpy(&f, &n->v.u, sizeof(f)); return f; }
double byml_double(const BymlNode *n) { double d; memcpy(&d, &n->v.u64, sizeof(d)); return d; }
void byml_set_float(BymlNode *n, float f) { memcpy(&n->v.u, &f, sizeof(f)); }
void byml_set_double(BymlNode *n, double d) { memcpy(&n->v.u64, &d, sizeof(d)); }
