// See slots.h.
#include "slots.h"
#include "backup.h"
#include "fsutil.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

bool slots_dir(const SaveEntry *e, char *out, size_t outsz)
{
    char base[PATH_LEN];
    if (!backup_dir_for(e, base, sizeof(base))) return false;
    if (!path_join(out, outsz, base, "slots")) { fs_set_error("Slot path too long"); return false; }
    return true;
}

static bool slot_file(const SaveEntry *e, int n, const char *suffix, char *out, size_t outsz)
{
    char dir[PATH_LEN];
    if (n < 1 || n > SLOT_MAX) { fs_set_error("No slot %d", n); return false; }
    if (!slots_dir(e, dir, sizeof(dir))) return false;
    int k = snprintf(out, outsz, "%s/slot%02d%s", dir, n, suffix);
    if (k < 0 || (size_t)k >= outsz) { fs_set_error("Slot path too long"); return false; }
    return true;
}

bool slot_path(const SaveEntry *e, int n, char *out, size_t outsz) { return slot_file(e, n, "", out, outsz); }

static void remove_tree(const char *path)
{
    if (!fs_is_dir(path)) return;
    fs_delete_contents(path);
    rmdir(path);
}

/* Cleans text into out (see slot_clean_name) with no default. Returns its length. */
static size_t clean_text(const char *in, char *out, size_t outsz)
{
    if (!outsz) return 0;
    size_t cap = outsz < SLOT_NAME ? outsz : SLOT_NAME, k = 0;
    const unsigned char *s = (const unsigned char *)(in ? in : "");
    while (*s) {
        size_t len = *s < 0x80 ? 1 : (*s & 0xE0) == 0xC0 ? 2 : (*s & 0xF0) == 0xE0 ? 3 : (*s & 0xF8) == 0xF0 ? 4 : 0;
        bool ok = len > 0;
        for (size_t i = 1; ok && i < len; i++) ok = (s[i] & 0xC0) == 0x80;
        if (!ok) { s++; continue; }                   /* a broken letter: dropped */
        if (k + len >= cap) break;                    /* only whole letters fit */
        bool blank = len == 1 && (*s < 0x20 || *s == 0x7F || *s == ' ');
        if (blank) { if (k > 0 && out[k - 1] != ' ') out[k++] = ' '; }   /* one space, none at the start */
        else { memcpy(out + k, s, len); k += len; }
        s += len;
    }
    while (k > 0 && out[k - 1] == ' ') k--;
    out[k] = '\0';
    return k;
}

void slot_clean_name(const char *in, int n, char *out, size_t outsz)
{
    if (!outsz) return;
    if (!clean_text(in, out, outsz)) snprintf(out, outsz < SLOT_NAME ? outsz : SLOT_NAME, "Slot %d", n);
}

static void read_info(const char *txt, Slot *s)
{
    FILE *f = fopen(txt, "r");
    if (!f) return;
    char line[160];
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        clean_text(line, s->name, sizeof(s->name));
    }
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        clean_text(line, s->when, sizeof(s->when));
    }
    fclose(f);
}

static int write_info(const SaveEntry *e, int n, const char *name, const char *when)
{
    char txt[PATH_LEN], tmp[PATH_LEN], clean[SLOT_NAME];
    if (!slot_file(e, n, ".txt", txt, sizeof(txt)) || !slot_file(e, n, ".txt.new", tmp, sizeof(tmp))) return -1;
    slot_clean_name(name, n, clean, sizeof(clean));
    FILE *f = fopen(tmp, "w");
    if (!f) { fs_set_error("Can't write %s", tmp); return -1; }
    bool ok = fprintf(f, "%s\n%s\n", clean, when ? when : "") > 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, txt) != 0) {
        /* Some file systems won't rename over a file: try once more without it. */
        remove(txt);
        if (!ok || rename(tmp, txt) != 0) { remove(tmp); fs_set_error("Can't write %s", txt); return -1; }
    }
    return 0;
}

int slots_list(const SaveEntry *e, Slot *out)
{
    int used = 0;
    for (int n = 1; n <= SLOT_MAX; n++) {
        Slot *s = &out[n - 1];
        memset(s, 0, sizeof(*s));
        char p[PATH_LEN], old[PATH_LEN], txt[PATH_LEN];
        if (!slot_file(e, n, "", p, sizeof(p)) || !slot_file(e, n, ".old", old, sizeof(old)) ||
            !slot_file(e, n, ".txt", txt, sizeof(txt)))
            continue;
        if (!fs_is_dir(p) && fs_is_dir(old)) rename(old, p);   /* a swap was cut off: the old copy is whole */
        s->used = fs_is_dir(p);
        if (!s->used) continue;
        used++;
        read_info(txt, s);
        if (!s->name[0]) snprintf(s->name, sizeof(s->name), "Slot %d", n);
    }
    return used;
}

int slot_save(const SaveEntry *e, const char *src_root, int n, const char *name)
{
    char dir[PATH_LEN], p[PATH_LEN], tmp[PATH_LEN], old[PATH_LEN];
    if (!slots_dir(e, dir, sizeof(dir)) || !slot_file(e, n, "", p, sizeof(p)) ||
        !slot_file(e, n, ".new", tmp, sizeof(tmp)) || !slot_file(e, n, ".old", old, sizeof(old)))
        return -1;
    if (fs_mkdirs(dir) != 0) return -1;
    remove_tree(tmp);   /* left from a copy that was cut off */
    if (mkdir(tmp, 0777) != 0) { fs_set_error("Can't create %s", tmp); return -1; }
    if (fs_copy_tree(src_root, tmp, NULL, 0) != 0) {
        char err[512];
        snprintf(err, sizeof(err), "%s", fs_error());
        remove_tree(tmp);
        fs_set_error("Saving to the slot failed: %s", err);
        return -1;
    }
    /* Swap the new copy in. The old one stays whole until the new one is in place. */
    bool had = fs_is_dir(p);
    if (had) {
        remove_tree(old);
        if (rename(p, old) != 0) { remove_tree(tmp); fs_set_error("Can't replace %s", p); return -1; }
    }
    if (rename(tmp, p) != 0) {
        if (had) rename(old, p);
        remove_tree(tmp);
        fs_set_error("Can't replace %s", p);
        return -1;
    }
    if (had) remove_tree(old);
    char when[24] = "";
    time_t t = time(NULL);
    struct tm tmv;
    if (t != (time_t)-1 && localtime_r(&t, &tmv)) strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &tmv);
    if (write_info(e, n, name, when) != 0) return -1;
    return 0;
}

int slot_load(const SaveEntry *e, int n, const char *dev, const char *dev_root, char *safety_out, size_t safety_outsz)
{
    if (safety_outsz) safety_out[0] = '\0';
    char p[PATH_LEN];
    if (!slot_file(e, n, "", p, sizeof(p))) return -1;
    if (!fs_is_dir(p)) { fs_set_error("Slot %d is empty", n); return -1; }
    Slot all[SLOT_MAX];
    slots_list(e, all);
    char note[SLOT_NAME + 40];
    snprintf(note, sizeof(note), "Before loading slot %d (%s)", n, all[n - 1].name);
    return backup_restore(e, p, dev, dev_root, safety_out, safety_outsz, note);
}

int slot_rename(const SaveEntry *e, int n, const char *name)
{
    Slot all[SLOT_MAX];
    if (n < 1 || n > SLOT_MAX) { fs_set_error("No slot %d", n); return -1; }
    slots_list(e, all);
    if (!all[n - 1].used) { fs_set_error("Slot %d is empty", n); return -1; }
    return write_info(e, n, name, all[n - 1].when);
}

int slot_delete(const SaveEntry *e, int n)
{
    char p[PATH_LEN], txt[PATH_LEN];
    if (!slot_file(e, n, "", p, sizeof(p)) || !slot_file(e, n, ".txt", txt, sizeof(txt))) return -1;
    if (!fs_is_dir(p)) { fs_set_error("Slot %d is empty", n); return -1; }
    if (fs_delete_contents(p) != 0) return -1;
    if (rmdir(p) != 0) { fs_set_error("Can't delete %s", p); return -1; }
    remove(txt);
    return 0;
}
