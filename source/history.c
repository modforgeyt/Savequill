#include "history.h"
#include "backup.h"
#include "fsutil.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void history_clean(const char *in, char *out, size_t outsz)
{
    size_t k = 0;
    if (!outsz) return;
    for (const u8 *p = (const u8 *)in; *p && k + 1 < outsz; p++) {
        u8 c = *p;
        if (c < 0x20 || c == 0x7F) c = ' ';
        out[k++] = (char)c;
    }
    /* don't end in the middle of a UTF-8 letter */
    size_t j = k;
    while (j > 0 && k - j < 3 && ((u8)out[j - 1] & 0xC0) == 0x80) j--;
    if (j > 0 && ((u8)out[j - 1] & 0x80)) {
        u8 lead = (u8)out[j - 1];
        size_t need = (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
        if (k - (j - 1) < need) k = j - 1;
    }
    out[k] = '\0';
}

static bool hist_path(const SaveEntry *e, char *out, size_t outsz, char *dir, size_t dsz)
{
    return backup_dir_for(e, dir, dsz) && path_join(out, outsz, dir, HIST_FILE);
}

static bool name_ok(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= 64 || !strcmp(s, ".") || !strcmp(s, "..")) return false;
    for (size_t i = 0; i < n; i++) if (s[i] == '/' || s[i] == '\\' || (u8)s[i] < 0x20) return false;
    return true;
}

/* Reads every good line, oldest first. */
static int read_all(const char *path, HistEntry **out)
{
    *out = NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? 0 : -1;
    int cap = HIST_KEEP + 1, n = 0;
    HistEntry *v = calloc((size_t)cap, sizeof(*v));
    if (!v) { fclose(f); return -1; }
    char line[400];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        if (len && line[len - 1] != '\n' && !feof(f)) {   /* too long: skip the rest of it */
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n') {}
            continue;
        }
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t1 || !t2) continue;
        *t1 = *t2 = '\0';
        char *end;
        long long when = strtoll(line, &end, 10);
        if (end == line || *end || when < 0) continue;
        HistEntry h = { .when = when };
        if (strcmp(t1 + 1, "-") != 0) {
            if (!name_ok(t1 + 1)) continue;
            snprintf(h.backup, sizeof(h.backup), "%s", t1 + 1);
        }
        history_clean(t2 + 1, h.what, sizeof(h.what));
        if (!h.what[0]) continue;
        if (n == cap) { memmove(v, v + 1, (size_t)(cap - 1) * sizeof(*v)); n--; }   /* keep the newest */
        v[n++] = h;
    }
    fclose(f);
    *out = v;
    return n;
}

int history_add(const SaveEntry *e, const char *what, const char *backup_path)
{
    char path[PATH_LEN], dir[PATH_LEN], tmp[PATH_LEN + 8];
    if (!hist_path(e, path, sizeof(path), dir, sizeof(dir)) || snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        fs_set_error("The path is too long.");
        return -1;
    }
    HistEntry *v;
    int n = read_all(path, &v);
    if (n < 0) { fs_set_error("Can't read %s", path); return -1; }
    HistEntry h = { .when = (long long)time(NULL) };
    if (backup_path && backup_path[0]) {
        const char *s = strrchr(backup_path, '/');
        s = s ? s + 1 : backup_path;
        if (name_ok(s)) snprintf(h.backup, sizeof(h.backup), "%s", s);
    }
    history_clean(what, h.what, sizeof(h.what));
    if (!h.what[0]) snprintf(h.what, sizeof(h.what), "Changed the save");
    if (fs_mkdirs(dir) != 0) { free(v); return -1; }
    FILE *f = fopen(tmp, "wb");
    if (!f) { free(v); fs_set_error("Can't write %s (errno %d)", tmp, errno); return -1; }
    int start = n + 1 > HIST_KEEP ? n + 1 - HIST_KEEP : 0;
    bool ok = true;
    for (int i = start; i < n && ok; i++)
        ok = fprintf(f, "%lld\t%s\t%s\n", v[i].when, v[i].backup[0] ? v[i].backup : "-", v[i].what) > 0;
    if (ok) ok = fprintf(f, "%lld\t%s\t%s\n", h.when, h.backup[0] ? h.backup : "-", h.what) > 0;
    free(v);
    if (fclose(f) != 0 || !ok) { remove(tmp); fs_set_error("Can't write %s", tmp); return -1; }
    remove(path);
    if (rename(tmp, path) != 0) { remove(tmp); fs_set_error("Can't save %s (errno %d)", path, errno); return -1; }
    return 0;
}

int history_list(const SaveEntry *e, HistEntry *out, int max)
{
    char path[PATH_LEN], dir[PATH_LEN];
    if (!hist_path(e, path, sizeof(path), dir, sizeof(dir))) return -1;
    HistEntry *v;
    int n = read_all(path, &v);
    if (n < 0) return -1;
    int k = 0;
    for (int i = n - 1; i >= 0 && k < max; i--) out[k++] = v[i];
    free(v);
    return k;
}
