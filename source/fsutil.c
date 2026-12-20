#include "fsutil.h"
#include "common.h"
#include "plat.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define COPY_BUF_SIZE (1024 * 1024)

static char s_err[512];

const char *fs_error(void) { return s_err; }

void fs_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_err, sizeof(s_err), fmt, ap);
    va_end(ap);
}

bool path_join(char *out, size_t outsz, const char *a, const char *b)
{
    size_t la = strlen(a);
    bool slash = la > 0 && a[la - 1] == '/';
    int n = snprintf(out, outsz, slash ? "%s%s" : "%s/%s", a, b);
    if (n < 0 || (size_t)n >= outsz) {
        fs_set_error("Path too long: %s/%s", a, b);
        return false;
    }
    return true;
}

bool fs_is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool entry_is_dir(const char *full, const struct dirent *de)
{
    if (de->d_type == DT_DIR) return true;
    if (de->d_type == DT_REG || de->d_type == DT_LNK) return false;
    /* lstat, not stat: a link to a folder is never followed (deleting would empty the folder it points to) */
    struct stat st;
    return lstat(full, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool is_dot(const char *n)
{
    return strcmp(n, ".") == 0 || strcmp(n, "..") == 0;
}

static int mkdir_one(const char *path)
{
    size_t len = strlen(path);
    if (len >= 2 && strcmp(path + len - 2, ":/") == 0) return 0; /* device root always exists */
    if (mkdir(path, 0777) == 0 || fs_is_dir(path)) return 0;
    fs_set_error("Can't create folder %s (errno %d)", path, errno);
    return -1;
}

int fs_mkdirs(const char *path)
{
    char tmp[PATH_LEN];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) {
        fs_set_error("Bad folder path");
        return -1;
    }
    memcpy(tmp, path, len + 1);
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';

    /* Skip the device prefix, e.g. "sdmc:/". */
    char *p = strchr(tmp, ':');
    p = p ? p + 1 : tmp;
    if (*p == '/') p++;

    for (; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir_one(tmp) != 0) return -1;
            *p = '/';
        }
    }
    return mkdir_one(tmp);
}

int fs_commit(const char *dev)
{
    return plat_commit(dev);
}

static int copy_file(const char *src, const char *dst, u8 *buf, const char *commit_dev, size_t chunk)
{
    FILE *in = fopen(src, "rb");
    if (!in) {
        fs_set_error("Can't open %s (errno %d)", src, errno);
        return -1;
    }
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fs_set_error("Can't create %s (errno %d)", dst, errno);
        fclose(in);
        return -1;
    }

    int ret = 0;
    size_t since_commit = 0;
    for (;;) {
        /* Never write more than what is left of this commit's chunk, so one
         * commit can't grow past the save's journal. */
        size_t want = COPY_BUF_SIZE;
        if (commit_dev && chunk - since_commit < want) want = chunk - since_commit;
        size_t n = fread(buf, 1, want, in);
        if (n == 0) {
            if (ferror(in)) {
                fs_set_error("Read error in %s", src);
                ret = -1;
            }
            break;
        }
        if (fwrite(buf, 1, n, out) != n) {
            fs_set_error("Write error in %s (errno %d)", dst, errno);
            ret = -1;
            break;
        }
        since_commit += n;
        if (commit_dev && since_commit >= chunk) {
            /* Close, commit, reopen at the end: keeps each commit inside the journal. */
            if (fclose(out) != 0) {
                out = NULL;
                fs_set_error("Write error in %s (errno %d)", dst, errno);
                ret = -1;
                break;
            }
            out = NULL;
            if (fs_commit(commit_dev) != 0) { ret = -1; break; }
            since_commit = 0;
            out = fopen(dst, "ab");
            if (!out) {
                fs_set_error("Can't reopen %s (errno %d)", dst, errno);
                ret = -1;
                break;
            }
        }
    }

    fclose(in);
    if (out && fclose(out) != 0 && ret == 0) {
        fs_set_error("Write error in %s (errno %d)", dst, errno);
        ret = -1;
    }
    if (ret == 0 && commit_dev) ret = fs_commit(commit_dev);
    return ret;
}

static int copy_tree_rec(const char *src, const char *dst, u8 *buf, const char *commit_dev, size_t chunk)
{
    if (mkdir_one(dst) != 0) return -1;

    DIR *d = opendir(src);
    if (!d) {
        fs_set_error("Can't open folder %s (errno %d)", src, errno);
        return -1;
    }

    int ret = 0;
    struct dirent *de;
    char s[PATH_LEN], t[PATH_LEN];
    while ((de = readdir(d)) != NULL) {
        if (is_dot(de->d_name)) continue;
        if (!path_join(s, sizeof(s), src, de->d_name) || !path_join(t, sizeof(t), dst, de->d_name)) {
            ret = -1;
            break;
        }
        ret = entry_is_dir(s, de) ? copy_tree_rec(s, t, buf, commit_dev, chunk)
                                  : copy_file(s, t, buf, commit_dev, chunk);
        if (ret != 0) break;
    }
    closedir(d);
    return ret;
}

int fs_copy_tree(const char *src, const char *dst, const char *commit_dev, size_t chunk)
{
    if (chunk == 0) chunk = COPY_BUF_SIZE;
    u8 *buf = malloc(COPY_BUF_SIZE);
    if (!buf) {
        fs_set_error("Out of memory");
        return -1;
    }
    int ret = copy_tree_rec(src, dst, buf, commit_dev, chunk);
    free(buf);
    return ret;
}

int fs_delete_contents(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) {
        fs_set_error("Can't open folder %s (errno %d)", dir, errno);
        return -1;
    }

    int ret = 0;
    struct dirent *de;
    char p[PATH_LEN];
    while ((de = readdir(d)) != NULL) {
        if (is_dot(de->d_name)) continue;
        if (!path_join(p, sizeof(p), dir, de->d_name)) { ret = -1; break; }
        if (entry_is_dir(p, de)) {
            if (fs_delete_contents(p) != 0) { ret = -1; break; }
            if (rmdir(p) != 0) {
                fs_set_error("Can't delete folder %s (errno %d)", p, errno);
                ret = -1;
                break;
            }
        } else if (unlink(p) != 0) {
            fs_set_error("Can't delete %s (errno %d)", p, errno);
            ret = -1;
            break;
        }
    }
    closedir(d);
    return ret;
}

int fs_write_range(const char *path, const void *buf, off_t offset, size_t len,
                   const char *commit_dev, size_t chunk)
{
    if (chunk == 0) chunk = COPY_BUF_SIZE;
    /* Only overwrite bytes that exist: on the Switch, writing past the end would grow the file. */
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        fs_set_error("Can't find %s (errno %d)", path, errno);
        return -1;
    }
    if (offset < 0 || (u64)offset > (u64)st.st_size || len > (u64)st.st_size - (u64)offset) {
        fs_set_error("Write outside the file %s", path);
        return -1;
    }
    const u8 *src = buf;
    size_t done = 0;
    while (done < len) {
        size_t n = len - done;
        if (n > chunk) n = chunk;

        FILE *f = fopen(path, "r+b"); /* no create, no truncate */
        if (!f) {
            fs_set_error("Can't open %s for writing (errno %d)", path, errno);
            return -1;
        }
        if (fseeko(f, offset + (off_t)done, SEEK_SET) != 0 || fwrite(src + done, 1, n, f) != n) {
            fs_set_error("Write error in %s (errno %d)", path, errno);
            fclose(f);
            return -1;
        }
        if (fclose(f) != 0) {
            fs_set_error("Write error in %s (errno %d)", path, errno);
            return -1;
        }
        if (commit_dev && fs_commit(commit_dev) != 0) return -1;
        done += n;
    }
    return 0;
}

int fs_set_size(const char *path, size_t size, const char *commit_dev)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        fs_set_error("Can't find %s (errno %d)", path, errno);
        return -1;
    }
    FILE *f = fopen(path, "r+b");
    if (!f) {
        fs_set_error("Can't open %s for writing (errno %d)", path, errno);
        return -1;
    }
    int rc = ftruncate(fileno(f), (off_t)size);
    int e = errno;
    if (fclose(f) != 0 && rc == 0) { rc = -1; e = errno; }
    if (rc != 0) {
        fs_set_error("Couldn't change the size of %s (errno %d)", path, e);
        return -1;
    }
    if (commit_dev && fs_commit(commit_dev) != 0) return -1;
    return 0;
}
