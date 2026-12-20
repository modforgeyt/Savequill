#include "favs.h"
#include "fsutil.h"
#include "plat.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u64 s_fav[FAV_MAX];
static int s_n;

static bool fav_path(char *out, size_t outsz) { return path_join(out, outsz, plat_app_dir(), FAV_FILE); }

void favs_load(void)
{
    s_n = 0;
    char p[PATH_LEN], line[64];
    FILE *f;
    if (!fav_path(p, sizeof(p)) || !(f = fopen(p, "rb"))) return;
    while (s_n < FAV_MAX && fgets(line, sizeof(line), f)) {
        char *end;
        size_t len = strcspn(line, "\r\n");
        line[len] = '\0';
        if (len != 16) continue;
        u64 id = strtoull(line, &end, 16);
        if (*end || id == 0 || favs_has(id)) continue;
        s_fav[s_n++] = id;
    }
    fclose(f);
}

bool favs_has(u64 app_id)
{
    for (int i = 0; i < s_n; i++) if (s_fav[i] == app_id) return true;
    return false;
}

static int save_list(const u64 *v, int n)
{
    char p[PATH_LEN], tmp[PATH_LEN + 8];
    if (!fav_path(p, sizeof(p)) || snprintf(tmp, sizeof(tmp), "%s.tmp", p) >= (int)sizeof(tmp)) { fs_set_error("The path is too long."); return -1; }
    if (fs_mkdirs(plat_app_dir()) != 0) return -1;
    FILE *f = fopen(tmp, "wb");
    if (!f) { fs_set_error("Can't write %s (errno %d)", tmp, errno); return -1; }
    bool ok = true;
    for (int i = 0; i < n && ok; i++) ok = fprintf(f, "%016llX\n", (unsigned long long)v[i]) > 0;
    if (fclose(f) != 0 || !ok) { remove(tmp); fs_set_error("Can't write %s", tmp); return -1; }
    remove(p);
    if (rename(tmp, p) != 0) { remove(tmp); fs_set_error("Can't save %s (errno %d)", p, errno); return -1; }
    return 0;
}

int favs_toggle(u64 app_id)
{
    u64 v[FAV_MAX];
    int n = 0;
    bool had = false;
    for (int i = 0; i < s_n; i++) { if (s_fav[i] == app_id) had = true; else v[n++] = s_fav[i]; }
    if (!had) {
        if (n >= FAV_MAX) { fs_set_error("You can have up to %d favourites.", FAV_MAX); return -1; }
        v[n++] = app_id;
    }
    if (save_list(v, n) != 0) return -1;
    memcpy(s_fav, v, (size_t)n * sizeof(*v));
    s_n = n;
    return 0;
}

void favs_order(const SaveEntry *s, int *idx, int n)
{
    if (s_n == 0 || n <= 1) return;
    int *tmp = malloc((size_t)n * sizeof(int));
    if (!tmp) return;
    int k = 0;
    for (int i = 0; i < n; i++) if (favs_has(s[idx[i]].app_id)) tmp[k++] = idx[i];
    for (int i = 0; i < n; i++) if (!favs_has(s[idx[i]].app_id)) tmp[k++] = idx[i];
    memcpy(idx, tmp, (size_t)n * sizeof(int));
    free(tmp);
}
