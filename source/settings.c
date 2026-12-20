#include "settings.h"
#include "appdir.h"
#include "lang.h"
#include "fsutil.h"
#include "plat.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

Settings g_set;

static const int s_max_choices[] = { 0, 3, 5, 10, 20 };

void settings_defaults(Settings *s)
{
    memset(s, 0, sizeof(*s));
    s->dark_theme = true;
    s->backup_before_write = true;
    s->confirm_writes = true;
    s->max_backups = 0;
    s->value_view = false;
    s->allow_encrypted_edit = false;
    s->game_menus = true;
    s->item_grid = true;
    s->item_pictures = true;
    s->home_screen = true;
    s->clock_24h = false;
    s->sounds = true;
    s->update_check = true;
    s->update_last = 0;
    snprintf(s->lang, sizeof(s->lang), "auto");
    snprintf(s->backup_root, sizeof(s->backup_root), "%s/backups", plat_app_dir());
}

static bool settings_path(char *out, size_t outsz)
{
    int n = snprintf(out, outsz, "%s/settings.ini", plat_app_dir());
    return n > 0 && (size_t)n < outsz;
}

const char *settings_check_root(const char *path)
{
    size_t len = strlen(path);
    if (len == 0) return "The folder can't be empty.";
    if (len >= BACKUP_ROOT_MAX) return "The folder path is too long.";
    if (!plat_path_allowed(path)) return "The folder must be on the SD card (start with sdmc:/).";
    if (strstr(path, "..") || strstr(path, "//")) return "The folder can't contain \"..\" or \"//\".";
    if (strcmp(plat_app_dir(), plat_app_dir_old()) != 0 && appdir_inside(path, plat_app_dir_old()))
        return "That's the app's old folder from before it was renamed. Pick another folder.";
    for (const char *p = strchr(path, ':') ? strchr(path, ':') + 1 : path; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (!(isalnum(c) || c == '/' || c == '_' || c == '-' || c == ' ' || c == '.'))
            return "Use only letters, numbers, spaces, '-', '_', '.' and '/'.";
    }
    return NULL;
}

static bool parse_bool(const char *v, bool *out)
{
    if (!strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "on")) { *out = true; return true; }
    if (!strcmp(v, "0") || !strcmp(v, "false") || !strcmp(v, "off")) { *out = false; return true; }
    return false;
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
    return s;
}

void settings_load(void)
{
    settings_defaults(&g_set);
    char path[512];
    if (!settings_path(path, sizeof(path))) return;
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        char *k = trim(line), *v = trim(eq + 1);
        bool b;
        if (!strcmp(k, "dark_theme") && parse_bool(v, &b)) g_set.dark_theme = b;
        else if (!strcmp(k, "backup_before_write") && parse_bool(v, &b)) g_set.backup_before_write = b;
        else if (!strcmp(k, "confirm_writes") && parse_bool(v, &b)) g_set.confirm_writes = b;
        else if (!strcmp(k, "value_view") && parse_bool(v, &b)) g_set.value_view = b;
        else if (!strcmp(k, "allow_encrypted_edit") && parse_bool(v, &b)) g_set.allow_encrypted_edit = b;
        else if (!strcmp(k, "game_menus") && parse_bool(v, &b)) g_set.game_menus = b;
        else if (!strcmp(k, "item_grid") && parse_bool(v, &b)) g_set.item_grid = b;
        else if (!strcmp(k, "item_pictures") && parse_bool(v, &b)) g_set.item_pictures = b;
        else if (!strcmp(k, "home_screen") && parse_bool(v, &b)) g_set.home_screen = b;
        else if (!strcmp(k, "clock_24h") && parse_bool(v, &b)) g_set.clock_24h = b;
        else if (!strcmp(k, "sounds") && parse_bool(v, &b)) g_set.sounds = b;
        else if (!strcmp(k, "update_check") && parse_bool(v, &b)) g_set.update_check = b;
        else if (!strcmp(k, "update_last")) {
            char *end;
            long long t = strtoll(v, &end, 10);
            if (*v && !*end && t >= 0) g_set.update_last = t;
        } else if (!strcmp(k, "lang")) {
            if (lang_code_ok(v)) snprintf(g_set.lang, sizeof(g_set.lang), "%s", v);
        }
        else if (!strcmp(k, "max_backups")) {
            char *end;
            long n = strtol(v, &end, 10);
            for (size_t i = 0; *v && !*end && i < sizeof(s_max_choices) / sizeof(*s_max_choices); i++)
                if (s_max_choices[i] == n) g_set.max_backups = (int)n;
        } else if (!strcmp(k, "backup_root")) {
            size_t n = strlen(v);
            while (n > 1 && v[n - 1] == '/') v[--n] = '\0';
            /* A folder inside the pre-Savequill folder was moved along with it. */
            char moved[BACKUP_ROOT_MAX];
            if (strcmp(plat_app_dir(), plat_app_dir_old()) != 0 &&
                appdir_map_path(v, plat_app_dir_old(), plat_app_dir(), moved, sizeof(moved)))
                v = moved;
            if (!settings_check_root(v)) snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s", v);
        }
    }
    fclose(f);
}

int settings_save(void)
{
    char path[512], tmp[520];
    if (!settings_path(path, sizeof(path))) { fs_set_error("Settings path too long"); return -1; }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (fs_mkdirs(plat_app_dir()) != 0) return -1;

    FILE *f = fopen(tmp, "w");
    if (!f) { fs_set_error("Can't write %s (errno %d)", tmp, errno); return -1; }
    fprintf(f, "# " APP_NAME " settings\n");
    fprintf(f, "dark_theme=%d\n", g_set.dark_theme);
    fprintf(f, "backup_before_write=%d\n", g_set.backup_before_write);
    fprintf(f, "confirm_writes=%d\n", g_set.confirm_writes);
    fprintf(f, "max_backups=%d\n", g_set.max_backups);
    fprintf(f, "value_view=%d\n", g_set.value_view);
    fprintf(f, "allow_encrypted_edit=%d\n", g_set.allow_encrypted_edit);
    fprintf(f, "game_menus=%d\n", g_set.game_menus);
    fprintf(f, "item_grid=%d\n", g_set.item_grid);
    fprintf(f, "item_pictures=%d\n", g_set.item_pictures);
    fprintf(f, "home_screen=%d\n", g_set.home_screen);
    fprintf(f, "clock_24h=%d\n", g_set.clock_24h);
    fprintf(f, "sounds=%d\n", g_set.sounds);
    fprintf(f, "update_check=%d\n", g_set.update_check);
    fprintf(f, "update_last=%lld\n", g_set.update_last);
    fprintf(f, "lang=%s\n", g_set.lang);
    fprintf(f, "backup_root=%s\n", g_set.backup_root);
    if (fclose(f) != 0) { fs_set_error("Can't write %s", tmp); remove(tmp); return -1; }

    /* Replace the old file only once the new one is fully written. */
    remove(path);
    if (rename(tmp, path) != 0) { fs_set_error("Can't save %s (errno %d)", path, errno); return -1; }
    return 0;
}
