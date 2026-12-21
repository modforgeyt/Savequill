// The Apps list: parsing, the checks on each entry and on each downloaded file.
#include "catalog.h"
#include "jsontext.h"
#include "sha256.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool catalog_ready(void) { return strcmp(CATALOG_OWNER, "GITHUB_USER") != 0 && CATALOG_OWNER[0]; }

static int hexv(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t put_utf8(char *o, size_t k, size_t cap, u32 cp)
{
    char t[4] = { 0 };
    size_t n;
    if (cp < 0x80) { t[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { t[0] = (char)(0xC0 | cp >> 6); t[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) { t[0] = (char)(0xE0 | cp >> 12); t[1] = (char)(0x80 | (cp >> 6 & 0x3F)); t[2] = (char)(0x80 | (cp & 0x3F)); n = 3; }
    else { t[0] = (char)(0xF0 | cp >> 18); t[1] = (char)(0x80 | (cp >> 12 & 0x3F)); t[2] = (char)(0x80 | (cp >> 6 & 0x3F)); t[3] = (char)(0x80 | (cp & 0x3F)); n = 4; }
    if (k + n >= cap) return 0;
    memcpy(o + k, t, n);
    return n;
}

/* A JSON string token (with its quotes) into out, escapes decoded. Control characters other than a
 * line break become spaces. Too long or broken: false. */
static bool str_val(const u8 *b, const JtTok *t, char *out, size_t outsz)
{
    if (t->len < 2 || b[t->off] != '"' || b[t->off + t->len - 1] != '"' || outsz == 0) return false;
    size_t k = 0, i = t->off + 1, end = t->off + t->len - 1;
    while (i < end) {
        u32 c = b[i++];
        if (c == '\\') {
            if (i >= end) return false;
            u8 e = b[i++];
            switch (e) {
                case 'n': c = '\n'; break;
                case 't': case 'r': case 'b': case 'f': c = ' '; break;
                case '"': case '\\': case '/': c = e; break;
                case 'u': {
                    if (i + 4 > end) return false;
                    int h[4];
                    for (int j = 0; j < 4; j++) if ((h[j] = hexv(b[i + j])) < 0) return false;
                    c = (u32)(h[0] << 12 | h[1] << 8 | h[2] << 4 | h[3]);
                    i += 4;
                    if (c >= 0xD800 && c < 0xDC00 && i + 6 <= end && b[i] == '\\' && b[i + 1] == 'u') {
                        int l[4];
                        bool okl = true;
                        for (int j = 0; j < 4; j++) if ((l[j] = hexv(b[i + 2 + j])) < 0) okl = false;
                        u32 lo = okl ? (u32)(l[0] << 12 | l[1] << 8 | l[2] << 4 | l[3]) : 0;
                        if (okl && lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 6; }
                        else c = '?';
                    } else if (c >= 0xD800 && c < 0xE000) c = '?';
                    if (c == 0) c = ' ';
                    break;
                }
                default: return false;
            }
            if (c < 0x20 && c != '\n') c = ' ';
            size_t w = put_utf8(out, k, outsz, c);
            if (!w) return false;
            k += w;
            continue;
        }
        if (c < 0x20) c = ' ';
        if (k + 1 >= outsz) return false;
        out[k++] = (char)c;
    }
    out[k] = '\0';
    /* Keep only whole UTF-8 letters; anything broken becomes '?'. */
    for (size_t p = 0; p < k;) {
        u8 c = (u8)out[p];
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        bool good = len && p + len <= k;
        for (size_t j = 1; good && j < len; j++) if (((u8)out[p + j] & 0xC0) != 0x80) good = false;
        if (!good) { out[p++] = '?'; continue; }
        p += len;
    }
    return true;
}

static bool id_ok(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n > 32 || s[0] == '-' || s[0] == '.') return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

static bool version_ok(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= 24) return false;
    for (size_t i = 0; i < n; i++)
        if (!(isdigit((unsigned char)s[i]) || s[i] == '.' || s[i] == 'v' || s[i] == '-' || isalpha((unsigned char)s[i]))) return false;
    return isdigit((unsigned char)s[s[0] == 'v' ? 1 : 0]) != 0;
}

static bool url_ok(const char *u)
{
    size_t pl = strlen(CATALOG_DL_PREFIX), n = strlen(u);
    if (!catalog_ready() || n <= pl + 4 || n >= 300) return false;
    if (strncmp(u, CATALOG_DL_PREFIX, pl) != 0) return false;
    if (strcmp(u + n - 4, ".nro") != 0) return false;
    if (!strstr(u + pl, "/releases/download/")) return false;
    for (size_t i = pl; i < n; i++) {
        unsigned char c = (unsigned char)u[i];
        if (!(isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.')) return false;   /* no %, ?, #, @ or spaces */
    }
    return !strstr(u, "..") && !strstr(u + 8, "//");
}

bool catalog_app_ok(const CatApp *a)
{
    if (!id_ok(a->id) || !a->name[0] || !version_ok(a->version) || !url_ok(a->url)) return false;
    if (a->size == 0 || a->size > CATALOG_MAX_NRO) return false;
    for (const char *p = a->name; *p; p++) if (*p == '\n') return false;
    u8 zero[32] = { 0 };
    return memcmp(a->sha256, zero, 32) != 0;
}

static bool member_str(const u8 *b, size_t n, size_t obj, const char *key, char *out, size_t outsz)
{
    JtTok t;
    return jt_member(b, n, obj, key, &t) && str_val(b, &t, out, outsz);
}

static bool hex_sha(const char *sha, u8 out[32])
{
    if (strlen(sha) != 64) return false;
    for (int i = 0; i < 32; i++) {
        int h = hexv(sha[2 * i]), l = hexv(sha[2 * i + 1]);
        if (h < 0 || l < 0) return false;
        out[i] = (u8)(h << 4 | l);
    }
    return true;
}

static bool parse_app(const u8 *b, size_t n, size_t obj, CatApp *a)
{
    memset(a, 0, sizeof(*a));
    char sha[80];
    JtTok t;
    s64 size = 0;
    if (!member_str(b, n, obj, "id", a->id, sizeof(a->id)) ||
        !member_str(b, n, obj, "name", a->name, sizeof(a->name)) ||
        !member_str(b, n, obj, "version", a->version, sizeof(a->version)) ||
        !member_str(b, n, obj, "url", a->url, sizeof(a->url)) ||
        !member_str(b, n, obj, "sha256", sha, sizeof(sha)) ||
        !jt_member(b, n, obj, "size", &t) || !jt_int(b, &t, &size))
        return false;
    if (!member_str(b, n, obj, "description", a->description, sizeof(a->description))) a->description[0] = '\0';
    if (size <= 0 || (u64)size > CATALOG_MAX_NRO || !hex_sha(sha, a->sha256)) return false;
    a->size = (u32)size;
    return catalog_app_ok(a);
}

bool catalog_parse_release(const u8 *b, size_t n, CatApp *out, char *why, size_t whysz)
{
    memset(out, 0, sizeof(*out));
    if (!catalog_ready()) { snprintf(why, whysz, "This copy was built without a GitHub account to check."); return false; }
    if (n > RELEASE_MAX_BYTES) { snprintf(why, whysz, "GitHub's answer is too big."); return false; }
    size_t top = jt_ws(b, n, 0);
    JtTok t, arr;
    char tag[40];
    if (top >= n || b[top] != '{' || !member_str(b, n, top, "tag_name", tag, sizeof(tag)) ||
        !jt_member(b, n, top, "assets", &arr) || b[arr.off] != '[') {
        snprintf(why, whysz, "GitHub's answer isn't in the expected form.");
        return false;
    }
    /* "latest" never gives a draft or a pre-release, but don't take one if it ever did */
    if ((jt_member(b, n, top, "draft", &t) && t.len == 4 && !memcmp(b + t.off, "true", 4)) ||
        (jt_member(b, n, top, "prerelease", &t) && t.len == 4 && !memcmp(b + t.off, "true", 4))) {
        snprintf(why, whysz, "The newest release is a test version.");
        return false;
    }
    snprintf(out->id, sizeof(out->id), "%s", RELEASE_APP_ID);   /* the app's own folder name, whatever the repo is called */
    snprintf(out->name, sizeof(out->name), "%s", APP_NAME);
    if (strlen(tag) >= sizeof(out->version)) { snprintf(why, whysz, "The release's version name is too long."); return false; }
    {
        const char *v = tag[0] == 'v' || tag[0] == 'V' ? tag + 1 : tag;
        memcpy(out->version, v, strlen(v) + 1);   /* shorter than out->version: checked above */
    }
    if (!version_ok(out->version)) { snprintf(why, whysz, "The release's version name isn't a version."); return false; }
    char want[300];
    if (snprintf(want, sizeof(want), RELEASE_DL_PREFIX "%s/" RELEASE_ASSET, tag) >= (int)sizeof(want)) {
        snprintf(why, whysz, "The release's version name is too long.");
        return false;
    }
    size_t end = arr.off + arr.len - 1, pos = jt_ws(b, n, arr.off + 1);
    int found = 0;
    bool nohash = false;
    while (pos < end) {
        size_t ve = jt_value_end(b, n, pos);
        if (!ve || ve > end) { snprintf(why, whysz, "GitHub's answer is damaged."); return false; }
        char name[80], url[300], dig[80];
        s64 size = 0;
        if (b[pos] == '{' && member_str(b, n, pos, "name", name, sizeof(name)) && !strcmp(name, RELEASE_ASSET)) {
            found++;
            if (member_str(b, n, pos, "browser_download_url", url, sizeof(url)) && !strcmp(url, want) &&
                jt_member(b, n, pos, "size", &t) && jt_int(b, &t, &size) && size > 0 && (u64)size <= CATALOG_MAX_NRO) {
                if (member_str(b, n, pos, "digest", dig, sizeof(dig)) && !strncmp(dig, "sha256:", 7) && hex_sha(dig + 7, out->sha256)) {
                    snprintf(out->url, sizeof(out->url), "%s", url);
                    out->size = (u32)size;
                } else {
                    nohash = true;
                }
            }
        }
        pos = jt_ws(b, n, ve);
        if (pos < end && b[pos] == ',') pos = jt_ws(b, n, pos + 1);
        else if (pos < end) { snprintf(why, whysz, "GitHub's answer is damaged."); return false; }
    }
    if (found > 1) { snprintf(why, whysz, "The release has more than one " RELEASE_ASSET ", so it isn't clear which to use."); return false; }
    if (!out->url[0]) {
        if (nohash) snprintf(why, whysz, "The release's " RELEASE_ASSET " has no SHA-256 from GitHub, so it can't be checked.");
        else snprintf(why, whysz, "The newest release has no " RELEASE_ASSET " from this repository.");
        return false;
    }
    if (!catalog_app_ok(out)) { snprintf(why, whysz, "The release didn't pass the safety checks."); return false; }
    return true;
}

bool catalog_parse(const u8 *b, size_t n, Catalog *out, char *why, size_t whysz)
{
    memset(out, 0, sizeof(*out));
    if (n > CATALOG_MAX_BYTES) { snprintf(why, whysz, "The app list is too big."); return false; }
    size_t top = jt_ws(b, n, 0);
    JtTok arr;
    if (top >= n || b[top] != '{' || !jt_member(b, n, top, "apps", &arr) || b[arr.off] != '[') {
        snprintf(why, whysz, "The app list isn't in the expected form.");
        return false;
    }
    size_t end = arr.off + arr.len - 1, pos = jt_ws(b, n, arr.off + 1);
    while (pos < end) {
        size_t ve = jt_value_end(b, n, pos);
        if (!ve || ve > end) { snprintf(why, whysz, "The app list is damaged."); return false; }
        CatApp a;
        bool dup = false;
        if (b[pos] == '{' && out->count < CATALOG_MAX_APPS && parse_app(b, n, pos, &a)) {
            for (int i = 0; i < out->count; i++) if (!strcmp(out->apps[i].id, a.id)) dup = true;
            if (!dup) out->apps[out->count++] = a;
            else out->skipped++;
        } else {
            out->skipped++;
        }
        pos = jt_ws(b, n, ve);
        if (pos < end && b[pos] == ',') pos = jt_ws(b, n, pos + 1);
        else if (pos < end) { snprintf(why, whysz, "The app list is damaged."); return false; }
    }
    return true;
}

int catalog_vcmp(const char *a, const char *b)
{
    if (*a == 'v' || *a == 'V') a++;
    if (*b == 'v' || *b == 'V') b++;
    for (int part = 0; part < 6; part++) {
        unsigned long x = 0, y = 0;
        while (isdigit((unsigned char)*a)) { if (x < 100000000ul) x = x * 10 + (unsigned long)(*a - '0'); a++; }
        while (isdigit((unsigned char)*b)) { if (y < 100000000ul) y = y * 10 + (unsigned long)(*b - '0'); b++; }
        if (x != y) return x < y ? -1 : 1;
        bool more_a = *a == '.', more_b = *b == '.';
        if (!more_a && !more_b) break;
        if (more_a) a++;
        if (more_b) b++;
    }
    return 0;
}

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

bool catalog_nro_version(const char *path, char *out, size_t outsz)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    u8 h[0x80], a[0x38];
    bool ok = false;
    if (fread(h, 1, sizeof(h), f) == sizeof(h) && !memcmp(h + 0x10, "NRO0", 4)) {
        u32 nro_size = rd32(h + 0x18);
        if (fseek(f, (long)nro_size, SEEK_SET) == 0 && fread(a, 1, sizeof(a), f) == sizeof(a) && !memcmp(a, "ASET", 4)) {
            u64 noff = (u64)rd32(a + 0x18) | (u64)rd32(a + 0x1C) << 32, nsz = (u64)rd32(a + 0x20) | (u64)rd32(a + 0x24) << 32;
            char v[0x11];
            if (nsz >= 0x3070 && noff < 0x10000000 && fseek(f, (long)(nro_size + noff + 0x3060), SEEK_SET) == 0 &&
                fread(v, 1, 0x10, f) == 0x10) {
                v[0x10] = '\0';
                size_t k = 0;
                while (k < 0x10 && v[k] && v[k] >= 0x20 && v[k] < 0x7F) k++;
                v[k] = '\0';
                if (k) { snprintf(out, outsz, "%s", v); ok = true; }
            }
        }
    }
    fclose(f);
    return ok;
}

const char *catalog_check_file(const char *path, const CatApp *a)
{
    FILE *f = fopen(path, "rb");
    if (!f) return "The download couldn't be read back.";
    Sha256 s;
    sha256_init(&s);
    u8 buf[16384], head[0x20];
    size_t n, total = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        if (total < sizeof(head)) memcpy(head + total, buf, n < sizeof(head) - total ? n : sizeof(head) - total);
        total += n;
        if (total > a->size) break;
        sha256_update(&s, buf, n);
    }
    bool err = ferror(f);
    fclose(f);
    if (err) return "The download couldn't be read back.";
    if (total != a->size) return "The download has the wrong size, so it wasn't installed.";
    u8 got[32];
    sha256_final(&s, got);
    if (memcmp(got, a->sha256, 32) != 0) return "The download doesn't match the SHA-256 it was listed with, so it wasn't installed.";
    if (total < sizeof(head) || memcmp(head + 0x10, "NRO0", 4) != 0) return "The download isn't a Switch homebrew app (.nro), so it wasn't installed.";
    return NULL;
}

bool catalog_paths(const char *switch_dir, const CatApp *a, char *dir, size_t dsz, char *file, size_t fsz)
{
    if (!id_ok(a->id)) return false;
    int n1 = snprintf(dir, dsz, "%s/%s", switch_dir, a->id);
    int n2 = snprintf(file, fsz, "%s/%s/%s.nro", switch_dir, a->id, a->id);
    return n1 > 0 && (size_t)n1 < dsz && n2 > 0 && (size_t)n2 < fsz;
}
