// Moves the data folder from its pre-Savequill name to the new one. See appdir.h.
#include "appdir.h"
#include "fsutil.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define MOVE_BUF   (256 * 1024)
#define SPACE_KEEP (8ull * 1024 * 1024)   /* leave this much free on the SD card */
#define MAX_CONFLICT_ROOTS 20

/* Tests only: the copy after this many succeed fails, as if the SD card were full. -1: off. */
int appdir_test_fail_after = -1;
/* Tests only: spoils every copy in the staging folder (a bad SD card), and runs between the copying and the deleting. */
bool appdir_test_spoil;
void (*appdir_test_between)(void);

typedef struct { char **v; int n, cap; } List;

static bool list_add(List *l, const char *s)
{
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        char **v = realloc(l->v, (size_t)cap * sizeof(*v));
        if (!v) return false;
        l->v = v;
        l->cap = cap;
    }
    char *d = strdup(s);
    if (!d) return false;
    l->v[l->n++] = d;
    return true;
}

static void list_free(List *l)
{
    for (int i = 0; i < l->n; i++) free(l->v[i]);
    free(l->v);
    memset(l, 0, sizeof(*l));
}

typedef struct {
    const char *old_dir, *new_dir;
    char staging[PATH_LEN];
    List made_files, made_dirs;   /* made by this call, removed again if it fails */
    List src, copy;               /* src[i] is byte for byte the same as copy[i] */
    unsigned char *b1, *b2;
    unsigned long long need;
    unsigned long tmp_n;
    int conflicts, skipped;
    bool old_app;
    bool failed;
    char err[400];
} Ctx;

static int failf(Ctx *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int failf(Ctx *c, const char *fmt, ...)
{
    if (!c->failed) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(c->err, sizeof(c->err), fmt, ap);
        va_end(ap);
        c->failed = true;
    }
    return -1;
}

enum { K_ERR = -1, K_NONE, K_FILE, K_DIR, K_OTHER };

/* What is at path. A link is K_OTHER (never followed); a path through a file is K_OTHER too. */
static int kind(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0) {
        if (errno == ENOENT) return K_NONE;
        if (errno == ENOTDIR) return K_OTHER;
        return K_ERR;
    }
    if (S_ISREG(st.st_mode)) return K_FILE;
    if (S_ISDIR(st.st_mode)) return K_DIR;
    return K_OTHER;
}

static bool is_dot(const char *n) { return !strcmp(n, ".") || !strcmp(n, ".."); }

static bool ends_nro(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && strcasecmp(n + l - 4, ".nro") == 0;
}

bool appdir_inside(const char *path, const char *dir)
{
    size_t l = strlen(dir);
    return strncmp(path, dir, l) == 0 && (path[l] == '\0' || path[l] == '/');
}

static bool join(Ctx *c, char *out, const char *a, const char *b)
{
    if (path_join(out, PATH_LEN, a, b)) return true;
    failf(c, "The path %s/%s is too long.", a, b);
    return false;
}

/* 1 if the two files have the same bytes, 0 if not, -1 if one can't be read. */
static int same_file(Ctx *c, const char *a, const char *b)
{
    struct stat sa, sb;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0) return failf(c, "Can't read %s or %s (errno %d).", a, b, errno);
    if (!S_ISREG(sa.st_mode) || !S_ISREG(sb.st_mode)) return 0;
    if (sa.st_size != sb.st_size) return 0;
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int ret = 1;
    if (!fa || !fb) ret = failf(c, "Can't open %s or %s (errno %d).", a, b, errno);
    while (ret == 1) {
        size_t na = fread(c->b1, 1, MOVE_BUF, fa), nb = fread(c->b2, 1, MOVE_BUF, fb);
        if (ferror(fa) || ferror(fb)) { ret = failf(c, "Read error in %s or %s.", a, b); break; }
        if (na != nb || memcmp(c->b1, c->b2, na) != 0) { ret = 0; break; }
        if (na == 0) break;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return ret;
}

/* Makes folder path (and its missing parents inside the new folder), remembering each one made. */
static int mkdir_rec(Ctx *c, const char *path)
{
    int k = kind(path);
    if (k == K_DIR) return 0;
    if (k != K_NONE) return failf(c, "%s is in the way of a folder.", path);
    if (strcmp(path, c->new_dir) != 0) {
        char parent[PATH_LEN];
        snprintf(parent, sizeof(parent), "%s", path);
        char *slash = strrchr(parent, '/');
        if (!slash || !appdir_inside(parent, c->new_dir)) return failf(c, "Bad folder %s.", path);
        *slash = '\0';
        if (mkdir_rec(c, parent) != 0) return -1;
    }
    if (mkdir(path, 0777) != 0) return failf(c, "Can't create the folder %s (errno %d).", path, errno);
    if (!list_add(&c->made_dirs, path)) return failf(c, "Out of memory.");
    return 0;
}

static int mkdir_parent(Ctx *c, const char *file)
{
    char parent[PATH_LEN];
    snprintf(parent, sizeof(parent), "%s", file);
    char *slash = strrchr(parent, '/');
    if (!slash) return failf(c, "Bad path %s.", file);
    *slash = '\0';
    return mkdir_rec(c, parent);
}

/* Copies src into the staging folder, checks it, and only then moves it to dst (which must not exist). */
static int copy_checked(Ctx *c, const char *src, const char *dst)
{
    char tmp[PATH_LEN];
    char num[24];
    snprintf(num, sizeof(num), "%lu", c->tmp_n++);
    if (!join(c, tmp, c->staging, num)) return -1;
    if (appdir_test_fail_after == 0) return failf(c, "Write error while copying %s (test). The SD card may be full.", src);
    if (appdir_test_fail_after > 0) appdir_test_fail_after--;
    FILE *in = fopen(src, "rb");
    if (!in) return failf(c, "Can't open %s (errno %d).", src, errno);
    FILE *out = fopen(tmp, "wb");
    if (!out) { fclose(in); return failf(c, "Can't write in %s (errno %d).", c->staging, errno); }
    int ret = 0;
    for (;;) {
        size_t n = fread(c->b1, 1, MOVE_BUF, in);
        if (n == 0) { if (ferror(in)) ret = failf(c, "Read error in %s.", src); break; }
        if (fwrite(c->b1, 1, n, out) != n) { ret = failf(c, "Write error while copying %s (errno %d). The SD card may be full.", src, errno); break; }
    }
    fclose(in);
    if (fclose(out) != 0 && ret == 0) ret = failf(c, "Write error while copying %s (errno %d). The SD card may be full.", src, errno);
    if (ret == 0 && appdir_test_spoil) {
        FILE *sp = fopen(tmp, "ab");
        if (sp) { fputc('!', sp); fclose(sp); }
    }
    if (ret == 0 && same_file(c, src, tmp) != 1) ret = failf(c, "The copy of %s didn't match the original.", src);
    if (ret == 0 && kind(dst) != K_NONE) ret = failf(c, "%s appeared while copying.", dst);
    if (ret == 0 && rename(tmp, dst) != 0) ret = failf(c, "Can't move the copy to %s (errno %d).", dst, errno);
    if (ret != 0) { remove(tmp); return -1; }
    if (!list_add(&c->made_files, dst)) return failf(c, "Out of memory.");
    if (same_file(c, src, dst) != 1) return failf(c, "The copy at %s didn't match the original.", dst);
    return 0;
}

static int add_pair(Ctx *c, const char *src, const char *copy)
{
    if (!list_add(&c->src, src) || !list_add(&c->copy, copy)) return failf(c, "Out of memory.");
    return 0;
}

/* Puts one file of the old folder (src, at rel inside it) into the new folder. */
static int place_file(Ctx *c, const char *src, const char *rel)
{
    char dst[PATH_LEN];
    if (!join(c, dst, c->new_dir, rel)) return -1;
    int k = kind(dst);
    if (k == K_ERR) return failf(c, "Can't check %s (errno %d).", dst, errno);
    if (k == K_NONE) {
        if (mkdir_parent(c, dst) != 0 || copy_checked(c, src, dst) != 0) return -1;
        return add_pair(c, src, dst);
    }
    if (k == K_FILE) {
        int s = same_file(c, src, dst);
        if (s < 0) return -1;
        if (s == 1) return add_pair(c, src, dst);   /* already there, e.g. from a move that was stopped */
    }
    /* Both folders have this file and they differ: keep both. */
    for (int i = 1; i <= MAX_CONFLICT_ROOTS; i++) {
        char root[PATH_LEN], cdst[PATH_LEN];
        if (i == 1) snprintf(root, sizeof(root), "%s/" APPDIR_CONFLICT, c->new_dir);
        else snprintf(root, sizeof(root), "%s/" APPDIR_CONFLICT "-%d", c->new_dir, i);
        if (!join(c, cdst, root, rel)) return -1;
        int ck = kind(cdst);
        if (ck == K_ERR) return failf(c, "Can't check %s (errno %d).", cdst, errno);
        if (ck == K_FILE) {
            int s = same_file(c, src, cdst);
            if (s < 0) return -1;
            if (s == 1) { c->conflicts++; return add_pair(c, src, cdst); }
            continue;
        }
        if (ck != K_NONE) continue;
        if (mkdir_parent(c, cdst) != 0) return -1;
        if (copy_checked(c, src, cdst) != 0) return -1;
        c->conflicts++;
        return add_pair(c, src, cdst);
    }
    return failf(c, "%s differs from too many copies in the new folder.", src);
}

/* Lists a folder's entries before anything in it changes. */
static int read_names(Ctx *c, const char *dir, List *out)
{
    DIR *d = opendir(dir);
    if (!d) return failf(c, "Can't open the folder %s (errno %d).", dir, errno);
    struct dirent *de;
    int ret = 0;
    while ((de = readdir(d)) != NULL)
        if (!is_dot(de->d_name) && !list_add(out, de->d_name)) { ret = failf(c, "Out of memory."); break; }
    closedir(d);
    return ret;
}

/* measure: only adds up the bytes that will have to be copied. */
static int walk(Ctx *c, const char *dir, const char *rel, bool measure)
{
    List names = { 0 };
    if (read_names(c, dir, &names) != 0) { list_free(&names); return -1; }
    int ret = 0;
    for (int i = 0; i < names.n && ret == 0; i++) {
        const char *name = names.v[i];
        char full[PATH_LEN], relp[PATH_LEN], dst[PATH_LEN];
        if (!join(c, full, dir, name)) { ret = -1; break; }
        if (rel[0]) { if (!join(c, relp, rel, name)) { ret = -1; break; } }
        else snprintf(relp, sizeof(relp), "%s", name);
        int k = kind(full);
        if (k == K_ERR) { ret = failf(c, "Can't check %s (errno %d).", full, errno); break; }
        if (k == K_OTHER) { if (!measure) c->skipped++; continue; }   /* links: left where they are */
        if (!rel[0] && k == K_FILE && ends_nro(name)) { c->old_app = true; continue; }  /* an older copy of the app */
        if (k == K_DIR) {
            if (!join(c, dst, c->new_dir, relp)) { ret = -1; break; }
            if (!measure && kind(dst) == K_NONE && mkdir_rec(c, dst) != 0) { ret = -1; break; }
            ret = walk(c, full, relp, measure);
        } else if (measure) {
            if (!join(c, dst, c->new_dir, relp)) { ret = -1; break; }
            if (kind(dst) != K_FILE) {
                struct stat st;
                if (stat(full, &st) == 0) c->need += (unsigned long long)st.st_size;
            }
        } else {
            ret = place_file(c, full, relp);
        }
    }
    list_free(&names);
    return ret;
}

/* Removes the empty folders under dir, then dir itself if it's empty. */
static void prune(Ctx *c, const char *dir)
{
    List names = { 0 };
    if (read_names(c, dir, &names) == 0) {
        for (int i = 0; i < names.n; i++) {
            char full[PATH_LEN];
            if (path_join(full, sizeof(full), dir, names.v[i]) && kind(full) == K_DIR) prune(c, full);
        }
    }
    list_free(&names);
    rmdir(dir);   /* fails, as it should, if anything is left */
}

static void undo(Ctx *c)
{
    for (int i = c->made_files.n - 1; i >= 0; i--) remove(c->made_files.v[i]);
    if (kind(c->staging) == K_DIR) { fs_delete_contents(c->staging); rmdir(c->staging); }
    for (int i = c->made_dirs.n - 1; i >= 0; i--) rmdir(c->made_dirs.v[i]);
}

bool appdir_move_needed(const char *old_dir)
{
    if (kind(old_dir) != K_DIR) return false;
    DIR *d = opendir(old_dir);
    if (!d) return false;
    bool need = false;
    struct dirent *de;
    while (!need && (de = readdir(d)) != NULL) {
        if (is_dot(de->d_name)) continue;
        char full[PATH_LEN];
        if (!path_join(full, sizeof(full), old_dir, de->d_name)) { need = true; break; }
        int k = kind(full);
        if (k == K_OTHER || (k == K_FILE && ends_nro(de->d_name))) continue;
        need = true;
    }
    closedir(d);
    return need;
}

bool appdir_map_path(const char *path, const char *old_dir, const char *new_dir, char *out, unsigned outsz)
{
    if (!appdir_inside(path, old_dir)) return false;
    int n = snprintf(out, outsz, "%s%s", new_dir, path + strlen(old_dir));
    return n > 0 && (unsigned)n < outsz;
}

int appdir_move(const char *old_dir, const char *new_dir, AppDirMove *r)
{
    memset(r, 0, sizeof(*r));
    if (!appdir_move_needed(old_dir)) {
        r->state = APPDIR_NOTHING;
        r->left_behind = r->old_app = kind(old_dir) == K_DIR;
        return 0;
    }
    Ctx c = { .old_dir = old_dir, .new_dir = new_dir };
    r->state = APPDIR_FAILED;
    if (!old_dir[0] || !new_dir[0] || appdir_inside(new_dir, old_dir) || appdir_inside(old_dir, new_dir)) {
        snprintf(r->error, sizeof(r->error), "The old and new folders overlap.");
        return -1;
    }
    c.b1 = malloc(MOVE_BUF);
    c.b2 = malloc(MOVE_BUF);
    if (!c.b1 || !c.b2) { failf(&c, "Out of memory."); goto done; }
    if (!join(&c, c.staging, new_dir, APPDIR_STAGING)) goto done;

    /* Is there room for the copies? */
    if (walk(&c, old_dir, "", true) != 0) goto done;
    char parent[PATH_LEN];
    snprintf(parent, sizeof(parent), "%s", new_dir);
    char *slash = strrchr(parent, '/');
    if (slash) *slash = '\0';
    struct statvfs vs;
    if (statvfs(kind(new_dir) == K_DIR ? new_dir : parent, &vs) == 0 && vs.f_frsize > 0) {
        unsigned long long avail = (unsigned long long)vs.f_bavail * vs.f_frsize;
        if (avail < c.need + SPACE_KEEP) {
            failf(&c, "There isn't enough free space on the SD card to copy %llu MB (%llu MB free).",
                  (c.need + SPACE_KEEP) / (1024 * 1024), avail / (1024 * 1024));
            goto done;
        }
    }

    if (kind(new_dir) == K_NONE && fs_mkdirs(parent) != 0) { failf(&c, "%s", fs_error()); goto done; }
    if (mkdir_rec(&c, new_dir) != 0) goto done;
    int sk = kind(c.staging);
    if (sk == K_DIR) {
        /* Left by a move that was stopped (power off). Only this app writes there. */
        if (fs_delete_contents(c.staging) != 0) { failf(&c, "%s", fs_error()); goto done; }
    } else if (sk != K_NONE || mkdir_rec(&c, c.staging) != 0) {
        failf(&c, "Can't make %s.", c.staging);
        goto done;
    }
    if (walk(&c, old_dir, "", false) != 0) goto done;

    /* Everything is in the new folder and checked. Only now delete from the old one. */
    if (appdir_test_between) appdir_test_between();
    for (int i = 0; i < c.src.n; i++) {
        bool same = same_file(&c, c.src.v[i], c.copy.v[i]) == 1;
        c.failed = false;   /* a read error here only means that file stays in the old folder */
        if (!same) r->kept++;   /* changed since it was copied: keep it */
        else remove(c.src.v[i]);   /* if this fails it's only a spare copy */
    }
    fs_delete_contents(c.staging);
    rmdir(c.staging);
    prune(&c, old_dir);
    if (kind(old_dir) != K_NONE) r->left_behind = true;
    r->state = APPDIR_MOVED;
    r->files = c.src.n;
    r->conflicts = c.conflicts;
    r->kept += c.skipped;
    r->old_app = c.old_app;

done:
    if (r->state == APPDIR_FAILED) {
        undo(&c);
        snprintf(r->error, sizeof(r->error), "%s", c.failed ? c.err : "Unknown error.");
    }
    free(c.b1);
    free(c.b2);
    list_free(&c.made_files);
    list_free(&c.made_dirs);
    list_free(&c.src);
    list_free(&c.copy);
    return r->state == APPDIR_FAILED ? -1 : 0;
}
