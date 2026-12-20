/* Save downloader core: the save list, download checks and unpacking plan. No network code here;
 * plat_http_get() does the transfer, so all of this also runs in the PC tests. */
#include "nxsaves.h"
#include "fsutil.h"
#include "sha1.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH_MAXLEN 1024
#define MAX_DEPTH   32

static void seterr(char *err, size_t errsz, const char *msg)
{
    if (err && errsz) snprintf(err, errsz, "%s", msg);
}

void nxs_free(NxsIndex *ix)
{
    for (int i = 0; i < ix->count; i++) free(ix->e[i].path);
    free(ix->e);
    memset(ix, 0, sizeof(*ix));
}

/* ---------- small JSON reader for GitHub's tree response ---------- */

typedef struct { const char *j; size_t n, p; } Js;

static void jws(Js *s) { while (s->p < s->n && (s->j[s->p] == ' ' || s->j[s->p] == '\n' || s->j[s->p] == '\r' || s->j[s->p] == '\t')) s->p++; }
static bool jlit(Js *s, char c) { jws(s); if (s->p < s->n && s->j[s->p] == c) { s->p++; return true; } return false; }

static int hex4(const char *h)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int c = h[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return -1;
        v = v << 4 | d;
    }
    return v;
}

static bool put(char *out, size_t outsz, size_t *k, u32 c)
{
    char b[4];
    int m;
    if (c < 0x80) { b[0] = (char)c; m = 1; }
    else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); m = 2; }
    else if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); m = 3; }
    else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); m = 4; }
    if (!out) return true;
    if (*k + (size_t)m >= outsz) return false;
    memcpy(out + *k, b, (size_t)m);
    *k += (size_t)m;
    return true;
}

/* Reads a string; out may be NULL to skip it. Fails if it doesn't fit. */
static bool jstr(Js *s, char *out, size_t outsz)
{
    jws(s);
    if (s->p >= s->n || s->j[s->p] != '"') return false;
    s->p++;
    size_t k = 0;
    while (s->p < s->n) {
        u8 c = (u8)s->j[s->p++];
        if (c == '"') { if (out) out[k] = '\0'; return true; }
        if (c < 0x20) return false;
        if (c != '\\') {
            if (out) { if (k + 1 >= outsz) return false; out[k++] = (char)c; }
            continue;
        }
        if (s->p >= s->n) return false;
        char e = s->j[s->p++];
        u32 cp;
        switch (e) {
            case '"': cp = '"'; break;   case '\\': cp = '\\'; break; case '/': cp = '/'; break;
            case 'b': cp = 8; break;     case 'f': cp = 12; break;    case 'n': cp = 10; break;
            case 'r': cp = 13; break;    case 't': cp = 9; break;
            case 'u': {
                if (s->p + 4 > s->n) return false;
                int h = hex4(s->j + s->p);
                if (h < 0) return false;
                s->p += 4;
                cp = (u32)h;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (s->p + 6 > s->n || s->j[s->p] != '\\' || s->j[s->p + 1] != 'u') return false;
                    int lo = hex4(s->j + s->p + 2);
                    if (lo < 0xDC00 || lo > 0xDFFF) return false;
                    s->p += 6;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + ((u32)lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return false;
                }
                break;
            }
            default: return false;
        }
        if (!put(out, outsz, &k, cp)) return false;
    }
    return false;
}

static bool jskip(Js *s, int depth);

static bool jnum_u64(Js *s, u64 *v, bool *is_int)
{
    jws(s);
    size_t st = s->p;
    if (s->p < s->n && s->j[s->p] == '-') s->p++;
    size_t ds = s->p;
    while (s->p < s->n && isdigit((u8)s->j[s->p])) s->p++;
    if (s->p == ds) return false;
    bool integer = s->j[st] != '-';
    if (s->p < s->n && s->j[s->p] == '.') {
        integer = false;
        s->p++;
        size_t f = s->p;
        while (s->p < s->n && isdigit((u8)s->j[s->p])) s->p++;
        if (s->p == f) return false;
    }
    if (s->p < s->n && (s->j[s->p] == 'e' || s->j[s->p] == 'E')) {
        integer = false;
        s->p++;
        if (s->p < s->n && (s->j[s->p] == '+' || s->j[s->p] == '-')) s->p++;
        size_t f = s->p;
        while (s->p < s->n && isdigit((u8)s->j[s->p])) s->p++;
        if (s->p == f) return false;
    }
    u64 x = 0;
    if (integer) {
        if (s->p - ds > 18) integer = false;
        else for (size_t i = ds; i < s->p; i++) x = x * 10 + (u64)(s->j[i] - '0');
    }
    if (v) *v = x;
    if (is_int) *is_int = integer;
    return true;
}

static bool jskip(Js *s, int depth)
{
    if (depth > MAX_DEPTH) return false;
    jws(s);
    if (s->p >= s->n) return false;
    char c = s->j[s->p];
    if (c == '"') return jstr(s, NULL, 0);
    if (c == '{' || c == '[') {
        char close = c == '{' ? '}' : ']';
        s->p++;
        if (jlit(s, close)) return true;
        for (;;) {
            if (c == '{') {
                if (!jstr(s, NULL, 0) || !jlit(s, ':')) return false;
            }
            if (!jskip(s, depth + 1)) return false;
            if (jlit(s, ',')) continue;
            return jlit(s, close);
        }
    }
    static const char *const lits[] = { "true", "false", "null" };
    for (int i = 0; i < 3; i++) {
        size_t l = strlen(lits[i]);
        if (s->p + l <= s->n && memcmp(s->j + s->p, lits[i], l) == 0) { s->p += l; return true; }
    }
    return jnum_u64(s, NULL, NULL);
}

static bool ends_with_ci(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return false;
    for (size_t i = 0; i < b; i++)
        if (tolower((u8)s[a - b + i]) != tolower((u8)suf[i])) return false;
    return true;
}

static bool valid_utf8(const char *s)
{
    const u8 *p = (const u8 *)s;
    while (*p) {
        u8 c = *p;
        int extra;
        u32 cp;
        if (c < 0x80) { p++; continue; }
        if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
        else return false;
        for (int i = 1; i <= extra; i++) {
            if ((p[i] & 0xC0) != 0x80) return false;
            cp = cp << 6 | (p[i] & 0x3F);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        p += extra + 1;
    }
    return true;
}

/* A repo path we are willing to keep: under NXS_DIR, one plain .zip name, no control characters. */
static bool good_path(const char *path)
{
    size_t dl = strlen(NXS_DIR);
    if (strncmp(path, NXS_DIR, dl) != 0) return false;
    const char *name = path + dl;
    if (!*name || strchr(name, '/') || strchr(name, '\\') || !ends_with_ci(name, ".zip")) return false;
    if (strlen(path) >= PATH_MAXLEN - 1) return false;
    for (const u8 *p = (const u8 *)path; *p; p++)
        if (*p < 0x20 || *p == 0x7F) return false;
    return valid_utf8(path);
}

static bool good_sha(const char *s)
{
    if (strlen(s) != 40) return false;
    for (int i = 0; i < 40; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

static int add_entry(NxsIndex *ix, int *cap, const char *path, const char *sha, u64 size)
{
    if (ix->count == *cap) {
        int nc = *cap ? *cap * 2 : 256;
        if (nc > 65536) return -1;
        NxsEntry *ne = realloc(ix->e, (size_t)nc * sizeof(*ne));
        if (!ne) return -1;
        ix->e = ne;
        *cap = nc;
    }
    NxsEntry *e = &ix->e[ix->count];
    e->path = strdup(path);
    if (!e->path) return -1;
    e->name = e->path + strlen(NXS_DIR);
    e->size = size;
    memcpy(e->sha, sha, 41);
    ix->count++;
    return 0;
}

static int cmp_entry(const void *a, const void *b)
{
    return strcmp(((const NxsEntry *)a)->name, ((const NxsEntry *)b)->name);
}

int nxs_parse_tree(const char *json, size_t n, NxsIndex *ix, char *err, size_t errsz)
{
    memset(ix, 0, sizeof(*ix));
    Js s = { json, n, 0 };
    int cap = 0;
    bool saw_tree = false;
    if (!jlit(&s, '{')) goto bad;
    if (!jlit(&s, '}')) {
        for (;;) {
            char key[32];
            Js save = s;
            if (!jstr(&s, key, sizeof(key))) { s = save; if (!jstr(&s, NULL, 0)) goto bad; key[0] = '\0'; }
            if (!jlit(&s, ':')) goto bad;
            if (strcmp(key, "tree") == 0) {
                saw_tree = true;
                if (!jlit(&s, '[')) goto bad;
                if (!jlit(&s, ']')) {
                    for (;;) {
                        if (!jlit(&s, '{')) goto bad;
                        char path[PATH_MAXLEN] = "", type[16] = "", sha[48] = "";
                        u64 size = 0;
                        bool has_size = false, path_ok = true;
                        if (!jlit(&s, '}')) {
                            for (;;) {
                                char k[16];
                                Js sv = s;
                                if (!jstr(&s, k, sizeof(k))) { s = sv; if (!jstr(&s, NULL, 0)) goto bad; k[0] = '\0'; }
                                if (!jlit(&s, ':')) goto bad;
                                if (strcmp(k, "path") == 0) {
                                    Js sv2 = s;
                                    if (!jstr(&s, path, sizeof(path))) { s = sv2; path_ok = false; if (!jskip(&s, 2)) goto bad; }
                                } else if (strcmp(k, "type") == 0) {
                                    Js sv2 = s;
                                    if (!jstr(&s, type, sizeof(type))) { s = sv2; type[0] = '\0'; if (!jskip(&s, 2)) goto bad; }
                                } else if (strcmp(k, "sha") == 0) {
                                    Js sv2 = s;
                                    if (!jstr(&s, sha, sizeof(sha))) { s = sv2; sha[0] = '\0'; if (!jskip(&s, 2)) goto bad; }
                                } else if (strcmp(k, "size") == 0) {
                                    bool is_int = false;
                                    Js sv2 = s;
                                    if (jnum_u64(&s, &size, &is_int)) has_size = is_int;
                                    else { s = sv2; if (!jskip(&s, 2)) goto bad; }
                                } else if (!jskip(&s, 2)) {
                                    goto bad;
                                }
                                if (jlit(&s, ',')) continue;
                                if (!jlit(&s, '}')) goto bad;
                                break;
                            }
                        }
                        if (path_ok && strcmp(type, "blob") == 0 && has_size && good_sha(sha) && good_path(path) &&
                            size > 0 && size <= NXS_FILE_MAX) {
                            if (add_entry(ix, &cap, path, sha, size) != 0) { seterr(err, errsz, "Out of memory."); nxs_free(ix); return -1; }
                        }
                        if (jlit(&s, ',')) continue;
                        if (!jlit(&s, ']')) goto bad;
                        break;
                    }
                }
            } else if (!jskip(&s, 1)) {
                goto bad;
            }
            if (jlit(&s, ',')) continue;
            if (!jlit(&s, '}')) goto bad;
            break;
        }
    }
    jws(&s);
    if (s.p != s.n || !saw_tree) goto bad;
    if (ix->count == 0) { seterr(err, errsz, "GitHub's list had no saves in it."); nxs_free(ix); return -1; }
    qsort(ix->e, (size_t)ix->count, sizeof(*ix->e), cmp_entry);
    return 0;
bad:
    seterr(err, errsz, "GitHub's answer wasn't a save list in the expected form.");
    nxs_free(ix);
    return -1;
}

/* ---------- cache ---------- */

int nxs_cache_write(const NxsIndex *ix, const char *path)
{
    char tmp[PATH_MAXLEN];
    if ((size_t)snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= sizeof(tmp)) return -1;
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    bool ok = fprintf(f, "NXSAVES 1 %lld %d\n", ix->fetched, ix->count) > 0;
    for (int i = 0; ok && i < ix->count; i++)
        ok = fprintf(f, "%llu %s %s\n", (unsigned long long)ix->e[i].size, ix->e[i].sha, ix->e[i].path) > 0;
    if (fclose(f) != 0) ok = false;
    if (!ok) { remove(tmp); return -1; }
    remove(path);
    if (rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}

int nxs_cache_read(NxsIndex *ix, const char *path)
{
    memset(ix, 0, sizeof(*ix));
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char line[PATH_MAXLEN + 80];
    long long t = 0;
    int count = 0, cap = 0;
    if (!fgets(line, sizeof(line), f) || sscanf(line, "NXSAVES 1 %lld %d", &t, &count) != 2 || count <= 0 || count > 65536) {
        fclose(f);
        return -1;
    }
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        if (l == 0 || line[l - 1] != '\n') goto bad;
        line[--l] = '\0';
        char *sp1 = strchr(line, ' ');
        if (!sp1) goto bad;
        char *sp2 = strchr(sp1 + 1, ' ');
        if (!sp2) goto bad;
        *sp1 = *sp2 = '\0';
        char *end = NULL;
        if (!isdigit((u8)line[0]) || strlen(line) > 18) goto bad;
        unsigned long long sz = strtoull(line, &end, 10);
        if (*end || sz == 0 || sz > NXS_FILE_MAX || !good_sha(sp1 + 1) || !good_path(sp2 + 1)) goto bad;
        if (add_entry(ix, &cap, sp2 + 1, sp1 + 1, sz) != 0) goto bad;
    }
    fclose(f);
    if (ix->count != count) { nxs_free(ix); return -1; }
    ix->fetched = t;
    qsort(ix->e, (size_t)ix->count, sizeof(*ix->e), cmp_entry);
    return 0;
bad:
    fclose(f);
    nxs_free(ix);
    return -1;
}

/* ---------- names ---------- */

static bool title_at(const char *p, u64 *v)
{
    if (p[0] != '[' || p[17] != ']') return false;
    u64 x = 0;
    for (int i = 1; i <= 16; i++) {
        int c = p[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        x = x << 4 | (u64)d;
    }
    *v = x;
    return true;
}

bool nxs_name_has_title(const char *name, u64 title)
{
    size_t l = strlen(name);
    for (size_t i = 0; i + 18 <= l; i++) {
        u64 v;
        if (name[i] == '[' && title_at(name + i, &v) && v == title) return true;
    }
    return false;
}

void nxs_label(const char *name, char *out, size_t outsz)
{
    if (!outsz) return;
    size_t l = strlen(name), k = 0;
    if (l >= 4 && ends_with_ci(name, ".zip")) l -= 4;
    for (size_t i = 0; i < l && k + 1 < outsz;) {
        u64 v;
        if (name[i] == '[' && i + 18 <= l && title_at(name + i, &v)) { i += 18; continue; }
        char c = name[i++];
        if (c == ' ' && (k == 0 || out[k - 1] == ' ')) continue;
        out[k++] = c;
    }
    while (k > 0 && out[k - 1] == ' ') k--;
    /* If the buffer cut a character in half, drop that partial character. */
    size_t lead = k;
    while (lead > 0 && ((u8)out[lead - 1] & 0xC0) == 0x80 && k - lead < 3) lead--;
    if (lead > 0 && ((u8)out[lead - 1] & 0x80)) {
        u8 c = (u8)out[lead - 1];
        size_t need = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (need != k - lead + 1) k = lead - 1;
    }
    out[k] = '\0';
    if (!valid_utf8(out)) snprintf(out, outsz, "(unreadable name)");
}

bool nxs_raw_url(const NxsEntry *e, char *out, size_t outsz)
{
    static const char hx[] = "0123456789ABCDEF";
    size_t k = (size_t)snprintf(out, outsz, "%s", NXS_RAW_BASE);
    if (k >= outsz) return false;
    for (const u8 *p = (const u8 *)e->path; *p; p++) {
        bool keep = isalnum(*p) || *p == '-' || *p == '.' || *p == '_' || *p == '~' || *p == '/';
        if (keep) {
            if (k + 1 >= outsz) return false;
            out[k++] = (char)*p;
        } else {
            if (k + 3 >= outsz) return false;
            out[k++] = '%';
            out[k++] = hx[*p >> 4];
            out[k++] = hx[*p & 15];
        }
    }
    out[k] = '\0';
    return true;
}

bool nxs_check_file(const char *path, const NxsEntry *e, char *err, size_t errsz)
{
    FILE *f = fopen(path, "rb");
    if (!f) { seterr(err, errsz, "Couldn't open the downloaded file."); return false; }
    Sha1 s;
    sha1_init(&s);
    char hdr[48];
    int hl = snprintf(hdr, sizeof(hdr), "blob %llu", (unsigned long long)e->size);
    sha1_update(&s, hdr, (size_t)hl + 1);   /* includes the '\0' */
    u8 buf[16384];
    size_t got;
    u64 total = 0;
    while ((got = fread(buf, 1, sizeof(buf), f)) > 0) {
        sha1_update(&s, buf, got);
        total += got;
    }
    bool rerr = ferror(f);
    fclose(f);
    if (rerr) { seterr(err, errsz, "Couldn't read the downloaded file."); return false; }
    if (total != e->size) { seterr(err, errsz, "The download is a different size from what GitHub lists, so it was thrown away."); return false; }
    u8 d[20];
    char hex[41];
    sha1_final(&s, d);
    sha1_hex(d, hex);
    if (strcmp(hex, e->sha) != 0) { seterr(err, errsz, "The download doesn't match GitHub's checksum for it, so it was thrown away. The collection may have changed: refresh the list and try again."); return false; }
    return true;
}

/* ---------- unpacking plan ---------- */

static bool bad_component(const char *c, size_t l)
{
    if (l == 0 || l > 255) return true;
    if ((l == 1 && c[0] == '.') || (l == 2 && c[0] == '.' && c[1] == '.')) return true;
    for (size_t i = 0; i < l; i++) {
        u8 ch = (u8)c[i];
        if (ch < 0x20 || ch == 0x7F || strchr("\\:*?\"<>|", ch)) return true;
    }
    return c[l - 1] == ' ' || c[l - 1] == '.'; /* the SD card's file system can't keep these */
}

static bool junk_name(const char *base, bool at_root)
{
    static const char *const any[] = { ".DS_Store", "Thumbs.db", "desktop.ini" };
    static const char *const root[] = { ".dbi_save_info.ini", "edizon_save_metadata.json" };
    for (size_t i = 0; i < sizeof(any) / sizeof(*any); i++)
        if (strcmp(base, any[i]) == 0) return true;
    if (at_root)
        for (size_t i = 0; i < sizeof(root) / sizeof(*root); i++)
            if (strcmp(base, root[i]) == 0) return true;
    return false;
}

void nxs_plan_free(NxsPlan *p)
{
    if (p->rel)
        for (int i = 0; i < p->count; i++) free(p->rel[i]);
    free(p->rel);
    free(p->idx);
    free(p->dir);
    memset(p, 0, sizeof(*p));
}

static int ci_cmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = tolower((u8)*a), y = tolower((u8)*b);
        if (x != y || !x) return x - y;
    }
}

int nxs_plan(const Zip *z, NxsPlan *p, char *err, size_t errsz)
{
    return nxs_plan_for(z, p, false, err, errsz);
}

int nxs_plan_for(const Zip *z, NxsPlan *p, bool device, char *err, size_t errsz)
{
    memset(p, 0, sizeof(*p));
    int n = z->count;
    char **norm = calloc(n ? (size_t)n : 1, sizeof(char *));
    if (!norm) { seterr(err, errsz, "Out of memory."); return -1; }
    int rc = -1;
    bool any_user = false, any_other = false, any_console = false, any_device = false, other_kind = false;
    /* 1. Normalise and check every name. */
    for (int i = 0; i < n; i++) {
        const ZipEntry *e = &z->e[i];
        if (e->is_link) { seterr(err, errsz, "The zip contains a link, which a save can't hold."); goto out; }
        const char *s = e->name;
        while (*s == '/') s++;                     /* some tools store "/file" */
        if (!valid_utf8(s)) { seterr(err, errsz, "A name in the zip isn't valid text."); goto out; }
        size_t l = strlen(s);
        if (e->is_dir && l) l--;                    /* drop the trailing '/' */
        if (l == 0) continue;
        char *c = malloc(l + 1);
        if (!c) { seterr(err, errsz, "Out of memory."); goto out; }
        memcpy(c, s, l);
        c[l] = '\0';
        norm[i] = c;
        for (const char *q = c;;) {
            const char *sl = strchr(q, '/');
            size_t cl = sl ? (size_t)(sl - q) : strlen(q);
            if (bad_component(q, cl)) { seterr(err, errsz, "The zip has a file name that isn't safe to use (for example \"..\" or a drive letter)."); goto out; }
            if (!sl) break;
            q = sl + 1;
        }
        if (strncmp(c, "__MACOSX", 8) == 0 && (c[8] == '/' || !c[8])) { free(c); norm[i] = NULL; p->skipped++; continue; }
        const char *base = strrchr(c, '/');
        if (!e->is_dir && junk_name(base ? base + 1 : c, base == NULL)) { free(c); norm[i] = NULL; p->skipped++; continue; }
        size_t tl = strcspn(c, "/");
        bool is_user = tl == 8 && strncmp(c, "__user__", 8) == 0;
        bool is_device = tl == 10 && strncmp(c, "__device__", 10) == 0;
        if (device ? is_device : is_user) { if (device) any_device = true; else any_user = true; }
        else if (is_device || is_user) { free(c); norm[i] = NULL; p->skipped++; other_kind = true; continue; }
        else if ((tl == 8 && strncmp(c, "__bcat__", 8) == 0) || (tl == 9 && strncmp(c, "__cache__", 9) == 0) ||
                 (tl == 13 && strncmp(c, "__temporary__", 13) == 0)) {
            /* Event downloads, caches and the other kind of save never go in. */
            free(c); norm[i] = NULL; p->skipped++; any_console = true; continue;
        } else
            any_other = true;
    }
    if (!any_user && !any_device && !any_other && (any_console || other_kind)) {
        if (!other_kind)
            seterr(err, errsz, "This zip only has event (BCAT) data or other console data in it, not a save.");
        else if (device)
            seterr(err, errsz, "This zip has a player save in it, not a console-wide save. Pick the game's player save instead.");
        else
            seterr(err, errsz, "This zip has a console-wide save in it, not a player save. "
                               "If the game has a save marked \"Console (every user)\", put it in there.");
        goto out;
    }
    /* With a "__user__" (or "__device__") folder, as DBI and NX_Saves zips have, only that folder is the save. */
    bool sub = device ? any_device : any_user;
    const char *subdir = device ? "__device__" : "__user__";
    size_t subl = strlen(subdir);
    p->used_user_dir = sub;
    p->idx = calloc((size_t)n, sizeof(int));
    p->rel = calloc((size_t)n, sizeof(char *));
    p->dir = calloc((size_t)n, sizeof(bool));
    if (!p->idx || !p->rel || !p->dir) { seterr(err, errsz, "Out of memory."); goto out; }
    for (int i = 0; i < n; i++) {
        if (!norm[i]) continue;
        const char *r = norm[i];
        if (sub) {
            if (strncmp(r, subdir, subl) != 0 || (r[subl] != '/' && r[subl])) continue;
            if (!r[subl]) continue;
            r += subl + 1;
        }
        size_t rl = strlen(r);
        if (rl + 1 > 900) { seterr(err, errsz, "A path in the zip is too long."); goto out; }
        char *d = strdup(r);
        if (!d) { seterr(err, errsz, "Out of memory."); goto out; }
        p->idx[p->count] = i;
        p->rel[p->count] = d;
        p->dir[p->count] = z->e[i].is_dir;
        p->count++;
        if (!z->e[i].is_dir) {
            p->files++;
            p->total += z->e[i].usize;
            if (z->e[i].usize > NXS_TOTAL_MAX || p->total > NXS_TOTAL_MAX) { seterr(err, errsz, "The save in the zip is too big (over 2 GB unpacked)."); goto out; }
        }
    }
    if (p->files == 0) { seterr(err, errsz, "The zip has no files to put into the save."); goto out; }
    if (p->files > NXS_FILES_MAX) { seterr(err, errsz, "The zip has too many files."); goto out; }
    /* 2. No two entries may land on the same path (also ignoring case, for the SD card),
     *    and no file may sit where a folder is needed. */
    for (int a = 0; a < p->count; a++) {
        size_t la = strlen(p->rel[a]);
        for (int b = a + 1; b < p->count; b++) {
            if (ci_cmp(p->rel[a], p->rel[b]) == 0) {
                if (p->dir[a] && p->dir[b]) continue;
                seterr(err, errsz, "The zip lists the same file twice."); goto out;
            }
            size_t lb = strlen(p->rel[b]);
            for (int pass = 0; pass < 2; pass++) {
                int f = pass ? b : a, o = pass ? a : b;
                size_t lf = pass ? lb : la;
                if (!p->dir[f] && strlen(p->rel[o]) > lf && p->rel[o][lf] == '/') {
                    char tmp = p->rel[o][lf];
                    p->rel[o][lf] = '\0';
                    bool clash = ci_cmp(p->rel[o], p->rel[f]) == 0;
                    p->rel[o][lf] = tmp;
                    if (clash) { seterr(err, errsz, "The zip has a file with the same name as a folder."); goto out; }
                }
            }
        }
    }
    rc = 0;
out:
    for (int i = 0; i < n; i++) free(norm[i]);
    free(norm);
    if (rc != 0) nxs_plan_free(p);
    return rc;
}

int nxs_unpack(Zip *z, const NxsPlan *p, const char *dir, char *err, size_t errsz)
{
    char path[PATH_LEN];
    for (int i = 0; i < p->count; i++) {
        if (!path_join(path, sizeof(path), dir, p->rel[i])) { seterr(err, errsz, "A path is too long."); return -1; }
        if (p->dir[i]) {
            if (fs_mkdirs(path) != 0) { seterr(err, errsz, fs_error()); return -1; }
            continue;
        }
        char parent[PATH_LEN];
        snprintf(parent, sizeof(parent), "%s", path);
        char *sl = strrchr(parent, '/');
        if (sl && sl > parent + strlen(dir)) {
            *sl = '\0';
            if (fs_mkdirs(parent) != 0) { seterr(err, errsz, fs_error()); return -1; }
        }
        int r = zip_extract(z, p->idx[i], path);
        if (r != ZIP_OK) {
            if (err && errsz) snprintf(err, errsz, "%s (%s)", zip_err(r), p->rel[i]);
            return -1;
        }
    }
    return 0;
}

/* Length of the part name of rel: up to the first '/', or 0 for a loose file at the top. */
static size_t part_len(const char *rel, bool dir)
{
    const char *sl = strchr(rel, '/');
    if (sl) return (size_t)(sl - rel);
    return dir ? strlen(rel) : 0;
}

int nxs_parts(const Zip *z, const NxsPlan *p, NxsPart *out, int max)
{
    int n = 0;
    NxsPart tmp[NXS_PARTS_MAX + 1];
    for (int i = 0; i < p->count; i++) {
        size_t l = part_len(p->rel[i], p->dir[i]);
        if (l >= sizeof(tmp[0].name)) l = sizeof(tmp[0].name) - 1;
        int k = 0;
        for (; k < n && k < NXS_PARTS_MAX + 1; k++)
            if (strlen(tmp[k].name) == l && !strncmp(tmp[k].name, p->rel[i], l)) break;
        if (k == n) {
            if (n > NXS_PARTS_MAX) continue;   /* only counting from here on */
            memset(&tmp[n], 0, sizeof(tmp[n]));
            memcpy(tmp[n].name, p->rel[i], l);
            tmp[n].name[l] = '\0';
            n++;
        }
        if (!p->dir[i]) { tmp[k].files++; tmp[k].bytes += z->e[p->idx[i]].usize; }
    }
    for (int k = 0; k < n && k < max; k++) out[k] = tmp[k];
    return n;
}

int nxs_plan_keep(const Zip *z, NxsPlan *p, const char *part)
{
    size_t pl = strlen(part);
    int w = 0;
    p->files = 0;
    p->total = 0;
    for (int i = 0; i < p->count; i++) {
        size_t l = part_len(p->rel[i], p->dir[i]);
        if (l == pl && !strncmp(p->rel[i], part, pl)) {
            p->idx[w] = p->idx[i];
            p->rel[w] = p->rel[i];
            p->dir[w] = p->dir[i];
            if (!p->dir[w]) { p->files++; p->total += z->e[p->idx[w]].usize; }
            w++;
        } else {
            free(p->rel[i]);
        }
    }
    for (int i = w; i < p->count; i++) p->rel[i] = NULL;
    p->count = w;
    return p->files > 0 ? 0 : -1;
}
