#include "health.h"
#include "fsutil.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_DEPTH 8
#define MAX_FILES 4096

static void walk(const char *dir, const char *rel, int depth, HealthRead *r, long long *size, bool read)
{
    if (depth > MAX_DEPTH) return;
    DIR *d = opendir(dir);
    if (!d) {
        if (read) {
            r->bad++;
            if (!r->first_bad[0]) { snprintf(r->first_bad, sizeof(r->first_bad), "%.150s", rel[0] ? rel : "/"); snprintf(r->why, sizeof(r->why), "The folder can't be opened."); }
        } else if (size) {
            *size = -1;
        }
        return;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (read && r->files + r->bad >= MAX_FILES) break;
        char path[PATH_LEN], sub[PATH_LEN];
        if (!path_join(path, sizeof(path), dir, de->d_name)) continue;
        if (snprintf(sub, sizeof(sub), "%s%s%s", rel, rel[0] ? "/" : "", de->d_name) >= (int)sizeof(sub)) continue;
        struct stat st;
        if (stat(path, &st) != 0) {
            if (read) { r->bad++; if (!r->first_bad[0]) { snprintf(r->first_bad, sizeof(r->first_bad), "%.150s", sub); snprintf(r->why, sizeof(r->why), "Its details can't be read."); } }
            else if (size) *size = -1;
            continue;
        }
        if (S_ISDIR(st.st_mode)) { walk(path, sub, depth + 1, r, size, read); continue; }
        if (!S_ISREG(st.st_mode)) continue;
        if (!read) { if (size && *size >= 0) *size += (long long)st.st_size; continue; }
        FILE *f = fopen(path, "rb");
        u64 got = 0;
        bool ok = f != NULL;
        static u8 buf[65536];
        while (ok) {
            size_t n = fread(buf, 1, sizeof(buf), f);
            got += n;
            if (n < sizeof(buf)) { ok = !ferror(f); break; }
        }
        if (f) fclose(f);
        if (ok && got != (u64)st.st_size) ok = false;
        if (ok) { r->files++; r->bytes += got; }
        else {
            r->bad++;
            if (!r->first_bad[0]) {
                snprintf(r->first_bad, sizeof(r->first_bad), "%.150s", sub);
                snprintf(r->why, sizeof(r->why), f ? "It stops before its end (read %llu of %lld bytes)." : "It can't be opened.",
                         (unsigned long long)got, (long long)st.st_size);
            }
        }
    }
    closedir(d);
}

bool health_read_all(const char *root, HealthRead *out)
{
    memset(out, 0, sizeof(*out));
    if (!fs_is_dir(root)) return false;
    walk(root, "", 0, out, NULL, true);
    return true;
}

long long health_tree_size(const char *root)
{
    long long size = 0;
    if (!fs_is_dir(root)) return -1;
    walk(root, "", 0, NULL, &size, false);
    return size;
}
