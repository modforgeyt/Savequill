#include "backup.h"
#include "fsutil.h"
#include "settings.h"
#include <ctype.h>
#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

bool backup_dir_for(const SaveEntry *e, char *out, size_t outsz)
{
    /* Only hex digits from ids go into the path, never game or user names. */
    int n = snprintf(out, outsz, "%s/%016" PRIX64 "/%016" PRIX64 "%016" PRIX64,
                     g_set.backup_root, e->app_id, e->uid[1], e->uid[0]);
    if (n < 0 || (size_t)n >= outsz) {
        fs_set_error("Backup path too long");
        return false;
    }
    return true;
}

static void write_label(const SaveEntry *e)
{
    /* A readable note next to the backups, so the hex folder names make sense on a PC. */
    char path[PATH_LEN];
    int n = snprintf(path, sizeof(path), "%s/%016" PRIX64 "/game.txt", g_set.backup_root, e->app_id);
    if (n < 0 || (size_t)n >= sizeof(path)) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%s\n", e->game);
    fclose(f);
}

/* Backup folders are named YYYYMMDD-HHMMSS (maybe with -NN). Only those are ever pruned. */
static bool is_backup_name(const char *n)
{
    size_t len = strlen(n);
    if (len != 15 && len != 18) return false;
    for (size_t i = 0; i < len; i++) {
        bool dash = (i == 8 || i == 15);
        if (dash ? n[i] != '-' : !isdigit((unsigned char)n[i])) return false;
    }
    return true;
}

static bool same(const char *a, const char *b) { return a && b && !strcmp(a, b); }

/* Deletes the oldest backups beyond the "backups to keep" setting. keep1 and keep2
 * (folder names, may be NULL) are never deleted and count toward the limit. */
static void prune_old(const SaveEntry *e, const char *keep1, const char *keep2)
{
    if (g_set.max_backups <= 0) return;
    char **names = NULL;
    int count = backup_list(e, &names);
    int slots = g_set.max_backups;
    /* The oldest backup is the save from before any change made here: always kept. */
    const char *oldest = count > 0 ? names[count - 1] : NULL;
    for (int i = 0; i < count; i++)
        if (same(names[i], keep1) || same(names[i], keep2) || same(names[i], oldest)) slots--;
    /* Newest first, so the first ones found are kept. */
    for (int i = 0; i < count; i++) {
        if (same(names[i], keep1) || same(names[i], keep2) || same(names[i], oldest)) continue;
        if (slots > 0) { slots--; continue; }
        backup_delete(e, names[i]);
    }
    backup_free_list(names, count > 0 ? count : 0);
}

int backup_delete(const SaveEntry *e, const char *name)
{
    char base[PATH_LEN], path[PATH_LEN];
    if (!is_backup_name(name)) { fs_set_error("Not a backup folder: %s", name); return -1; }
    if (!backup_dir_for(e, base, sizeof(base)) || !path_join(path, sizeof(path), base, name)) return -1;
    if (fs_delete_contents(path) != 0) return -1;
    if (rmdir(path) != 0) { fs_set_error("Can't delete %s", path); return -1; }
    char note[PATH_LEN + 8];
    snprintf(note, sizeof(note), "%s.txt", path);
    remove(note);
    return 0;
}

/* The note sits next to the backup folder (NAME.txt), never inside it, so restoring
 * a backup can't put it into the save. */
static void write_note(const char *folder, const char *note)
{
    if (!note || !*note) return;
    char p[PATH_LEN + 8];
    snprintf(p, sizeof(p), "%s.txt", folder);
    FILE *f = fopen(p, "w");
    if (!f) return;
    char clean[128];
    size_t k = 0;
    for (const char *c = note; *c && k + 1 < sizeof(clean); c++) clean[k++] = ((unsigned char)*c < 0x20) ? ' ' : *c;
    clean[k] = '\0';
    fprintf(f, "%s\n", clean);
    fclose(f);
}

bool backup_note(const SaveEntry *e, const char *name, char *out, size_t outsz)
{
    if (!outsz) return false;
    out[0] = '\0';
    char base[PATH_LEN], p[PATH_LEN];
    if (!is_backup_name(name) || !backup_dir_for(e, base, sizeof(base)) || !path_join(p, sizeof(p), base, name)) return false;
    char np[PATH_LEN + 8];
    snprintf(np, sizeof(np), "%s.txt", p);
    FILE *f = fopen(np, "r");
    if (!f) return false;
    bool ok = fgets(out, (int)outsz, f) != NULL;
    fclose(f);
    if (!ok) { out[0] = '\0'; return false; }
    for (char *c = out; *c; c++)
        if ((unsigned char)*c < 0x20) { *c = '\0'; break; }
    /* drop a character cut in half by the buffer */
    size_t l = strlen(out), lead = l;
    while (lead > 0 && ((unsigned char)out[lead - 1] & 0xC0) == 0x80 && l - lead < 3) lead--;
    if (lead > 0 && ((unsigned char)out[lead - 1] & 0x80)) {
        unsigned char c = (unsigned char)out[lead - 1];
        size_t need = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (need != l - lead + 1) out[lead - 1] = '\0';
    }
    return out[0] != '\0';
}

static int make_backup(const SaveEntry *e, const char *src_root, char *out, size_t outsz, bool prune, const char *note);

int backup_make(const SaveEntry *e, const char *src_root, char *out, size_t outsz, const char *note)
{
    return make_backup(e, src_root, out, outsz, true, note);
}

static int make_backup(const SaveEntry *e, const char *src_root, char *out, size_t outsz, bool prune, const char *note)
{
    char base[PATH_LEN];
    if (!backup_dir_for(e, base, sizeof(base))) return -1;
    if (fs_mkdirs(base) != 0) return -1;
    write_label(e);

    char stamp[32];
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (!tm || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0)
        snprintf(stamp, sizeof(stamp), "00000000-000000"); /* no clock: still a valid name */

    /* Pick a name that sorts after every existing backup, so "newest first" stays true
     * even if an older name was freed by pruning or the clock went backwards. */
    char **names = NULL;
    int count = backup_list(e, &names);
    char name[40];
    snprintf(name, sizeof(name), "%.15s", stamp);
    if (count > 0 && strcmp(name, names[0]) <= 0) {
        int suffix = strlen(names[0]) == 18 ? atoi(names[0] + 16) + 1 : 1;
        if (suffix > 99) {
            backup_free_list(names, count);
            fs_set_error("Too many backups in the same second");
            return -1;
        }
        snprintf(name, sizeof(name), "%.15s-%02d", names[0], suffix);
    }
    backup_free_list(names, count > 0 ? count : 0);
    int n = snprintf(out, outsz, "%s/%s", base, name);
    if (n < 0 || (size_t)n >= outsz) {
        fs_set_error("Backup path too long");
        return -1;
    }
    if (mkdir(out, 0777) != 0) {
        fs_set_error("Can't create backup folder %s", out);
        return -1;
    }

    if (fs_copy_tree(src_root, out, NULL, 0) != 0) {
        /* Don't leave a half-written backup that looks complete. */
        char err[512];
        snprintf(err, sizeof(err), "%s", fs_error());
        fs_delete_contents(out);
        rmdir(out);
        fs_set_error("Backup failed: %s", err);
        return -1;
    }
    write_note(out, note);
    if (prune) prune_old(e, name, NULL); /* never the backup just made */
    return 0;
}

static int cmp_desc(const void *a, const void *b)
{
    return strcmp(*(char *const *)b, *(char *const *)a);
}

int backup_list(const SaveEntry *e, char ***names)
{
    *names = NULL;
    char base[PATH_LEN];
    if (!backup_dir_for(e, base, sizeof(base))) return -1;

    DIR *d = opendir(base);
    if (!d) return 0; /* no backups yet */

    char **list = NULL;
    int count = 0, cap = 0;
    struct dirent *de;
    char p[PATH_LEN];
    while ((de = readdir(d)) != NULL) {
        if (!is_backup_name(de->d_name)) continue;
        if (!path_join(p, sizeof(p), base, de->d_name) || !fs_is_dir(p)) continue;
        if (count == cap) {
            int ncap = cap ? cap * 2 : 16;
            char **tmp = realloc(list, (size_t)ncap * sizeof(*tmp));
            if (!tmp) break;
            list = tmp;
            cap = ncap;
        }
        list[count] = strdup(de->d_name);
        if (!list[count]) break;
        count++;
    }
    closedir(d);
    if (count > 1) qsort(list, (size_t)count, sizeof(*list), cmp_desc);
    *names = list;
    return count;
}

void backup_free_list(char **names, int count)
{
    for (int i = 0; i < count; i++) free(names[i]);
    free(names);
}

int backup_restore(const SaveEntry *e, const char *backup_path, const char *dev, const char *dev_root,
                   char *safety_out, size_t safety_outsz, const char *note)
{
    if (safety_outsz) safety_out[0] = '\0';
    if (!fs_is_dir(backup_path)) {
        fs_set_error("Backup folder not found: %s", backup_path);
        return -1;
    }
    /* 1. Safety backup of what is there now, so a restore can be undone. */
    /* No pruning yet: it could delete the very backup being restored. */
    if (make_backup(e, dev_root, safety_out, safety_outsz, false, note) != 0) {
        if (safety_outsz) safety_out[0] = '\0'; /* no safety backup was kept, and nothing was changed */
        return -1;
    }

    /* 2. Clear the save, then copy the backup in, committing as we go. */
    size_t chunk = saves_commit_chunk(e);
    if (fs_delete_contents(dev_root) != 0 || fs_commit(dev) != 0 || fs_copy_tree(backup_path, dev_root, dev, chunk) != 0 ||
        fs_commit(dev) != 0) {
        /* 3. It failed part way: put the save from before back from the safety backup. */
        char why[512];
        snprintf(why, sizeof(why), "%s", fs_error());
        bool back = fs_delete_contents(dev_root) == 0 && fs_commit(dev) == 0 &&
                    fs_copy_tree(safety_out, dev_root, dev, chunk) == 0 && fs_commit(dev) == 0;
        if (back) {
            fs_set_error("%s", why);
            return BACKUP_ROLLED_BACK;
        }
        char why2[512];
        snprintf(why2, sizeof(why2), "%s", fs_error());
        fs_set_error("%s Putting the save from before back failed too: %s", why, why2);
        return -1;
    }
    /* Keep the backup restored from (even if old) and the safety backup. */
    const char *slash = strrchr(backup_path, '/');
    const char *safety = strrchr(safety_out, '/');
    prune_old(e, slash ? slash + 1 : backup_path, safety ? safety + 1 : NULL);
    return 0;
}
