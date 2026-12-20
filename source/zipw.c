// Writes .zip files for the Share button. Format: PKWARE APPNOTE.TXT (local headers, central
// directory, end record), deflate only. Read back with unzip.c before it is kept.
#include "zipw.h"
#include "unzip.h"
#include "fsutil.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

long long zipw_test_fail_after = -1;

#define ZW_MAX_DEPTH 24
#define ZW_LIMIT 0xFFFF0000ull   /* stays clear of zip64's 0xFFFFFFFF markers */

typedef struct {
    char *name;       /* path inside the zip, '/' separated, dirs end in '/' */
    bool dir;
    u64 size;         /* size when listed (files may still change) */
    u32 crc, csize, usize, off;
    u16 dtime, ddate;
} ZwEnt;

typedef struct {
    ZwEnt *e;
    int n, cap;
    u64 total;
    FILE *f;
    u64 written;
    ZipwProgress cb;
    void *ud;
    u64 done;
    ZipwResult *r;
    bool failed;
} Zw;

static void fail(Zw *z, const char *fmt, const char *a)
{
    if (z->failed) return;
    z->failed = true;
    char arg[201];   /* a long path is cut so the rest of the message still fits */
    size_t al = a ? strnlen(a, sizeof(arg) - 1) : 0;
    if (al) memcpy(arg, a, al);
    arg[al] = '\0';
    snprintf(z->r->error, sizeof(z->r->error), fmt, arg);
}

static bool add(Zw *z, const char *name, bool dir, u64 size, time_t mtime)
{
    if (z->n >= ZIP_MAX_ENTRIES) { fail(z, "The save has too many files to zip (more than %s).", "8192"); return false; }
    if (strlen(name) >= ZIP_NAME_MAX) { fail(z, "A file name in the save is too long to zip: %s", name); return false; }
    if (z->n == z->cap) {
        int nc = z->cap ? z->cap * 2 : 64;
        ZwEnt *ne = realloc(z->e, (size_t)nc * sizeof(*ne));
        if (!ne) { fail(z, "Out of memory%s.", NULL); return false; }
        z->e = ne;
        z->cap = nc;
    }
    ZwEnt *e = &z->e[z->n];
    memset(e, 0, sizeof(*e));
    e->name = strdup(name);
    if (!e->name) { fail(z, "Out of memory%s.", NULL); return false; }
    e->dir = dir;
    e->size = size;
    struct tm tmv, *tm = localtime_r(&mtime, &tmv);
    if (tm && tm->tm_year >= 80 && tm->tm_year < 207) {
        e->dtime = (u16)(tm->tm_hour << 11 | tm->tm_min << 5 | tm->tm_sec / 2);
        e->ddate = (u16)((tm->tm_year - 80) << 9 | (tm->tm_mon + 1) << 5 | tm->tm_mday);
    } else {
        e->ddate = (u16)(1 << 5 | 1);   /* 1980-01-01 */
    }
    z->n++;
    return true;
}

static int cmp_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Lists dir (full path) as rel (path inside the zip, "" at the top). */
static void walk(Zw *z, const char *dir, const char *rel, int depth)
{
    if (z->failed) return;
    if (depth > ZW_MAX_DEPTH) { fail(z, "The save's folders are nested too deep to zip%s.", NULL); return; }
    DIR *d = opendir(dir);
    if (!d) { fail(z, "Can't read the save folder %s.", dir); return; }
    char **names = NULL;
    int nn = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (nn == cap) {
            int nc = cap ? cap * 2 : 32;
            char **x = realloc(names, (size_t)nc * sizeof(*x));
            if (!x) { fail(z, "Out of memory%s.", NULL); break; }
            names = x;
            cap = nc;
        }
        if (!(names[nn] = strdup(de->d_name))) { fail(z, "Out of memory%s.", NULL); break; }
        nn++;
    }
    closedir(d);
    if (nn > 1) qsort(names, (size_t)nn, sizeof(*names), cmp_name);   /* same order every time */
    for (int i = 0; i < nn && !z->failed; i++) {
        char full[PATH_LEN], in_zip[ZIP_NAME_MAX + 2];
        struct stat st;
        if (!path_join(full, sizeof(full), dir, names[i])) { fail(z, "A path in the save is too long: %s", names[i]); break; }
        int k = snprintf(in_zip, sizeof(in_zip), "%s%s", rel, names[i]);
        if (k < 0 || (size_t)k >= ZIP_NAME_MAX) { fail(z, "A file name in the save is too long to zip: %s", names[i]); break; }
        if (lstat(full, &st) != 0) { fail(z, "Can't read %s.", full); break; }
        if (S_ISDIR(st.st_mode)) {
            char sub[ZIP_NAME_MAX + 2];
            size_t kl = strlen(in_zip);
            memcpy(sub, in_zip, kl);   /* kl < ZIP_NAME_MAX, checked above */
            sub[kl] = '/';
            sub[kl + 1] = '\0';
            if (!add(z, sub, true, 0, st.st_mtime)) break;
            walk(z, full, sub, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            if ((u64)st.st_size >= ZW_LIMIT) { fail(z, "%s is 4 GB or bigger, which a zip file can't hold.", names[i]); break; }
            z->total += (u64)st.st_size;
            if (z->total >= ZW_LIMIT) { fail(z, "%s", "The save is 4 GB or bigger, which a zip file can't hold."); break; }
            if (!add(z, in_zip, false, (u64)st.st_size, st.st_mtime)) break;
        }
        /* links and anything else are left out */
    }
    for (int i = 0; i < nn; i++) free(names[i]);
    free(names);
}

static void put16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static bool utf8_flag(const char *s)
{
    for (; *s; s++) if ((unsigned char)*s >= 0x80) return true;
    return false;
}

static bool out(Zw *z, const void *p, size_t n)
{
    if (z->failed) return false;
    if (zipw_test_fail_after >= 0 && z->written + n > (u64)zipw_test_fail_after) {
        fail(z, "Writing to the SD card failed: test failure (the card is full)%s.", NULL);
        return false;
    }
    if (n && fwrite(p, 1, n, z->f) != n) { fail(z, "Writing to the SD card failed (it may be full)%s.", NULL); return false; }
    z->written += n;
    if (z->written >= ZW_LIMIT) { fail(z, "The zip file would be 4 GB or bigger%s.", NULL); return false; }
    return true;
}

static void local_header(u8 *h, const ZwEnt *e, u16 method)
{
    memset(h, 0, 30);
    put32(h, 0x04034b50);
    put16(h + 4, 20);
    put16(h + 6, utf8_flag(e->name) ? 0x0800 : 0);
    put16(h + 8, method);
    put16(h + 10, e->dtime);
    put16(h + 12, e->ddate);
    put32(h + 14, e->crc);
    put32(h + 18, e->csize);
    put32(h + 22, e->usize);
    put16(h + 26, (u32)strlen(e->name));
}

static bool write_file(Zw *z, ZwEnt *e, const char *root)
{
    char full[PATH_LEN];
    if (!path_join(full, sizeof(full), root, e->name)) { fail(z, "A path in the save is too long: %s", e->name); return false; }
    e->off = (u32)z->written;
    u8 h[30];
    local_header(h, e, e->dir ? 0 : 8);
    size_t nl = strlen(e->name);
    if (!out(z, h, 30) || !out(z, e->name, nl)) return false;
    if (e->dir) return true;

    FILE *in = fopen(full, "rb");
    if (!in) { fail(z, "Can't open %s in the save.", e->name); return false; }
    enum { CH = 64 * 1024 };
    u8 *ib = malloc(CH), *ob = malloc(CH);
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    bool ok = ib && ob && deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK;
    bool zinit = ok;
    if (!ok) fail(z, "Out of memory%s.", NULL);
    uLong crc = crc32(0L, Z_NULL, 0);
    u64 usize = 0, start = z->written;
    int flush = Z_NO_FLUSH;
    while (ok && flush != Z_FINISH) {
        size_t got = fread(ib, 1, CH, in);
        if (ferror(in)) { fail(z, "Can't read %s in the save.", e->name); ok = false; break; }
        flush = got < CH ? Z_FINISH : Z_NO_FLUSH;
        usize += got;
        if (usize >= ZW_LIMIT) { fail(z, "%s is 4 GB or bigger, which a zip file can't hold.", e->name); ok = false; break; }
        crc = crc32(crc, ib, (uInt)got);
        zs.next_in = ib;
        zs.avail_in = (uInt)got;
        do {
            zs.next_out = ob;
            zs.avail_out = CH;
            int zr = deflate(&zs, flush);
            if (zr == Z_STREAM_ERROR) { fail(z, "Packing %s failed.", e->name); ok = false; break; }
            if (!out(z, ob, CH - zs.avail_out)) { ok = false; break; }
        } while (zs.avail_out == 0);
        z->done += got;
        if (ok && z->cb && !z->cb(z->ud, z->done, z->total)) {
            z->r->cancelled = true;
            fail(z, "Cancelled%s.", NULL);
            ok = false;
        }
    }
    if (zinit) deflateEnd(&zs);
    free(ib);
    free(ob);
    fclose(in);
    if (!ok) return false;
    e->crc = (u32)crc;
    e->usize = (u32)usize;
    e->csize = (u32)(z->written - start);
    /* Put the real CRC and sizes into the local header, then carry on at the end. */
    local_header(h, e, 8);
    if (fseeko(z->f, (off_t)e->off, SEEK_SET) != 0 || fwrite(h, 1, 30, z->f) != 30 ||
        fseeko(z->f, (off_t)z->written, SEEK_SET) != 0) {
        fail(z, "Writing to the SD card failed%s.", NULL);
        return false;
    }
    return true;
}

static bool write_central(Zw *z)
{
    u64 cd_start = z->written;
    for (int i = 0; i < z->n && !z->failed; i++) {
        const ZwEnt *e = &z->e[i];
        u8 c[46];
        memset(c, 0, sizeof(c));
        put32(c, 0x02014b50);
        put16(c + 4, 3 << 8 | 20);   /* made by Unix, so the mode bits below are read as such */
        put16(c + 6, 20);
        put16(c + 8, utf8_flag(e->name) ? 0x0800 : 0);
        put16(c + 10, e->dir ? 0 : 8);
        put16(c + 12, e->dtime);
        put16(c + 14, e->ddate);
        put32(c + 16, e->crc);
        put32(c + 20, e->csize);
        put32(c + 24, e->usize);
        put16(c + 28, (u32)strlen(e->name));
        put32(c + 38, e->dir ? (040755u << 16 | 0x10) : (0100644u << 16));
        put32(c + 42, e->off);
        if (!out(z, c, 46) || !out(z, e->name, strlen(e->name))) return false;
    }
    u8 end[22];
    memset(end, 0, sizeof(end));
    put32(end, 0x06054b50);
    put16(end + 8, (u32)z->n);
    put16(end + 10, (u32)z->n);
    put32(end + 12, (u32)(z->written - cd_start));
    put32(end + 16, (u32)cd_start);
    return out(z, end, 22);
}

/* Reads the finished file back and checks it holds exactly what was written. */
static bool verify(Zw *z, const char *path)
{
    Zip zip;
    int rc = zip_open(&zip, path);
    if (rc != ZIP_OK) { fail(z, "The finished zip didn't read back: %s.", zip_err(rc)); return false; }
    bool ok = zip.count == z->n;
    for (int i = 0; ok && i < z->n; i++) {
        const ZwEnt *e = &z->e[i];
        const ZipEntry *ze = &zip.e[i];
        if (strcmp(ze->name, e->name) != 0 || ze->is_dir != e->dir || ze->is_link || ze->usize != e->usize ||
            ze->crc != e->crc) ok = false;
        else if (!e->dir && (rc = zip_check(&zip, i)) != ZIP_OK) ok = false;
    }
    zip_close(&zip);
    if (!ok) fail(z, "The finished zip didn't match the save when read back%s, so it wasn't kept.", NULL);
    return ok;
}

int zipw_dir(const char *src_root, const char *zip_path, ZipwProgress cb, void *ud, ZipwResult *r)
{
    memset(r, 0, sizeof(*r));
    Zw z;
    memset(&z, 0, sizeof(z));
    z.r = r;
    z.cb = cb;
    z.ud = ud;
    char part[PATH_LEN];
    struct stat st;
    int ret = -1;
    if (snprintf(part, sizeof(part), "%s.part", zip_path) >= (int)sizeof(part)) { fail(&z, "The zip path is too long%s.", NULL); goto done; }
    if (lstat(zip_path, &st) == 0) { fail(&z, "%s already exists.", zip_path); goto done; }
    walk(&z, src_root, "", 0);
    if (z.failed) goto done;
    if (z.n == 0) { fail(&z, "The save is empty, so there is nothing to zip%s.", NULL); goto done; }
    remove(part);   /* a leftover from a run that was cut off */
    z.f = fopen(part, "wb");
    if (!z.f) { fail(&z, "Can't write %s.", part); goto done; }
    for (int i = 0; i < z.n && !z.failed; i++)
        write_file(&z, &z.e[i], src_root);
    if (!z.failed) write_central(&z);
    if (fclose(z.f) != 0) fail(&z, "Writing to the SD card failed (it may be full)%s.", NULL);
    z.f = NULL;
    if (!z.failed && verify(&z, part)) {
        if (rename(part, zip_path) != 0) fail(&z, "Can't give the zip its name %s.", zip_path);
        else ret = 0;
    }
    if (ret != 0) remove(part);
done:
    if (ret == 0) {
        for (int i = 0; i < z.n; i++) {
            if (z.e[i].dir) r->dirs++;
            else { r->files++; r->bytes_in += z.e[i].usize; }
        }
        r->zip_size = z.written;
    }
    for (int i = 0; i < z.n; i++) free(z.e[i].name);
    free(z.e);
    return ret;
}

void zipw_safe_name(const char *in, char *out, size_t outsz)
{
    if (!out || outsz == 0) return;
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && k + 1 < outsz; p++) {
        unsigned char c = *p;
        bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == ' ' || c == '-' || c == '_' || c == '.' || c == '(' || c == ')';
        if (!keep) {
            if (c >= 0x80 && (c & 0xC0) == 0x80) continue;   /* rest of a UTF-8 letter: one '_' is enough */
            c = '_';
        }
        if (c == '_' && k && out[k - 1] == '_') continue;
        if (k == 0 && (c == '.' || c == ' ')) continue;
        out[k++] = (char)c;
    }
    while (k && (out[k - 1] == ' ' || out[k - 1] == '.')) k--;
    if (k == 0 && outsz > 4) { memcpy(out, "save", 4); k = 4; }
    out[k] = '\0';
}
