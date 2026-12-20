#include "jsontext.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static bool is_ws(u8 c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

size_t jt_ws(const u8 *b, size_t n, size_t pos)
{
    while (pos < n && is_ws(b[pos])) pos++;
    return pos;
}

/* Just past the closing quote of the string starting at pos, or 0. */
static size_t str_end(const u8 *b, size_t n, size_t pos)
{
    for (size_t i = pos + 1; i < n; i++) {
        if (b[i] == '\\') { i++; continue; }
        if (b[i] == '"') return i + 1;
    }
    return 0;
}

size_t jt_value_end(const u8 *b, size_t n, size_t pos)
{
    if (pos >= n) return 0;
    u8 c = b[pos];
    if (c == '"') return str_end(b, n, pos);
    if (c == '{' || c == '[') {
        size_t depth = 0;
        for (size_t i = pos; i < n; i++) {
            u8 d = b[i];
            if (d == '"') {
                size_t e = str_end(b, n, i);
                if (!e) return 0;
                i = e - 1;
            } else if (d == '{' || d == '[') {
                depth++;
            } else if (d == '}' || d == ']') {
                if (--depth == 0) return i + 1;
            }
        }
        return 0;
    }
    if (c == '}' || c == ']' || c == ',' || c == ':' || is_ws(c)) return 0;
    size_t i = pos;
    while (i < n && !is_ws(b[i]) && b[i] != ',' && b[i] != '}' && b[i] != ']' && b[i] != ':' && b[i] != '"') i++;
    return i;
}

bool jt_next_member(const u8 *b, size_t n, size_t obj, size_t *it, JtTok *key, JtTok *val)
{
    if (obj >= n || b[obj] != '{') return false;
    size_t pos = jt_ws(b, n, *it ? *it : obj + 1);
    if (pos >= n || b[pos] != '"') return false;
    size_t ke = str_end(b, n, pos);
    if (!ke) return false;
    size_t c = jt_ws(b, n, ke);
    if (c >= n || b[c] != ':') return false;
    size_t v = jt_ws(b, n, c + 1), ve = jt_value_end(b, n, v);
    if (!ve) return false;
    key->off = pos + 1;
    key->len = ke - pos - 2;
    val->off = v;
    val->len = ve - v;
    size_t after = jt_ws(b, n, ve);
    if (after < n && b[after] == ',') *it = after + 1;
    else *it = n; /* the next call finds nothing */
    return true;
}

bool jt_member(const u8 *b, size_t n, size_t obj, const char *key, JtTok *out)
{
    size_t it = 0, kl = strlen(key);
    JtTok k, v;
    while (it < n && jt_next_member(b, n, obj, &it, &k, &v)) {
        if (k.len == kl && memcmp(b + k.off, key, kl) == 0) { *out = v; return true; }
    }
    return false;
}

bool jt_path(const u8 *b, size_t n, const char *const *keys, int nkeys, JtTok *out)
{
    size_t cur = jt_ws(b, n, 0);
    JtTok t = { 0, 0 };
    if (nkeys <= 0) return false;
    for (int i = 0; i < nkeys; i++) {
        if (cur >= n || b[cur] != '{' || !jt_member(b, n, cur, keys[i], &t)) return false;
        cur = t.off;
    }
    *out = t;
    return true;
}

bool jt_find(const u8 *b, size_t n, const char *path, JtTok *out)
{
    char parts[12][64];
    const char *keys[12];
    int k = 0;
    const char *p = path;
    while (*p) {
        const char *s = strchr(p, '/');
        size_t l = s ? (size_t)(s - p) : strlen(p);
        if (k == 12 || l == 0 || l >= sizeof(parts[0])) return false;
        memcpy(parts[k], p, l);
        parts[k][l] = '\0';
        keys[k] = parts[k];
        k++;
        p += l;
        if (*p == '/') p++;
    }
    return jt_path(b, n, keys, k, out);
}

bool jt_int(const u8 *b, const JtTok *t, s64 *out)
{
    char tmp[32];
    if (t->len == 0 || t->len >= sizeof(tmp)) return false;
    memcpy(tmp, b + t->off, t->len);
    tmp[t->len] = '\0';
    size_t i = tmp[0] == '-' ? 1 : 0, digits = 0;
    while (tmp[i] >= '0' && tmp[i] <= '9') { i++; digits++; }
    if (!digits) return false;
    size_t int_end = i;
    if (tmp[i] == '.') {
        i++;
        if (tmp[i] != '0') return false;
        while (tmp[i] == '0') i++;
    }
    if (tmp[i]) return false;
    tmp[int_end] = '\0';
    errno = 0;
    long long v = strtoll(tmp, NULL, 10);
    if (errno) return false;
    *out = (s64)v;
    return true;
}

bool jt_str(const u8 *b, const JtTok *t, char *out, size_t outsz)
{
    if (t->len < 2 || b[t->off] != '"' || b[t->off + t->len - 1] != '"' || t->len - 2 >= outsz) return false;
    for (size_t i = 1; i + 1 < t->len; i++) {
        u8 c = b[t->off + i];
        if (c == '\\' || c < 0x20) return false;
        out[i - 1] = (char)c;
    }
    out[t->len - 2] = '\0';
    return true;
}

/* ---------- editing ---------- */

bool jt_edit_begin(JtEdit *e, const u8 *b, size_t body, size_t extra)
{
    memset(e, 0, sizeof(*e));
    if (extra > ((size_t)-1) / 2 - body) return false;
    e->cap = body + extra;
    e->buf = malloc(e->cap ? e->cap : 1);
    if (!e->buf) return false;
    memcpy(e->buf, b, body);
    e->len = e->body = body;
    return true;
}

bool jt_edit_set(JtEdit *e, const char *path, const char *text)
{
    JtTok t;
    size_t l = strlen(text);
    if (!jt_find(e->buf, e->len, path, &t)) return false;
    if (e->len - t.len + l > e->cap) return false;
    size_t tail = t.off + t.len;
    memmove(e->buf + t.off + l, e->buf + tail, e->len - tail);
    memcpy(e->buf + t.off, text, l);
    e->len = e->len - t.len + l;
    if (!e->any || t.off < e->first) e->first = t.off;
    e->last_end = t.off + l;
    e->any = true;
    return true;
}

/* Takes up to need whitespace bytes out from start on, outside strings. Returns how many. */
static size_t squeeze(JtEdit *e, size_t start, size_t need, bool breaks_too)
{
    size_t w = start, took = 0;
    bool in_str = false;
    for (size_t r = start; r < e->len; r++) {
        u8 c = e->buf[r];
        if (in_str) {
            if (c == '\\' && r + 1 < e->len) { e->buf[w++] = c; c = e->buf[++r]; }
            else if (c == '"') in_str = false;
        } else if (c == '"') {
            in_str = true;
        } else if (took < need && (c == ' ' || c == '\t' || (breaks_too && (c == '\r' || c == '\n')))) {
            took++;
            continue;
        }
        e->buf[w++] = c;
    }
    e->len = w;
    return took;
}

bool jt_edit_finish(JtEdit *e)
{
    if (!e->any) return true;
    if (e->len > e->body) {
        size_t need = e->len - e->body;
        need -= squeeze(e, e->first, need, false);
        if (need) need -= squeeze(e, 0, need, false);
        if (need) need -= squeeze(e, 0, need, true);
        if (need) return false;
    } else if (e->len < e->body) {
        size_t pad = e->body - e->len, p = e->last_end;
        bool in_str = false;
        while (p < e->len) { /* the next run of whitespace outside a string */
            u8 c = e->buf[p];
            if (in_str) {
                if (c == '\\') p++;
                else if (c == '"') in_str = false;
            } else if (c == '"') {
                in_str = true;
            } else if (is_ws(c)) {
                break;
            }
            p++;
        }
        if (p > e->len) p = e->len;
        memmove(e->buf + p + pad, e->buf + p, e->len - p);
        memset(e->buf + p, ' ', pad);
        e->len += pad;
    }
    return e->len == e->body;
}

void jt_edit_free(JtEdit *e)
{
    free(e->buf);
    memset(e, 0, sizeof(*e));
}
