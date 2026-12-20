// See transfer.h.
#include "transfer.h"
#include "fsutil.h"
#include "plat.h"
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

const char *const XF_FOLDER_NAMES[XF_COUNT] = { "From Switch", "To Switch" };
static const char *const DIRS[XF_COUNT] = { "to-pc", "from-pc" };
static const char PART[] = ".part";

void xf_copy_name(char *dst, const char *src)
{
    size_t n = strnlen(src, XF_NAME - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

bool xf_dir(int which, char *out, size_t outsz)
{
    char base[PATH_LEN];
    if (which < 0 || which >= XF_COUNT) return false;
    if (!path_join(base, sizeof(base), plat_app_dir(), "transfer") || !path_join(out, outsz, base, DIRS[which])) return false;
    return fs_mkdirs(out) == 0;
}

bool xf_name_ok(const char *name)
{
    if (!name) return false;
    size_t n = strlen(name);
    if (n < 5 || n >= XF_NAME || name[0] == '.' || name[0] == ' ' || name[n - 1] == ' ') return false;
    if (strcasecmp(name + n - 4, ".zip") != 0) return false;
    const unsigned char *s = (const unsigned char *)name;
    for (size_t i = 0; i < n;) {
        unsigned char c = s[i];
        if (c < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c)) return false;
        if (c < 0x80) { i++; continue; }
        size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!len || c == 0xC0 || c == 0xC1 || i + len > n) return false;
        for (size_t k = 1; k < len; k++) if ((s[i + k] & 0xC0) != 0x80) return false;
        i += len;
    }
    return true;
}

bool xf_path(int which, const char *name, char *out, size_t outsz)
{
    char dir[PATH_LEN];
    return xf_name_ok(name) && xf_dir(which, dir, sizeof(dir)) && path_join(out, outsz, dir, name);
}

static int cmp_new(const void *a, const void *b)
{
    const XfFile *x = a, *y = b;
    if (x->mtime != y->mtime) return x->mtime > y->mtime ? -1 : 1;
    return strcmp(x->name, y->name);
}

int xf_list(int which, XfFile *out, int max)
{
    char dir[PATH_LEN], p[PATH_LEN];
    if (!xf_dir(which, dir, sizeof(dir))) return 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *de;
    while (n < max && (de = readdir(d))) {
        struct stat st;
        if (!xf_name_ok(de->d_name) || !path_join(p, sizeof(p), dir, de->d_name) || stat(p, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        xf_copy_name(out[n].name, de->d_name);
        out[n].size = (u64)st.st_size;
        out[n].mtime = st.st_mtime;
        n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(*out), cmp_new);
    return n;
}

int xf_delete(int which, const char *name)
{
    char p[PATH_LEN];
    struct stat st;
    if (!xf_path(which, name, p, sizeof(p)) || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    return remove(p) == 0 ? 0 : -1;
}

u64 xf_free_space(u64 *total)
{
    char dir[PATH_LEN];
    struct statvfs v;
    if (total) *total = 0;
    if (!xf_dir(XF_IN, dir, sizeof(dir)) || statvfs(dir, &v) != 0) return 0;
    if (total) *total = (u64)v.f_blocks * v.f_frsize;
    return (u64)v.f_bavail * v.f_frsize;
}

bool xf_recv_begin(XfRecv *r, const char *name, u64 size, char *why, size_t whysz)
{
    memset(r, 0, sizeof(*r));
    char dir[PATH_LEN];
    if (!xf_name_ok(name)) { snprintf(why, whysz, "Only .zip files with plain names can go in To Switch."); return false; }
    if (size > XF_MAX_BYTES) { snprintf(why, whysz, "The file is too big (2 GB at most)."); return false; }
    u64 fr = xf_free_space(NULL);
    if (fr && size + (16u << 20) > fr) { snprintf(why, whysz, "There isn't enough free space on the SD card."); return false; }
    if (!xf_dir(XF_IN, dir, sizeof(dir))) { snprintf(why, whysz, "Can't make the To Switch folder."); return false; }
    unsigned rnd = 0;
    plat_random(&rnd, sizeof(rnd));
    int k = snprintf(r->part, sizeof(r->part), "%s/.%08x%s", dir, rnd, PART);
    if (k < 0 || (size_t)k >= sizeof(r->part)) { snprintf(why, whysz, "The path is too long."); return false; }
    r->f = fopen(r->part, "wb");
    if (!r->f) { snprintf(why, whysz, "Can't write to the SD card."); return false; }
    snprintf(r->name, sizeof(r->name), "%s", name);
    r->size = size;
    return true;
}

bool xf_recv_write(XfRecv *r, const void *buf, size_t n)
{
    if (!r->f || r->got + n > r->size) return false;
    if (n && fwrite(buf, 1, n, r->f) != n) return false;
    r->got += n;
    return true;
}

void xf_recv_abort(XfRecv *r)
{
    if (r->f) fclose(r->f);
    if (r->part[0]) remove(r->part);
    memset(r, 0, sizeof(*r));
}

bool xf_recv_end(XfRecv *r, char *final_name, size_t fnsz)
{
    if (fnsz) final_name[0] = '\0';
    if (!r->f) return false;
    bool ok = r->got == r->size;
    ok = fclose(r->f) == 0 && ok;
    r->f = NULL;
    if (!ok) { xf_recv_abort(r); return false; }
    char dir[PATH_LEN], dst[PATH_LEN], nm[XF_NAME + 8];
    if (!xf_dir(XF_IN, dir, sizeof(dir))) { xf_recv_abort(r); return false; }
    size_t base = strlen(r->name) - 4;   /* before ".zip" */
    for (int i = 1; i < 100; i++) {
        if (i == 1) snprintf(nm, sizeof(nm), "%s", r->name);
        else snprintf(nm, sizeof(nm), "%.*s (%d)%s", (int)base, r->name, i, r->name + base);
        struct stat st;
        if (!xf_name_ok(nm) || !path_join(dst, sizeof(dst), dir, nm)) break;
        if (stat(dst, &st) == 0) continue;
        if (rename(r->part, dst) != 0) break;
        snprintf(final_name, fnsz, "%s", nm);
        memset(r, 0, sizeof(*r));
        return true;
    }
    xf_recv_abort(r);
    return false;
}

void xf_clean_parts(void)
{
    char dir[PATH_LEN], p[PATH_LEN];
    if (!xf_dir(XF_IN, dir, sizeof(dir))) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        size_t n = strlen(de->d_name);
        if (de->d_name[0] == '.' && n == 1 + 8 + sizeof(PART) - 1 && !strcmp(de->d_name + n - 5, PART) &&
            path_join(p, sizeof(p), dir, de->d_name))
            remove(p);
    }
    closedir(d);
}
