// Save Editor - back up, edit and restore Nintendo Switch game saves (libnx + SDL2).
#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include "acnh.h"
#include "hk.h"
#include "jsongames.h"
#include "named.h"
#include "lgpe.h"
#include "hades.h"
#include "pkmn.h"
#include "pictures.h"
#include "art.h"
#include "backup.h"
#include "slots.h"
#include "history.h"
#include "favs.h"
#include "health.h"
#include "lang.h"
#include "search.h"
#include "btd5.h"
#include "collect.h"
#include "fsutil.h"
#include "hexedit.h"
#include "mk8.h"
#include "nxsaves.h"
#include "saves.h"
#include "sound.h"
#include "settings.h"
#include "appdir.h"
#include "catalog.h"
#include "home.h"
#include "zipw.h"
#include "transfer.h"
#include "mtp.h"
#include "web.h"
#include "skin.h"
#include "smo.h"
#include "splat.h"
#include "splat2.h"
#include "ui.h"

#define DEFAULT_FILE "save.dat"
#define MAX_FILES 512
#define SPLAT_INFO_MAX (4u * 1024u * 1024u)

static const char *BAN_WARNING = BAN_WARNING_TEXT;

static void tools_screen(const SaveEntry *saves, int count);

/* ---------- save page panel ---------- */

typedef struct {
    const SaveEntry *e;
    GameKind kind;
} SaveCtx;

static void save_panel(void *p, SDL_Rect a)
{
    const SaveCtx *c = p;
    int x = a.x + 30, y = a.y + 30, w = a.w - 60;
    size_t isz = 0;
    const u8 *img = saves_icon(c->e->icon, &isz);
    if (!gfx_image(c->e->icon, img, isz, x, y, 160, 160)) {
        gfx_rrect(x, y, 160, 160, 16, T.line);
        char letter[2] = { c->e->game[0] ? c->e->game[0] : '?', 0 };
        gfx_text(FONT_TITLE, letter, x + 80, y + 80 - gfx_font_height(FONT_TITLE) / 2, T.text, ALIGN_CENTER);
    }
    y += 180;
    char tid[40];
    snprintf(tid, sizeof(tid), "Title ID %016" PRIX64, c->e->app_id);
    gfx_text_fit(FONT_SMALL, tid, x, y, w, T.text_dim, ALIGN_LEFT);
    y += 34;
    /* The note and the warning must stay above the footer. A note too long for the room
     * left ends in "..." and the warning moves to the bottom of the panel. */
    const char *note = game_note(c->kind);
    bool warn = game_save_encrypted(c->kind) || game_has_collectables(c->kind);
    int bottom = a.y + a.h - 16;
    int wh = warn ? gfx_text_wrap(FONT_SMALL, BAN_WARNING, x, 0, w, T.danger, false) + 12 : 0;
    int nh = gfx_text_wrap(FONT_SMALL, note, x, 0, w, T.text, false);
    int line_h = gfx_font_height(FONT_SMALL) + 4;
    if (y + nh + wh <= bottom) {
        y += gfx_text_wrap(FONT_SMALL, note, x, y, w, T.text, true) + 12;
    } else {
        int room = (bottom - wh - y) / line_h;
        if (room > 0) gfx_text_wrap_lines(FONT_SMALL, note, x, y, w, T.text, room);
        y = bottom - wh + 12;
    }
    if (warn) gfx_text_wrap(FONT_SMALL, BAN_WARNING, x, y, w, T.danger, true);
}

/* ---------- file picker ---------- */

typedef struct {
    char rel[PATH_LEN];
    char size_text[32];
} FileItem;

static void collect_files(const char *dir, const char *rel, FileItem *out, int *count, int depth)
{
    if (depth > 16) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    char full[PATH_LEN], r[PATH_LEN];
    while ((de = readdir(d)) != NULL && *count < MAX_FILES) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (!path_join(full, sizeof(full), dir, de->d_name)) continue;
        int n = rel[0] ? snprintf(r, sizeof(r), "%s/%s", rel, de->d_name) : snprintf(r, sizeof(r), "%s", de->d_name);
        if (n < 0 || (size_t)n >= sizeof(r)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            collect_files(full, r, out, count, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            memcpy(out[*count].rel, r, sizeof(r));
            snprintf(out[*count].size_text, sizeof(out[*count].size_text), "%lld bytes", (long long)st.st_size);
            (*count)++;
        }
    }
    closedir(d);
}

static int cmp_file(const void *a, const void *b)
{
    return strcmp(((const FileItem *)a)->rel, ((const FileItem *)b)->rel);
}

static void pick_and_edit(EditCtx *ctx)
{
    FileItem *files = calloc(MAX_FILES, sizeof(*files));
    UiItem *items = calloc(MAX_FILES, sizeof(*items));
    if (!files || !items) {
        free(files);
        free(items);
        ui_message("Out of memory", "Couldn't list the files.");
        return;
    }
    int count = 0, sel = 0;
    collect_files(ctx->dev_root, "", files, &count, 0);
    if (count > 1) qsort(files, (size_t)count, sizeof(*files), cmp_file);
    if (count == 0) {
        free(items);
        free(files);
        ui_message("No files", "This save has no files.");
        return;
    }
    for (int i = 0; i < count; i++) {
        items[i] = (UiItem){ files[i].rel, files[i].size_text, TONE_DIM, -1 };
        if (!strcmp(files[i].rel, DEFAULT_FILE)) sel = i;
    }
    char sub[160];
    snprintf(sub, sizeof(sub), "%s%s", ctx->save->user, ctx->read_only ? " - view only" : "");
    for (;;) {
        int r = ui_menu(ctx->save->game, sub, items, count, sel, NULL, NULL);
        if (r < 0) break;
        sel = r;
        char path[PATH_LEN];
        if (path_join(path, sizeof(path), ctx->dev_root, files[r].rel)) hexedit_run(ctx, path);
        if (g_quit) break;
    }
    free(items);
    free(files);
}

/* ---------- actions ---------- */

static bool edit_locked(GameKind k) { return game_save_encrypted(k) && !g_set.allow_encrypted_edit; }

static void action_edit(const SaveEntry *e, GameKind kind, bool pick)
{
    bool ro = edit_locked(kind);
    if (plat_mount_save(e, ro) != 0) {
        ui_message("Can't open this save", "%s\n\nIf the game is running, close it first (Home button, then X).", fs_error());
        return;
    }
    EditCtx ctx = { .save = e, .kind = kind, .dev = plat_save_dev(), .dev_root = plat_save_root(), .read_only = ro };

    char path[PATH_LEN];
    struct stat st;
    if (!pick && path_join(path, sizeof(path), ctx.dev_root, DEFAULT_FILE) && stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
        hexedit_run(&ctx, path);
    } else {
        if (!pick) ui_message("No save.dat", "This save has no " DEFAULT_FILE ". Pick a file instead.");
        if (!g_quit) pick_and_edit(&ctx);
    }
    plat_unmount_save(); /* anything not committed is thrown away here */
}

static int cmp_name(const void *a, const void *b)
{
    return strcmp(*(const char (*)[64])a, *(const char (*)[64])b);
}

#define SMO_MAX_FILES 32

/* True if name is one of the names in want, which are separated by '|'. */
static bool name_in_list(const char *name, const char *want)
{
    size_t len = strlen(name);
    for (const char *p = want; *p;) {
        const char *bar = strchr(p, '|');
        size_t n = bar ? (size_t)(bar - p) : strlen(p);
        if (n == len && !strncmp(p, name, n)) return true;
        const char *star = memchr(p, '*', n);
        if (star) { /* one '*' matches any text, like "*.pro" or "slot*.dat" */
            size_t pre = (size_t)(star - p), post = n - pre - 1;
            if (len >= pre + post && !strncmp(name, p, pre) && !strncmp(name + len - post, star + 1, post)) return true;
        }
        if (!bar) break;
        p = bar + 1;
    }
    return false;
}

/* Finds files called want (or any of the '|'-separated names in it) anywhere in the save. */
/* Stardew Valley names the farm file after the farm (Name_123456789), so it's found by what it
 * starts with. SaveGameInfo is the load screen's summary; _old files and Backup/ are the game's
 * own copies. */
static bool stardew_farm_file(const char *root, const char *rel)
{
    const char *slash = strrchr(rel, '/');
    const char *base = slash ? slash + 1 : rel;
    size_t bl = strlen(base);
    if (!strncmp(base, "SaveGameInfo", 12) || (bl > 4 && !strcmp(base + bl - 4, "_old")) || strstr(rel, "Backup/") ||
        strstr(base, ".bak") || !strcmp(base, "startup_preferences"))
        return false;
    char path[PATH_LEN];
    u8 head[400];
    if (!path_join(path, sizeof(path), root, rel)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t got = fread(head, 1, sizeof(head), f);
    fclose(f);
    for (size_t i = 0; i + 9 <= got; i++) if (!memcmp(head + i, "<SaveGame", 9)) return true;
    return false;
}

#define WANT_STARDEW "?stardew"

static void collect_one_game(EditCtx *ctx, const char *want, const GameMod *m)
{
    FileItem *files = calloc(MAX_FILES, sizeof(*files));
    if (!files) { ui_message("Out of memory", "Couldn't list the files."); return; }
    int count = 0, found = 0;
    bool sniff = !strcmp(want, WANT_STARDEW);
    collect_files(ctx->dev_root, "", files, &count, 0);
    for (int i = 0; i < count; i++) {
        const char *slash = strrchr(files[i].rel, '/');
        bool ok = sniff ? stardew_farm_file(ctx->dev_root, files[i].rel) : name_in_list(slash ? slash + 1 : files[i].rel, want);
        if (ok) files[found++] = files[i];
    }
    if (found > 1) qsort(files, (size_t)found, sizeof(*files), cmp_file);
    char path[PATH_LEN];
    if (found == 0) {
        char shown[160];
        snprintf(shown, sizeof(shown), "%s", sniff ? "farm file (Name_number)" : want);
        for (char *q = shown; *q; q++) if (*q == '|') *q = '/';
        ui_message("No save file", "This save has no %s, so the editor can't open it. Pick a file shows what's inside.", shown);
    } else if (found == 1) {
        if (path_join(path, sizeof(path), ctx->dev_root, files[0].rel)) collect_game(ctx, path, files[0].rel, m);
    } else {
        UiItem *items = calloc(MAX_FILES, sizeof(*items));
        if (!items) { free(files); ui_message("Out of memory", "Couldn't list the files."); return; }
        for (int i = 0; i < found; i++) items[i] = (UiItem){ files[i].rel, NULL, TONE_DIM, -1 };
        int sel = 0;
        while (!g_quit) {
            int r = ui_menu("Pick a save slot", ctx->save->game, items, found, sel, NULL, NULL);
            if (r < 0) break;
            sel = r;
            if (path_join(path, sizeof(path), ctx->dev_root, files[r].rel)) collect_game(ctx, path, files[r].rel, m);
        }
        free(items);
    }
    free(files);
}

/* Bloons TD 5: every file in the save that starts like a DGDATA profile. */
static bool looks_dgdata(const char *path)
{
    u8 head[BTD5_HDR];
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t got = fread(head, 1, sizeof(head), f);
    fclose(f);
    return got == sizeof(head) && btd5_is_dgdata(head, got);
}

static void collect_btd5_files(EditCtx *ctx)
{
    FileItem *files = calloc(MAX_FILES, sizeof(*files));
    if (!files) { ui_message("Out of memory", "Couldn't list the files."); return; }
    int count = 0, found = 0;
    char path[PATH_LEN];
    collect_files(ctx->dev_root, "", files, &count, 0);
    for (int i = 0; i < count; i++)
        if (path_join(path, sizeof(path), ctx->dev_root, files[i].rel) && looks_dgdata(path)) files[found++] = files[i];
    if (found > 1) qsort(files, (size_t)found, sizeof(*files), cmp_file);
    if (found == 0) {
        ui_message("No profile found", "None of the files in this save is a DGDATA profile, the format the PC and Android "
                   "versions of Bloons TD 5 use. The Switch version may keep its profile another way, so the editor won't "
                   "touch it. Back up, restore and Pick a file still work.");
    } else if (found == 1) {
        if (path_join(path, sizeof(path), ctx->dev_root, files[0].rel)) collect_btd5(ctx, path, files[0].rel);
    } else {
        UiItem *items = calloc(MAX_FILES, sizeof(*items));
        if (!items) { free(files); ui_message("Out of memory", "Couldn't list the files."); return; }
        int sel = 0;
        for (int i = 0; i < found; i++) {
            const char *slash = strrchr(files[i].rel, '/');
            const char *base = slash ? slash + 1 : files[i].rel;
            bool old = !strcmp(base, "OldProfile.save");
            items[i] = (UiItem){ files[i].rel, old ? "The game's backup copy" : NULL, TONE_DIM, -1 };
            if (!strcmp(base, "Profile.save")) sel = i;
        }
        while (!g_quit) {
            int r = ui_menu("Pick a profile", ctx->save->game, items, found, sel, NULL, NULL);
            if (r < 0) break;
            sel = r;
            if (path_join(path, sizeof(path), ctx->dev_root, files[r].rel)) collect_btd5(ctx, path, files[r].rel);
        }
        free(items);
    }
    free(files);
}

/* The editors that read one kind of file, with the names it can have (see name_in_list). */
static const struct { GameKind k; const char *file; const GameMod *m; } GAME_FILES[] = {
    { GAME_MIITOPIA, "main.sav", &MOD_MIITOPIA },
    { GAME_LTD, "Player.sav", &MOD_LTD },
    { GAME_BOTW, "game_data.sav", &MOD_BOTW },
    { GAME_TOTK, "progress.sav", &MOD_TOTK },
    { GAME_WONDER, "game_data.sav", &MOD_WONDER },
    { GAME_LM2HD, "profile1.txt|profile2.txt|profile3.txt", &MOD_LM2 },
    { GAME_HWDE, "zmha.bin", &MOD_HWDE },
    { GAME_PMOK, "data00.bin|data01.bin|data02.bin", &MOD_PMOK },
    { GAME_SSBU, "system_data.bin", &MOD_SSBU },
    { GAME_CELESTE, "0.celeste|1.celeste|2.celeste|3.celeste|4.celeste|5.celeste|6.celeste|7.celeste|8.celeste|9.celeste", &MOD_CELESTE },
    { GAME_UNDERTALE, "file0|file8|file9", &MOD_UNDERTALE },
    { GAME_ACNH, "personal.dat", &MOD_ACNH },
    { GAME_HK, "user1.dat|user2.dat|user3.dat|user4.dat", &MOD_HK },
    { GAME_POKEMON, "main", &MOD_PKMN },
    { GAME_STARDEW, WANT_STARDEW, &MOD_STARDEW },
    { GAME_CUPHEAD, "cuphead_player_data_v1_slot_0.sav|cuphead_player_data_v1_slot_1.sav|cuphead_player_data_v1_slot_2.sav", &MOD_CUPHEAD },
    { GAME_ETG, "SlotA.save|SlotB.save|SlotC.save|SlotD.save", &MOD_ETG },
    { GAME_STS, "STSDataVagabond|STSDataTheSilent|STSDataDefect|STSDataWatcher", &MOD_STS },
    { GAME_LGPE, "savedata.bin", &MOD_LGPE },
    { GAME_MOONLIGHTER, "gameslot", &MOD_MOONLIGHTER },
    { GAME_HADES, "Profile1.sav|Profile2.sav|Profile3.sav|Profile4.sav|Profile1_Temp.sav|Profile2_Temp.sav|Profile3_Temp.sav|Profile4_Temp.sav", &MOD_HADES },
};

static void action_collect_in(const SaveEntry *e, GameKind kind)
{
    if (kind == GAME_SPLATOON3 && collect_splat3_running()) return;   /* the save is locked while the game runs */
    if (plat_mount_save(e, false) != 0) {
        ui_message("Can't open this save", "%s\n\nIf the game is running, close it first (Home button, then X).", fs_error());
        return;
    }
    /* Named editors always back up before their first write, whatever Settings says. */
    EditCtx ctx = { .save = e, .kind = kind, .dev = plat_save_dev(), .dev_root = plat_save_root(), .always_backup = true };
    char path[PATH_LEN];
    struct stat st;
    if (kind == GAME_MK8D || kind == GAME_SPLATOON2 || kind == GAME_SPLATOON3) {
        const char *file = kind == GAME_MK8D ? MK8_FILE : DEFAULT_FILE;
        if (!path_join(path, sizeof(path), ctx.dev_root, file) || stat(path, &st) != 0 || !S_ISREG(st.st_mode))
            ui_message("No save file", "This save has no %s, so the editor can't open it.", file);
        else if (kind == GAME_MK8D)
            collect_mk8(&ctx, path);
        else if (kind == GAME_SPLATOON2)
            collect_splat2(&ctx, path, BAN_WARNING);
        else
            collect_splat3(&ctx, path, BAN_WARNING);
        plat_unmount_save();
        return;
    }
    if (kind == GAME_BTD5) {
        collect_btd5_files(&ctx);
        plat_unmount_save(); /* anything not committed is thrown away here */
        return;
    }
    for (size_t i = 0; i < sizeof(GAME_FILES) / sizeof(*GAME_FILES); i++) {
        if (GAME_FILES[i].k != kind) continue;
        collect_one_game(&ctx, GAME_FILES[i].file, GAME_FILES[i].m);
        plat_unmount_save(); /* anything not committed is thrown away here */
        return;
    }
    const char *nv_files = NULL;
    const GameMod *nv = named_mod(kind, &nv_files);
    if (nv) {
        collect_one_game(&ctx, nv_files, nv);
        plat_unmount_save(); /* anything not committed is thrown away here */
        return;
    }
    /* Super Mario Odyssey keeps each save slot in its own FileN.bin. */
    char names[SMO_MAX_FILES][64];
    int count = 0;
    DIR *d = opendir(ctx.dev_root);
    struct dirent *de;
    while (d && (de = readdir(d)) != NULL && count < SMO_MAX_FILES) {
        if (!smo_is_save_name(de->d_name) || strlen(de->d_name) >= sizeof(names[0])) continue;
        if (!path_join(path, sizeof(path), ctx.dev_root, de->d_name) || stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        memcpy(names[count++], de->d_name, strlen(de->d_name) + 1);
    }
    if (d) closedir(d);
    if (count > 1) qsort(names, (size_t)count, sizeof(names[0]), cmp_name);
    if (count == 0) {
        ui_message("No save files", "This save has no FileN.bin files. Use Pick a file to look inside it.");
    } else if (count == 1) {
        if (path_join(path, sizeof(path), ctx.dev_root, names[0])) collect_smo(&ctx, path, names[0]);
    } else {
        UiItem items[SMO_MAX_FILES];
        for (int i = 0; i < count; i++) items[i] = (UiItem){ names[i], NULL, TONE_DIM, -1 };
        int sel = 0;
        while (!g_quit) {
            int r = ui_menu("Pick a save file", e->game, items, count, sel, NULL, NULL);
            if (r < 0) break;
            sel = r;
            if (path_join(path, sizeof(path), ctx.dev_root, names[r])) collect_smo(&ctx, path, names[r]);
        }
    }
    plat_unmount_save(); /* anything not committed is thrown away here */
}

/* Editors show item pictures read from the installed game itself (SD card, system memory or game card),
 * else ones the player put in <app folder>/pictures/<title ID>/, else a letter tile. */
static void action_collect(const SaveEntry *e, GameKind kind)
{
    if (g_set.item_pictures) {
        ui_busy("Looking for item pictures in the game...");
        art_open(e->app_id);
    }
    pics_open(e->app_id);
    action_collect_in(e, kind);
    pics_close();
    art_close();
    gfx_forget_images_from(PIC_ID_BASE);
}

/* ---------- save health: what each editor checks ---------- */

static u8 *read_whole(const char *path, size_t *n, size_t max)
{
    *n = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    struct stat st;
    u8 *b = NULL;
    if (fstat(fileno(f), &st) == 0 && st.st_size >= 0 && (u64)st.st_size <= max && (b = malloc((size_t)st.st_size + 1))) {
        if (fread(b, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(b); b = NULL; }
        else *n = (size_t)st.st_size;
    }
    fclose(f);
    return b;
}

#define HEALTH_MAX_FILE (64u * 1024 * 1024)
enum { HEALTH_NO_CHECK = -1, HEALTH_BAD = 0, HEALTH_GOOD = 1, HEALTH_NO_FILES = 2, HEALTH_EDITOR_NO = 3 };

/* Opens every file the game's editor reads, the way the editor does (sizes, markers, checksums,
 * decryption). Read only. msg says what was found. */
static int health_editor(GameKind kind, const char *root, char *msg, size_t msz)
{
    const char *want = NULL;
    const GameMod *m = NULL;
    for (size_t i = 0; i < sizeof(GAME_FILES) / sizeof(*GAME_FILES); i++)
        if (GAME_FILES[i].k == kind) { want = GAME_FILES[i].file; m = GAME_FILES[i].m; }
    if (!m) m = named_mod(kind, &want);
    if (!m && kind != GAME_MK8D && kind != GAME_SPLATOON2 && kind != GAME_SMO && kind != GAME_BTD5) return HEALTH_NO_CHECK;
    FileItem *files = calloc(MAX_FILES, sizeof(*files));
    if (!files) { snprintf(msg, msz, "Out of memory."); return HEALTH_NO_CHECK; }
    int count = 0, checked = 0, bad = 0;
    collect_files(root, "", files, &count, 0);
    char first[300] = "";
    for (int i = 0; i < count; i++) {
        const char *rel = files[i].rel, *slash = strrchr(rel, '/'), *base = slash ? slash + 1 : rel;
        char path[PATH_LEN];
        if (!path_join(path, sizeof(path), root, rel)) continue;
        bool pick;
        if (m) pick = !strcmp(want, WANT_STARDEW) ? stardew_farm_file(root, rel) : name_in_list(base, want);
        else if (kind == GAME_MK8D) pick = !strcmp(rel, MK8_FILE);
        else if (kind == GAME_SPLATOON2) pick = !strcmp(rel, DEFAULT_FILE);
        else if (kind == GAME_SMO) pick = !slash && smo_is_save_name(base);
        else pick = looks_dgdata(path);
        if (!pick) continue;
        size_t n;
        u8 *b = read_whole(path, &n, HEALTH_MAX_FILE);
        char err[200] = "";
        bool ok = false;
        if (!b) snprintf(err, sizeof(err), "It can't be read, or it's bigger than 64 MB.");
        else if (m) {
            u8 *w = NULL;
            size_t wn = 0;
            ok = game_open(m, b, n, &w, &wn, err, sizeof(err));
            free(w);
        } else if (kind == GAME_MK8D) {
            ok = mk8_check(b, n, err, sizeof(err));
        } else if (kind == GAME_SPLATOON2) {
            u8 *plain = NULL;
            size_t pn = 0;
            ok = splat2_decode(b, n, &plain, &pn) == 0;
            free(plain);
            if (!ok) snprintf(err, sizeof(err), "It doesn't decrypt, or its signature doesn't match.");
        } else if (kind == GAME_SMO) {
            SmoSave sm;
            ok = smo_load(b, n, &sm, err, sizeof(err));
            if (ok) smo_free(&sm);
        } else {
            Btd5Work bw;
            int e2 = btd5_decode(b, n, &bw);
            ok = e2 == BTD5_OK;
            if (ok) free(bw.j);
            else snprintf(err, sizeof(err), "%s", btd5_err(e2));
        }
        free(b);
        checked++;
        if (!ok) {
            bad++;
            if (!first[0]) snprintf(first, sizeof(first), "%.120s: %.170s", rel, err[0] ? err : "It doesn't look right.");
        }
    }
    free(files);
    if (!checked) { snprintf(msg, msz, "None of the files its editor reads are in this save."); return HEALTH_NO_FILES; }
    if (bad) {
        snprintf(msg, msz, "The editor can't open %d of %d file%s. %.200s", bad, checked, checked == 1 ? "" : "s", first);
        return HEALTH_EDITOR_NO;
    }
    snprintf(msg, msz, "The editor checked %d file%s, and %s right.", checked, checked == 1 ? "" : "s",
             checked == 1 ? "it looks" : "they all look");
    return HEALTH_GOOD;
}

static void action_backup(const SaveEntry *e)
{
    if (plat_mount_save(e, true) != 0) {
        ui_message("Can't open this save", "%s", fs_error());
        return;
    }
    ui_busy("Backing up...");
    char out[PATH_LEN];
    if (backup_make(e, plat_save_root(), out, sizeof(out), "Made with Back up now") == 0) ui_message("Backed up", "Saved to:\n%s", out);
    else ui_message("Backup failed", "%s", fs_error());
    plat_unmount_save();
}

static void pretty_backup_name(const char *n, char *out, size_t outsz)
{
    /* "20261215-011718" -> "2026-12-15  01:17:18" */
    if (strlen(n) >= 15)
        snprintf(out, outsz, "%.4s-%.2s-%.2s  %.2s:%.2s:%.2s%s", n, n + 4, n + 6, n + 9, n + 11, n + 13, n + 15);
    else
        snprintf(out, outsz, "%s", n);
}

/* backup_restore on the mounted save, and a line in the edit history whenever the save changed
 * (also when it changed only part way), so it can be undone. */
static int restore_logged(const SaveEntry *e, const char *src, char *safety, size_t ssz, const char *note, const char *what)
{
    int rr = backup_restore(e, src, plat_save_dev(), plat_save_root(), safety, ssz, note);
    if (rr != BACKUP_ROLLED_BACK && safety[0] && history_add(e, what, safety) != 0)
        ui_message("Couldn't add to the edit history", "%s\n\nThe change itself went through.", fs_error());
    return rr;
}

/* The Restore / Delete dialog for one backup. Returns true when the backup was deleted. */
static bool backup_choice(const SaveEntry *e, const char *name, const char *label, const char *note, bool oldest)
{
    const char *const b[] = { "Cancel", "Delete", "Restore" };
    char body[700];
    snprintf(body, sizeof(body),
             "Backup from %s%s%s%s.\n\nRestore it over the current save? The current save is backed up first, "
             "so nothing is lost and you can switch back.%s",
             label, note[0] ? " (" : "", note, note[0] ? ")" : "",
             oldest ? "\n\nThis is the oldest backup, made before your first change here." : "");
    int c = ui_dialog("Restore this backup?", body, b, 3, 2);
    char base[PATH_LEN], path[PATH_LEN], why[96];
    snprintf(why, sizeof(why), "Before restoring the backup from %s", label);
    if (c == 2 && backup_dir_for(e, base, sizeof(base)) && path_join(path, sizeof(path), base, name)) {
        if (plat_mount_save(e, false) == 0) {
            ui_busy("Restoring...");
            char safety[PATH_LEN] = "", what[HIST_WHAT];
            snprintf(what, sizeof(what), "Restored the backup from %s", label);
            int rr = restore_logged(e, path, safety, sizeof(safety), why, what);
            if (rr == 0)
                ui_message("Restored", "The backup from %s is back in place. The save from before was backed up to:\n%s",
                           label, safety);
            else if (rr == BACKUP_ROLLED_BACK)
                ui_message("Restore failed", "%s\n\nYour save from before was put back, so nothing changed. "
                           "A copy of it is also in:\n%s", fs_error(), safety);
            else if (safety[0])
                ui_message("Restore failed", "%s\n\nThe save may be incomplete. The save from before is in:\n%s",
                           fs_error(), safety);
            else
                ui_message("Restore failed", "Nothing was changed.\n\n%s", fs_error());
            plat_unmount_save();
        } else {
            ui_message("Can't open this save", "%s", fs_error());
        }
    } else if (c == 1) {
        if (ui_confirm("Delete backup?", "Delete", "Delete the backup from %s? This can't be undone.", label)) {
            if (backup_delete(e, name) != 0) ui_message("Delete failed", "%s", fs_error());
            return true;
        }
    }
    return false;
}

static void action_backups(const SaveEntry *e, SaveCtx *sc)
{
    int start = 0;
    for (;;) {
        char **names = NULL;
        int count = backup_list(e, &names);
        if (count <= 0) {
            backup_free_list(names, 0);
            ui_message("No backups yet", "This save has no backups yet. One is made by itself before every change, "
                       "or use Back up now. Backups are kept in:\n%s", g_set.backup_root);
            return;
        }
        char (*labels)[48] = calloc((size_t)count, sizeof(*labels));
        char (*notes)[128] = calloc((size_t)count, sizeof(*notes));
        UiItem *items = calloc((size_t)count, sizeof(*items));
        if (!labels || !notes || !items) {
            free(labels);
            free(notes);
            free(items);
            backup_free_list(names, count);
            ui_message("Out of memory", "Couldn't list the backups.");
            return;
        }
        for (int i = 0; i < count; i++) {
            pretty_backup_name(names[i], labels[i], sizeof(labels[i]));
            if (!backup_note(e, names[i], notes[i], sizeof(notes[i])))
                snprintf(notes[i], sizeof(notes[i]), "%s", i == count - 1 && count > 1 ? "Oldest" : "");
            items[i] = (UiItem){ labels[i], notes[i][0] ? notes[i] : NULL, i == 0 ? TONE_ACCENT : TONE_DIM, -1 };
        }
        int r = ui_menu("Restore a backup", e->game, items, count, start < count ? start : 0, save_panel, sc);
        bool again = false;
        if (r >= 0) {
            start = r;
            again = backup_choice(e, names[r], labels[r], notes[r], r == count - 1);
        }
        free(labels);
        free(notes);
        free(items);
        backup_free_list(names, count);
        if (!again) return;
    }
}

/* Copies the current save into slot n. For an empty slot it asks for a name first; a filled
 * slot keeps its name after asking before it's replaced. */
static void slot_store(const SaveEntry *e, int n, const Slot *s)
{
    char name[SLOT_NAME];
    if (s->used) {
        if (!ui_confirm("Replace this slot?", "Replace",
                        "Put the current save in slot %d in place of \"%s\"? The copy in the slot now is deleted.", n, s->name))
            return;
        snprintf(name, sizeof(name), "%s", s->name);
    } else {
        char def[SLOT_NAME], typed[SLOT_NAME * 2];
        snprintf(def, sizeof(def), "Slot %d", n);
        if (!ui_keyboard("Name this slot", def, typed, sizeof(typed))) return;
        slot_clean_name(typed, n, name, sizeof(name));
    }
    if (plat_mount_save(e, true) != 0) {
        ui_message("Can't open this save", "%s", fs_error());
        return;
    }
    ui_busy("Saving to the slot...");
    if (slot_save(e, plat_save_root(), n, name) == 0) ui_message("Saved", "The current save is in slot %d, \"%s\".", n, name);
    else ui_message("Saving failed", "%s\n\nThe slot was not changed.", fs_error());
    plat_unmount_save();
}

static void slot_restore(const SaveEntry *e, int n, const Slot *s)
{
    if (!ui_confirm("Load this slot?", "Load",
                    "Put slot %d, \"%s\", in place of the current save? The current save is backed up first, "
                    "so nothing is lost.", n, s->name))
        return;
    if (plat_mount_save(e, false) != 0) {
        ui_message("Can't open this save", "%s\n\nIf the game is running, close it first (Home button, then X).", fs_error());
        return;
    }
    ui_busy("Loading...");
    char safety[PATH_LEN] = "";
    int rr = slot_load(e, n, plat_save_dev(), plat_save_root(), safety, sizeof(safety));
    if (rr != BACKUP_ROLLED_BACK && safety[0]) {
        char what[HIST_WHAT];
        snprintf(what, sizeof(what), "Loaded slot %d, \"%s\"", n, s->name);
        if (history_add(e, what, safety) != 0)
            ui_message("Couldn't add to the edit history", "%s\n\nThe slot was loaded.", fs_error());
    }
    if (rr == 0)
        ui_message("Loaded", "Slot %d is now the game's save. The save from before was backed up to:\n%s", n, safety);
    else if (rr == BACKUP_ROLLED_BACK)
        ui_message("Loading failed", "%s\n\nYour save from before was put back, so nothing changed. "
                   "A copy of it is also in:\n%s", fs_error(), safety);
    else if (safety[0])
        ui_message("Loading failed", "%s\n\nThe save may be incomplete. The save from before is in:\n%s", fs_error(), safety);
    else
        ui_message("Loading failed", "Nothing was changed.\n\n%s", fs_error());
    plat_unmount_save();
}

/* What to do with a filled slot. */
static void slot_options(const SaveEntry *e, SaveCtx *sc, int n, const Slot *s)
{
    char title[SLOT_NAME + 16];
    snprintf(title, sizeof(title), "Slot %d: %s", n, s->name);
    const UiItem items[4] = {
        { "Load this slot", "Backs up the current save first", TONE_ACCENT, -1 },
        { "Save the current save here", "Replaces this slot", TONE_DIM, -1 },
        { "Rename", NULL, TONE_DIM, -1 },
        { "Delete", NULL, TONE_DANGER, -1 },
    };
    int r = ui_menu(title, s->when[0] ? s->when : e->game, items, 4, 0, save_panel, sc);
    if (r == 0) slot_restore(e, n, s);
    else if (r == 1) slot_store(e, n, s);
    else if (r == 2) {
        char typed[SLOT_NAME * 2];
        if (ui_keyboard("Rename this slot", s->name, typed, sizeof(typed)) && slot_rename(e, n, typed) != 0)
            ui_message("Rename failed", "%s", fs_error());
    } else if (r == 3) {
        if (ui_confirm("Delete this slot?", "Delete", "Delete slot %d, \"%s\"? This can't be undone.", n, s->name) &&
            slot_delete(e, n) != 0)
            ui_message("Delete failed", "%s", fs_error());
    }
}

static void action_slots(const SaveEntry *e, SaveCtx *sc)
{
    int start = 0;
    while (!g_quit) {
        Slot sl[SLOT_MAX];
        char labels[SLOT_MAX][SLOT_NAME + 16];
        UiItem items[SLOT_MAX];
        slots_list(e, sl);
        for (int i = 0; i < SLOT_MAX; i++) {
            if (sl[i].used) snprintf(labels[i], sizeof(labels[i]), "%d. %s", i + 1, sl[i].name);
            else snprintf(labels[i], sizeof(labels[i]), "%d. Empty", i + 1);
            items[i] = (UiItem){ labels[i], sl[i].used ? (sl[i].when[0] ? sl[i].when : NULL) : "Save here",
                                 sl[i].used ? TONE_ACCENT : TONE_DIM, -1 };
        }
        int r = ui_menu("Save slots", e->game, items, SLOT_MAX, start, save_panel, sc);
        if (r < 0) return;
        start = r;
        if (sl[r].used) slot_options(e, sc, r + 1, &sl[r]);
        else slot_store(e, r + 1, &sl[r]);
    }
}

static void action_splat2_info(const SaveEntry *e)
{
    if (plat_mount_save(e, true) != 0) {
        ui_message("Can't open this save", "%s", fs_error());
        return;
    }
    char path[PATH_LEN], text[1024];
    struct stat st;
    u8 *buf = NULL;
    text[0] = '\0';
    if (!path_join(path, sizeof(path), plat_save_root(), DEFAULT_FILE) || stat(path, &st) != 0) {
        snprintf(text, sizeof(text), "This save has no " DEFAULT_FILE ".");
    } else if (st.st_size <= 0 || (u64)st.st_size > SPLAT_INFO_MAX || !(buf = malloc((size_t)st.st_size))) {
        snprintf(text, sizeof(text), DEFAULT_FILE " has an unexpected size (%lld bytes).", (long long)st.st_size);
    } else {
        FILE *f = fopen(path, "rb");
        size_t got = f ? fread(buf, 1, (size_t)st.st_size, f) : 0;
        if (f) fclose(f);
        Splat2Info info;
        if (got != (size_t)st.st_size) snprintf(text, sizeof(text), "Couldn't read " DEFAULT_FILE ".");
        else if (!splat2_parse(buf, got, &info)) snprintf(text, sizeof(text), DEFAULT_FILE " is too small to be a Splatoon 2 save.");
        else splat2_describe(&info, text, sizeof(text));
    }
    free(buf);
    plat_unmount_save();
    ui_message("Splatoon 2 save info", "%s", text);
}

/* ---------- save downloader (NX_Saves on GitHub) ---------- */

static const char *const GH_LIST_HEADERS[] = {
    "User-Agent: Savequill/" APP_VERSION, "Accept: application/vnd.github+json",
    "X-GitHub-Api-Version: 2022-11-28", NULL,
};
static const char *const GH_RAW_HEADERS[] = { "User-Agent: Savequill/" APP_VERSION, NULL };

typedef struct {
    const char *what;
    u64 total;   /* known size, or 0 */
    u32 last;
} DlProg;

static bool dl_progress(void *ud, u64 done, u64 total)
{
    DlProg *p = ud;
    if (p->total) total = p->total;
    u32 now = SDL_GetTicks();
    if (p->last && now - p->last < 50 && !(total && done >= total)) return true;
    p->last = now ? now : 1;
    char m[200];
    if (total) snprintf(m, sizeof(m), "%s  %.1f of %.1f MB", p->what, done / 1048576.0, total / 1048576.0);
    else snprintf(m, sizeof(m), "%s  %.1f MB", p->what, done / 1048576.0);
    return ui_progress(m, total ? (double)done / (double)total : -1.0);
}

static void size_text(u64 n, char *out, size_t outsz)
{
    if (n >= 1048576) snprintf(out, outsz, "%.1f MB", n / 1048576.0);
    else if (n >= 1024) snprintf(out, outsz, "%llu KB", (unsigned long long)((n + 1023) / 1024));
    else snprintf(out, outsz, "%llu bytes", (unsigned long long)n);
}

/* A day as YYYY-MM-DD. */
static void date_text(long long t, char *out, size_t outsz)
{
    time_t tt = (time_t)t;
    struct tm *tm = localtime(&tt);
    if (!tm || !strftime(out, outsz, "%Y-%m-%d", tm)) snprintf(out, outsz, "an unknown day");
}

/* Why a transfer failed, in words. Returns false if the user cancelled (nothing to say). */
static bool net_why(const NetResult *r, char *out, size_t outsz)
{
    if (r->cancelled) return false;
    if (r->offline) snprintf(out, outsz, "The console isn't connected to the internet. Connect it in System Settings, then try again.");
    else if ((r->status == 403 || r->status == 429) && r->rate_left == 0) {
        long long mins = r->rate_reset > 0 ? (r->rate_reset - (long long)time(NULL) + 59) / 60 : 60;
        if (mins < 1) mins = 1;
        if (mins > 60) mins = 60;
        snprintf(out, outsz, "GitHub allows 60 requests an hour from one internet connection, and they're used up. Try again in about %lld minute%s.",
                 mins, mins == 1 ? "" : "s");
    } else if (r->too_big) snprintf(out, outsz, "GitHub's answer was bigger than expected, so it was stopped.");
    else if (r->status && r->status != 200) snprintf(out, outsz, "GitHub answered with error %ld.", r->status);
    else snprintf(out, outsz, "%s", r->error[0] ? r->error : "The download failed.");
    return true;
}

static bool dl_paths(char *dir, size_t dsz, const char *name, char *out, size_t osz)
{
    return path_join(dir, dsz, plat_app_dir(), "downloads") && fs_mkdirs(dir) == 0 && path_join(out, osz, dir, name);
}

/* Fetches the save list from GitHub. Returns 0, -1 with why set, or -2 if cancelled. */
static int fetch_index(NxsIndex *ix, char *why, size_t whysz)
{
    char dir[PATH_LEN], tmp[PATH_LEN];
    if (!dl_paths(dir, sizeof(dir), "list.json", tmp, sizeof(tmp))) { snprintf(why, whysz, "Can't write to the SD card: %s", fs_error()); return -1; }
    FILE *f = fopen(tmp, "w+b");
    if (!f) { snprintf(why, whysz, "Can't write to the SD card."); return -1; }
    NetResult r;
    DlProg pr = { "Getting the save list...", 0, 0 };
    ui_progress(pr.what, -1.0);
    int rc = plat_http_get(NXS_TREE_URL, GH_LIST_HEADERS, f, NXS_INDEX_MAX, dl_progress, &pr, &r);
    char *buf = NULL;
    long len = 0;
    if (rc == 0 && fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && (u64)len <= NXS_INDEX_MAX &&
        fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)len)) != NULL && fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    remove(tmp);
    if (rc != 0) return net_why(&r, why, whysz) ? -1 : -2;
    if (!buf) { snprintf(why, whysz, "Couldn't read GitHub's answer."); return -1; }
    int pr2 = nxs_parse_tree(buf, (size_t)len, ix, why, whysz);
    free(buf);
    if (pr2 != 0) return -1;
    ix->fetched = (long long)time(NULL);
    char cache[PATH_LEN];
    if (path_join(cache, sizeof(cache), dir, "list.txt")) nxs_cache_write(ix, cache);
    return 0;
}

/* Cached list if it is less than a day old (unless force), else a fresh one. */
static bool load_index(NxsIndex *ix, bool force)
{
    char dir[PATH_LEN], cache[PATH_LEN], why[400];
    bool have_cache = dl_paths(dir, sizeof(dir), "list.txt", cache, sizeof(cache)) && nxs_cache_read(ix, cache) == 0;
    long long now = (long long)time(NULL);
    if (have_cache && !force && now >= ix->fetched && now - ix->fetched < NXS_CACHE_SECS) return true;
    NxsIndex fresh;
    int r = fetch_index(&fresh, why, sizeof(why));
    if (r == 0) {
        if (have_cache) nxs_free(ix);
        *ix = fresh;
        return true;
    }
    if (have_cache) {
        if (r == -1) {
            char when[40];
            date_text(ix->fetched, when, sizeof(when));
            ui_message("Couldn't update the save list", "%s\n\nShowing the list from %s instead.", why, when);
        }
        return true;
    }
    if (r == -1) ui_message("Couldn't get the save list", "%s", why);
    return false;
}

static void remove_tree(const char *dir)
{
    if (fs_is_dir(dir)) {
        fs_delete_contents(dir);
        rmdir(dir);
    }
}

#define DL_ASK_BYTES (200ull * 1024 * 1024)
#define DL_WARN " These saves were shared by other players. Using someone else's save online can get an account banned in some games."

static void drop_zip(const char *zpath, bool keep) { if (!keep) remove(zpath); }

/* Puts the save in a zip (NX_Saves layout or Savequill's own) into e, after asking. dir is a work
 * folder for unpacking. src names where it came from ("download" or "zip from the PC"); warn is added
 * to the questions. keep_zip leaves the zip where it is. */
static void put_in_zip(const SaveEntry *e, const char *zpath, const char *dir, const char *label, const char *src,
                       const char *warn, const char *cant, const char *note, bool keep_zip)
{
    char stage[PATH_LEN], why[400];
    if (!path_join(stage, sizeof(stage), dir, "unpacked")) { drop_zip(zpath, keep_zip); ui_message(cant, "The path is too long."); return; }
    remove_tree(stage);
    why[0] = '\0';
    Zip z;
    int ze = zip_open(&z, zpath);
    if (ze != ZIP_OK) {
        drop_zip(zpath, keep_zip);
        ui_message(cant, "%s", zip_err(ze));
        return;
    }
    NxsPlan plan;
    if (nxs_plan_for(&z, &plan, e->device, why, sizeof(why)) != 0) {
        zip_close(&z);
        drop_zip(zpath, keep_zip);
        ui_message(cant, "%s", why);
        return;
    }
    /* A zip with two or more parts (save slots, profiles...): the player picks all of it or one part. */
    NxsPart parts[NXS_PARTS_MAX];
    int np = nxs_parts(&z, &plan, parts, NXS_PARTS_MAX);
    char part[256] = "";
    bool one_part = false;
    if (np >= 2) {
        int shown = np < NXS_PARTS_MAX ? np : NXS_PARTS_MAX;
        UiItem items[NXS_PARTS_MAX + 1];
        char subs[NXS_PARTS_MAX + 1][48], s1[24];
        size_text(plan.total, s1, sizeof(s1));
        if (np > NXS_PARTS_MAX) snprintf(subs[0], sizeof(subs[0]), "Over %d parts, %s", NXS_PARTS_MAX, s1);
        else snprintf(subs[0], sizeof(subs[0]), "%d parts, %s", np, s1);
        items[0] = (UiItem){ "The whole save", subs[0], TONE_ACCENT, -1 };
        for (int i = 0; i < shown; i++) {
            size_text(parts[i].bytes, s1, sizeof(s1));
            snprintf(subs[i + 1], sizeof(subs[i + 1]), "%d file%s, %s", parts[i].files, parts[i].files == 1 ? "" : "s", s1);
            items[i + 1] = (UiItem){ parts[i].name[0] ? parts[i].name : "Files at the top", subs[i + 1], TONE_DIM, -1 };
        }
        int pick = ui_menu("Pick what to put in", label, items, shown + 1, 0, NULL, NULL);
        if (pick < 0) { nxs_plan_free(&plan); zip_close(&z); drop_zip(zpath, keep_zip); return; }
        if (pick > 0) {
            one_part = true;
            snprintf(part, sizeof(part), "%s", parts[pick - 1].name);
            if (nxs_plan_keep(&z, &plan, part) != 0) {
                nxs_plan_free(&plan); zip_close(&z); drop_zip(zpath, keep_zip);
                ui_message("Can't use this part", "This part has no files in it. Your save wasn't changed.");
                return;
            }
        }
    }
    char total[32];
    size_text(plan.total, total, sizeof(total));
    bool go;
    if (one_part)
        go = ui_confirm("Put in this part?", "Put it in",
                        "Put \"%s\" from the %s into %s for %s?\n\n%d file%s, %s. %s Your current save is "
                        "backed up first, so you can undo this with Restore a backup.%s",
                        part[0] ? part : "the files at the top", src, e->game, e->user, plan.files, plan.files == 1 ? "" : "s", total,
                        part[0] ? "That folder is replaced; the rest of your save stays as it is." :
                                  "Files with the same names are replaced; the rest of your save stays as it is.", warn);
    else
        go = ui_confirm("Replace this save?", "Replace",
                        "Put the save from the %s into %s for %s?\n\n%d file%s, %s.%s Your current save is backed up "
                        "first, so you can undo this with Restore a backup.%s",
                        src, e->game, e->user, plan.files, plan.files == 1 ? "" : "s", total,
                        plan.used_user_dir ? (e->device ? " Only the zip's __device__ folder is used." : " Only the zip's __user__ folder is used.") : "", warn);
    char merged[PATH_LEN] = "";
    if (go) {
        ui_busy("Unpacking...");
        if (fs_mkdirs(stage) != 0 || nxs_unpack(&z, &plan, stage, why, sizeof(why)) != 0) {
            if (!why[0]) snprintf(why, sizeof(why), "%s", fs_error());
            go = false;
            ui_message(cant, "Unpacking failed. Your save wasn't changed.\n\n%s", why);
        }
    }
    if (go && one_part) {
        /* Start from a copy of the current save, then lay the chosen part over it. */
        ui_busy("Copying your save...");
        bool ok = path_join(merged, sizeof(merged), dir, "merged") && (remove_tree(merged), fs_mkdirs(merged) == 0) &&
                  plat_mount_save(e, true) == 0;
        if (ok) {
            ok = fs_copy_tree(plat_save_root(), merged, NULL, 0) == 0;
            plat_unmount_save();
        }
        char old_part[PATH_LEN];
        if (ok && part[0]) {
            ok = path_join(old_part, sizeof(old_part), merged, part);
            if (ok && fs_is_dir(old_part)) remove_tree(old_part);
            else if (ok) remove(old_part);   /* a file with the folder's name */
        }
        if (ok) ok = fs_copy_tree(stage, merged, NULL, 0) == 0;
        if (!ok) {
            go = false;
            ui_message(cant, "Couldn't combine it with your save. Your save wasn't changed.\n\n%s", fs_error());
        }
    }
    nxs_plan_free(&plan);
    zip_close(&z);
    drop_zip(zpath, keep_zip);
    if (go) {
        if (plat_mount_save(e, false) == 0) {
            ui_busy("Replacing the save...");
            char safety[PATH_LEN] = "", what[HIST_WHAT];
            if (one_part) snprintf(what, sizeof(what), "Put in \"%.100s\" from a %.30s", part[0] ? part : "the files at the top", src);
            else snprintf(what, sizeof(what), "Put in a save from a %.30s", src);
            int rr = restore_logged(e, one_part ? merged : stage, safety, sizeof(safety), note, what);
            if (rr == 0)
                ui_message("Save replaced", "The save from the %s is in place. Your save from before was backed up to:\n%s", src, safety);
            else if (rr == BACKUP_ROLLED_BACK)
                ui_message("Replacing failed", "%s\n\nYour save from before was put back, so nothing changed. "
                           "A copy of it is also in:\n%s", fs_error(), safety);
            else if (safety[0])
                ui_message("Replacing failed", "%s\n\nThe save may be incomplete. Your save from before is in:\n%s\n\n"
                           "Get it back with Restore a backup.", fs_error(), safety);
            else
                ui_message("Replacing failed", "Nothing was changed.\n\n%s", fs_error());
            plat_unmount_save();
        } else {
            ui_message("Can't open this save", "%s", fs_error());
        }
    }
    remove_tree(stage);
    if (merged[0]) remove_tree(merged);
}

static void download_one(const SaveEntry *e, const NxsEntry *ent)
{
    char label[200], sz[32], url[2048], dir[PATH_LEN], zpath[PATH_LEN], stage[PATH_LEN], why[400];
    nxs_label(ent->name, label, sizeof(label));
    size_text(ent->size, sz, sizeof(sz));
    /* No question first for normal sizes: nothing changes until the player confirms after the download. */
    if (ent->size > DL_ASK_BYTES) {
        const char *const b[] = { "Cancel", "Download" };
        char body[300];
        snprintf(body, sizeof(body), "This download is big (%s). It may take a while and needs that much free space "
                 "on the SD card.", sz);
        if (ui_dialog(label, body, b, 2, 1) != 1) return;
    }
    if (!nxs_raw_url(ent, url, sizeof(url)) || !dl_paths(dir, sizeof(dir), "download.zip", zpath, sizeof(zpath)) ||
        !path_join(stage, sizeof(stage), dir, "unpacked")) {
        ui_message("Can't download", "Can't prepare the download folder on the SD card. %s", fs_error());
        return;
    }
    remove(zpath);
    remove_tree(stage);
    FILE *f = fopen(zpath, "wb");
    if (!f) { ui_message("Can't download", "Can't write to the SD card."); return; }
    NetResult r;
    DlProg pr = { "Downloading...", ent->size, 0 };
    ui_progress(pr.what, 0.0);
    int rc = plat_http_get(url, GH_RAW_HEADERS, f, ent->size, dl_progress, &pr, &r);
    if (fclose(f) != 0 && rc == 0) { rc = -1; snprintf(r.error, sizeof(r.error), "Couldn't finish writing to the SD card."); }
    if (rc != 0) {
        remove(zpath);
        if (net_why(&r, why, sizeof(why))) ui_message("Download failed", "%s", why);
        return;
    }
    ui_busy("Checking the download...");
    if (!nxs_check_file(zpath, ent, why, sizeof(why))) {
        remove(zpath);
        ui_message("Download failed", "%s", why);
        return;
    }
    put_in_zip(e, zpath, dir, label, "download", DL_WARN, "Can't use this download", "Before putting in a downloaded save", false);
}

static int count_downloads(const NxsIndex *ix, u64 app_id)
{
    int n = 0;
    for (int i = 0; i < ix->count; i++)
        if (nxs_name_has_title(ix->e[i].name, app_id)) n++;
    return n;
}

/* Every NX_Saves download for one save. Returns false if the list was lost (a refresh failed with no cache). */
static bool download_list(const SaveEntry *e, NxsIndex *ix)
{
    int sel = 1;
    while (!g_quit) {
        int n = count_downloads(ix, e->app_id);
        UiItem *items = calloc((size_t)n + 1, sizeof(*items));
        int *map = calloc((size_t)n + 1, sizeof(int));
        char (*labels)[160] = calloc((size_t)n + 1, sizeof(*labels));
        char (*sizes)[24] = calloc((size_t)n + 1, sizeof(*sizes));
        if (!items || !map || !labels || !sizes) {
            free(items); free(map); free(labels); free(sizes);
            ui_message("Out of memory", "Couldn't show the save list.");
            return true;
        }
        { char d[16]; date_text(ix->fetched, d, sizeof(d)); snprintf(sizes[0], sizeof(sizes[0]), "Updated %s", d); }
        items[0] = (UiItem){ "Refresh the list", sizes[0], TONE_DIM, -1 };
        int k = 1;
        for (int i = 0; i < ix->count && k <= n; i++) {
            if (!nxs_name_has_title(ix->e[i].name, e->app_id)) continue;
            nxs_label(ix->e[i].name, labels[k], sizeof(labels[k]));
            size_text(ix->e[i].size, sizes[k], sizeof(sizes[k]));
            items[k] = (UiItem){ labels[k], sizes[k], TONE_DIM, -1 };
            map[k++] = i;
        }
        int r;
        if (n == 0) {
            const char *const b[] = { "OK", "Refresh the list" };
            char body[300];
            snprintf(body, sizeof(body), "The NX_Saves collection has no saves for this game (title ID %016llX).",
                     (unsigned long long)e->app_id);
            r = ui_dialog("No saves for this game", body, b, 2, 0) == 1 ? 0 : -1;
        } else {
            char sub[300];
            snprintf(sub, sizeof(sub), "%s  |  %s", e->game, e->user);
            r = ui_menu("Download a save", sub, items, k, sel < k ? sel : 1, NULL, NULL);
        }
        if (r > 0) {
            sel = r;
            NxsEntry ent = ix->e[map[r]];   /* copy: the list may be refreshed later */
            download_one(e, &ent);
        }
        free(items); free(map); free(labels); free(sizes);
        if (r < 0) return true;
        if (r == 0) {
            NxsIndex fresh;
            nxs_free(ix);
            if (!load_index(&fresh, true)) { memset(ix, 0, sizeof(*ix)); return false; }
            *ix = fresh;
        }
    }
    return true;
}

static void action_download(const SaveEntry *e)
{
    NxsIndex ix;
    if (!load_index(&ix, false)) return;
    if (download_list(e, &ix)) nxs_free(&ix);
}

/* Download saves: a tile with the icon of every game on the Switch; games with downloads come first. */
static void download_screen(SaveEntry *saves, int count)
{
    NxsIndex ix;
    if (!load_index(&ix, false)) return;
    int *order = calloc((size_t)(count > 0 ? count : 1), sizeof(int));
    int *num = calloc((size_t)(count > 0 ? count : 1), sizeof(int));
    UiItem *items = calloc((size_t)(count > 0 ? count : 1), sizeof(*items));
    char (*vals)[96] = calloc((size_t)(count > 0 ? count : 1), sizeof(*vals));
    if (!order || !num || !items || !vals) {
        ui_message("Out of memory", "Couldn't show the games.");
        free(order); free(num); free(items); free(vals);
        nxs_free(&ix);
        return;
    }
    int sel = 0, sel_entry = -1;
    bool have = true;
    while (!g_quit && have) {
        int k = 0, with = 0;
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < count; i++) {
                int n = count_downloads(&ix, saves[i].app_id);
                if ((n > 0) != (pass == 0)) continue;
                num[k] = n;
                order[k++] = i;
                if (n > 0) with++;
            }
        for (int j = 0; j < k; j++) {
            const SaveEntry *e = &saves[order[j]];
            if (num[j] > 0) snprintf(vals[j], sizeof(vals[j]), "%s  |  %d save%s", e->user, num[j], num[j] == 1 ? "" : "s");
            else snprintf(vals[j], sizeof(vals[j]), "%s  |  None", e->user);
            items[j] = (UiItem){ e->game, vals[j], num[j] > 0 ? TONE_ACCENT : TONE_DIM, e->icon >= 0 ? e->icon : UI_ICON_LETTER };
            if (order[j] == sel_entry) sel = j;
        }
        char sub[80];
        snprintf(sub, sizeof(sub), "%d of %d game%s %s saves", with, k, k == 1 ? "" : "s", with == 1 ? "has" : "have");
        int r = ui_grid("Download saves", sub, items, k, sel, "Refresh", "No game saves found on this Switch.");
        if (r == UI_GRID_X) {
            NxsIndex fresh;
            nxs_free(&ix);
            if (!load_index(&fresh, true)) { have = false; break; }
            ix = fresh;
        } else if (r >= 0 && r < k) {
            sel = r;
            sel_entry = order[r];
            have = download_list(&saves[order[r]], &ix);
        } else {
            break;
        }
    }
    if (have) nxs_free(&ix);
    free(order); free(num); free(items); free(vals);
}

/* Progress while packing a save into a zip. */
static bool share_progress(void *ud, u64 done, u64 total)
{
    u32 *last = ud, now = SDL_GetTicks();
    if (*last && now - *last < 60 && done < total) return true;
    *last = now ? now : 1;
    char m[120];
    snprintf(m, sizeof(m), "Packing the save...  %.1f of %.1f MB", done / 1048576.0, total / 1048576.0);
    return ui_progress(m, total ? (double)done / (double)total : -1.0);
}

#define PC_WARN " If the save came from someone else, using it online can get an account banned in some games."

/* Lists the zips that came from the PC: put one into e, or delete it. */
static void put_from_pc(const SaveEntry *e)
{
    static XfFile files[XF_MAX_FILES];
    int sel = 0;
    while (!g_quit) {
        int n = xf_list(XF_IN, files, XF_MAX_FILES);
        if (n == 0) {
            ui_message("Nothing from the PC yet", "Connect by USB cable or Wi-Fi, then copy a save zip from the PC into "
                       "the To Switch folder. It shows up here.");
            return;
        }
        UiItem *items = calloc((size_t)n, sizeof(*items));
        char (*subs)[64] = calloc((size_t)n, sizeof(*subs));
        if (!items || !subs) { free(items); free(subs); ui_message("Out of memory", "Couldn't list the zips."); return; }
        for (int i = 0; i < n; i++) {
            char sz[32], when[24] = "";
            struct tm tmv;
            size_text(files[i].size, sz, sizeof(sz));
            if (localtime_r(&files[i].mtime, &tmv)) strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &tmv);
            snprintf(subs[i], sizeof(subs[i]), "%s, %s", sz, when);
            items[i] = (UiItem){ files[i].name, subs[i], i == 0 ? TONE_ACCENT : TONE_DIM, -1 };
        }
        int r = ui_menu("From the PC", "Pick a zip, newest first", items, n, sel < n ? sel : 0, NULL, NULL);
        free(items);
        free(subs);
        if (r < 0 || r >= n) return;
        sel = r;
        char name[XF_NAME];
        xf_copy_name(name, files[r].name);
        UiItem opts[2] = { { "Put it in this game", e->game, TONE_ACCENT, -1 }, { "Delete it", NULL, TONE_DANGER, -1 } };
        int o = ui_menu(name, "From the PC", opts, 2, 0, NULL, NULL);
        if (o == 1) {
            if (ui_confirm("Delete this zip?", "Delete", "Delete %s from the To Switch folder? Your saves aren't changed.", name) &&
                xf_delete(XF_IN, name) != 0)
                ui_message("Couldn't delete it", "%s", fs_error());
        } else if (o == 0) {
            char zpath[PATH_LEN], work[PATH_LEN], base[PATH_LEN];
            if (!xf_path(XF_IN, name, zpath, sizeof(zpath)) || !path_join(base, sizeof(base), plat_app_dir(), "transfer") ||
                !path_join(work, sizeof(work), base, "work") || fs_mkdirs(work) != 0) {
                ui_message("Can't use this zip", "Can't prepare a work folder on the SD card. %s", fs_error());
                continue;
            }
            put_in_zip(e, zpath, work, name, "zip from the PC", PC_WARN, "Can't use this zip",
                       "Before putting in a save from the PC", true);
            remove_tree(work);
        }
    }
}

/* ---------- Send to PC ---------- */

/* Packs a copy of e's save into dir as "Game - User - YYYYMMDD-HHMMSS.zip". path gets the zip's path.
 * 0, -1 (message in r->error) or -2 when cancelled. Nothing is left behind on failure. */
static int pack_save(const SaveEntry *e, const char *dir, char *path, size_t psz, ZipwResult *r)
{
    char game[80], user[48], stamp[32], fname[200];
    memset(r, 0, sizeof(*r));
    time_t t = time(NULL);
    struct tm tmv;
    if (t == (time_t)-1 || !localtime_r(&t, &tmv) || !strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tmv))
        snprintf(stamp, sizeof(stamp), "%lld", (long long)t);
    zipw_safe_name(e->game, game, sizeof(game));
    zipw_safe_name(e->device ? "every user" : e->user, user, sizeof(user));
    /* Two zips in the same second get " (2)", " (3)"... */
    for (int i = 1; i < 100; i++) {
        if (i == 1) snprintf(fname, sizeof(fname), "%s - %s - %s.zip", game, user, stamp);
        else snprintf(fname, sizeof(fname), "%s - %s - %s (%d).zip", game, user, stamp, i);
        if (!path_join(path, psz, dir, fname)) { snprintf(r->error, sizeof(r->error), "The path is too long."); return -1; }
        if (access(path, F_OK) != 0) break;
    }
    if (fs_mkdirs(dir) != 0) { snprintf(r->error, sizeof(r->error), "Can't make %s: %s", dir, fs_error()); return -1; }
    if (plat_mount_save(e, true) != 0) { snprintf(r->error, sizeof(r->error), "%s", fs_error()); return -1; }
    u32 last = 0;
    int rc = zipw_dir(plat_save_root(), path, share_progress, &last, r);
    plat_unmount_save();
    return rc == 0 ? 0 : r->cancelled ? -2 : -1;
}

typedef struct {
    SDL_mutex *mx;
    int state;              /* XE_WAITING, XE_CONNECTED or XE_STOPPED */
    char lines[5][200];     /* newest last */
    int nlines;
    char prog[200];
    double frac;            /* < 0: no progress bar */
    int received;
} XfView;

static void xf_line(XfView *v, const char *fmt, const char *text)
{
    if (v->nlines == 5) { memmove(v->lines[0], v->lines[1], sizeof(v->lines[0]) * 4); v->nlines = 4; }
    snprintf(v->lines[v->nlines++], sizeof(v->lines[0]), fmt, text ? text : "");
}

static void xf_event(void *ud, int ev, const char *text, u64 done, u64 total)
{
    XfView *v = ud;
    SDL_LockMutex(v->mx);
    switch (ev) {
        case XE_WAITING: case XE_CONNECTED: case XE_STOPPED: v->state = ev; break;
        case XE_SENDING: case XE_RECEIVING:
            snprintf(v->prog, sizeof(v->prog), "%s %s  %.1f of %.1f MB", ev == XE_SENDING ? "Sending" : "Getting",
                     text ? text : "", done / 1048576.0, total / 1048576.0);
            v->frac = total ? (double)done / (double)total : -1.0;
            break;
        case XE_SENT: v->prog[0] = '\0'; v->frac = -1; xf_line(v, "Sent %s to the PC.", text); break;
        case XE_RECEIVED: v->prog[0] = '\0'; v->frac = -1; v->received++; xf_line(v, "Got %s from the PC.", text); break;
        default: v->prog[0] = '\0'; v->frac = -1; xf_line(v, "%s", text); break;
    }
    SDL_UnlockMutex(v->mx);
}

typedef struct { MtpIo io; XfView *v; } UsbCtx;
static int usb_rd(void *ud, void *buf, size_t max)
{
    UsbCtx *c = ud;
    int n = plat_usb_read(buf, max);
    if (n >= 0) c->io.packet = plat_usb_packet();
    return n;
}
static int usb_wr(void *ud, const void *buf, size_t n) { (void)ud; return plat_usb_write(buf, n); }
static void usb_ev(void *ud, int ev, const char *text, u64 done, u64 total) { xf_event(((UsbCtx *)ud)->v, ev, text, done, total); }
static int usb_thread(void *p) { return mtp_serve(&((UsbCtx *)p)->io); }

/* The screen shown while the PC can reach the Switch. Everything stops when it closes. */
/* Returns false when it couldn't connect at all. */
static bool transfer_screen(const SaveEntry *e, bool wifi, const char *packed)
{
    char why[300], ip[48] = "";
    XfView v;
    memset(&v, 0, sizeof(v));
    v.frac = -1;
    v.state = XE_WAITING;
    if (!(v.mx = SDL_CreateMutex())) { ui_message("Couldn't connect", "Out of memory."); return false; }
    WebServer *web = NULL;
    SDL_Thread *th = NULL;
    UsbCtx uc = { { NULL, usb_rd, usb_wr, 512, usb_ev }, &v };
    uc.io.ud = &uc;
    if (wifi) {
        if (!plat_lan_start(ip, sizeof(ip), why, sizeof(why)) || !(web = web_start(ip, xf_event, &v, why, sizeof(why)))) {
            SDL_DestroyMutex(v.mx);
            ui_message("Couldn't start Wi-Fi", "%s", why);
            return false;
        }
    } else {
        if (!plat_usb_start(why, sizeof(why))) { SDL_DestroyMutex(v.mx); ui_message("Couldn't start USB", "%s", why); return false; }
        th = SDL_CreateThread(usb_thread, "mtp", &uc);
        if (!th) { plat_usb_stop(); SDL_DestroyMutex(v.mx); ui_message("Couldn't start USB", "Couldn't start."); return false; }
    }
    plat_keep_awake(true);
    char addr[96] = "", code[8] = "";
    if (web) {
        snprintf(addr, sizeof(addr), "http://%s:%d", ip, web_port(web));
        snprintf(code, sizeof(code), "%s", web_code(web));
    }
    static const Hint hints[] = { { BTN_B, "Stop" } };
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, 1, &in);
        if (in.down & (BTN_B | BTN_PLUS)) { ui_end(); break; }
        ui_topbar("Send to PC", wifi ? "Wi-Fi" : "USB cable");
        int x = 80, y = TOPBAR_H + 30, w = SCREEN_W - 160;
        skin_panel(x, y, w, BOTTOM_Y - y - 24);
        int tx = x + 40, tw = w - 80, ty = y + 30;
        if (wifi) {
            ty += gfx_text_wrap(FONT_NORMAL, "On a PC on the same network, open a web browser and go to:", tx, ty, tw, T.text, true) + 8;
            gfx_text(FONT_TITLE, addr, tx, ty, T.accent, ALIGN_LEFT);
            ty += 64;
            gfx_text(FONT_NORMAL, "Then type this code:", tx, ty, T.text, ALIGN_LEFT);
            gfx_text(FONT_TITLE, code, tx + gfx_text_width(FONT_NORMAL, "Then type this code:") + 24, ty - 12, T.accent, ALIGN_LEFT);
            ty += 64;
        } else {
            ty += gfx_text_wrap(FONT_NORMAL, "Plug the Switch into a PC with a USB cable. It shows up in File Explorer as Savequill, "
                                "with two folders: From Switch has the zip of this save, and To Switch is where you put a save zip "
                                "from the PC.", tx, ty, tw, T.text, true) + 16;
        }
        SDL_LockMutex(v.mx);
        bool ended = (web && web_ended(web)) || v.state == XE_STOPPED;
        const char *st = ended ? "Stopped. Press B to go back." : v.state == XE_CONNECTED ? "Connected." : "Waiting for the PC...";
        gfx_text(FONT_NORMAL, st, tx, ty, ended ? T.danger : v.state == XE_CONNECTED ? T.ok : T.text_dim, ALIGN_LEFT);
        ty += 44;
        if (packed && packed[0]) {
            char m[PATH_LEN + 32];
            snprintf(m, sizeof(m), "Ready for the PC: %s", packed);
            gfx_text_fit(FONT_SMALL, m, tx, ty, tw, T.text_dim, ALIGN_LEFT);
            ty += 34;
        }
        if (v.prog[0]) {
            gfx_text_fit(FONT_SMALL, v.prog, tx, ty, tw, T.text, ALIGN_LEFT);
            ty += 30;
            gfx_rrect(tx, ty, tw, 12, 6, T.line);
            if (v.frac >= 0) { int fw = (int)(tw * (v.frac > 1 ? 1 : v.frac)); if (fw >= 12) gfx_rrect(tx, ty, fw, 12, 6, T.accent); }
            ty += 26;
        }
        for (int i = 0; i < v.nlines; i++, ty += 32) gfx_text_fit(FONT_SMALL, v.lines[i], tx, ty, tw, T.text_dim, ALIGN_LEFT);
        SDL_UnlockMutex(v.mx);
        ui_hints_draw(hints, 1);
        ui_end();
    }
    ui_busy("Stopping...");
    if (web) web_stop(web);
    if (th) { plat_usb_cancel(); SDL_WaitThread(th, NULL); plat_usb_stop(); }
    plat_keep_awake(false);
    int got = v.received;
    SDL_DestroyMutex(v.mx);
    if (got > 0 && !g_quit &&
        ui_confirm("Put in a save from the PC?", "Choose", "%d zip%s came from the PC. Choose one to put into %s now?",
                   got, got == 1 ? "" : "s", e->game))
        put_from_pc(e);
    return true;
}

/* Send to PC: a copy of this save goes to the PC, and save zips can come back from it. */
static void action_send_pc(const SaveEntry *e)
{
    static XfFile files[XF_MAX_FILES];
    int sel = 0;
    while (!g_quit) {
        int n = xf_list(XF_IN, files, XF_MAX_FILES);
        char cnt[32];
        if (n) snprintf(cnt, sizeof(cnt), "%d zip%s", n, n == 1 ? "" : "s");
        else snprintf(cnt, sizeof(cnt), "None yet");
        UiItem items[3] = {
            { "Connect by USB cable", "Like a phone", TONE_ACCENT, -1 },
            { "Connect by Wi-Fi", "In a web browser", TONE_DIM, -1 },
            { "Put in a save from the PC", cnt, TONE_DIM, -1 },
        };
        int r = ui_menu("Send to PC", e->game, items, 3, sel, NULL, NULL);
        if (r < 0) return;
        sel = r;
        if (r == 2) { put_from_pc(e); continue; }
        char dir[PATH_LEN], path[PATH_LEN] = "", packed[PATH_LEN] = "";
        ZipwResult zr;
        if (!xf_dir(XF_OUT, dir, sizeof(dir))) { ui_message("Couldn't pack the save", "Can't make the From Switch folder. %s", fs_error()); continue; }
        int pr = pack_save(e, dir, path, sizeof(path), &zr);
        if (pr == -2) continue;
        if (pr != 0) { ui_message("Couldn't pack the save", "%s\n\nNothing was left on the SD card.", zr.error); continue; }
        const char *slash = strrchr(path, '/');
        snprintf(packed, sizeof(packed), "%s", slash ? slash + 1 : path);
        if (!transfer_screen(e, r == 1, packed)) remove(path); /* don't leave a zip from a failed connect */
    }
}

/* ---------- edit history and favourites ---------- */

static void history_when(long long t, char *out, size_t outsz)
{
    time_t tt = (time_t)t;
    struct tm tmv;
    if (t <= 0 || !localtime_r(&tt, &tmv) || !strftime(out, outsz, "%Y-%m-%d  %H:%M", &tmv)) snprintf(out, outsz, "?");
}

/* Undoes one change: puts back the backup made just before it. */
static void history_undo(const SaveEntry *e, const HistEntry *h)
{
    char base[PATH_LEN], path[PATH_LEN], when[40];
    history_when(h->when, when, sizeof(when));
    if (!h->backup[0]) {
        ui_message("Can't undo this", "No backup was made before this change, because backups before saving were turned off "
                   "in Settings.");
        return;
    }
    if (!backup_dir_for(e, base, sizeof(base)) || !path_join(path, sizeof(path), base, h->backup) || !fs_is_dir(path)) {
        ui_message("Can't undo this", "The backup from before this change isn't there any more. It may have been deleted, "
                   "or cleared by the Backups to keep setting.");
        return;
    }
    char label[48];
    pretty_backup_name(h->backup, label, sizeof(label));
    if (!ui_confirm("Undo this change?", "Undo",
                    "Put back the save as it was before \"%s\" (%s)? This uses the backup from %s, so anything changed "
                    "after that is undone too. The current save is backed up first, so you can redo it with Restore a backup.",
                    h->what, when, label))
        return;
    if (plat_mount_save(e, false) != 0) {
        ui_message("Can't open this save", "%s\n\nIf the game is running, close it first (Home button, then X).", fs_error());
        return;
    }
    ui_busy("Undoing...");
    char safety[PATH_LEN] = "", what[HIST_WHAT];
    snprintf(what, sizeof(what), "Undid: %.146s", h->what);
    int rr = restore_logged(e, path, safety, sizeof(safety), "Before undoing a change", what);
    if (rr == 0)
        ui_message("Undone", "The save is back as it was before \"%s\". The save from before the undo was backed up to:\n%s",
                   h->what, safety);
    else if (rr == BACKUP_ROLLED_BACK)
        ui_message("Undo failed", "%s\n\nYour save from before was put back, so nothing changed.", fs_error());
    else if (safety[0])
        ui_message("Undo failed", "%s\n\nThe save may be incomplete. The save from before is in:\n%s", fs_error(), safety);
    else
        ui_message("Undo failed", "Nothing was changed.\n\n%s", fs_error());
    plat_unmount_save();
}

static void action_history(const SaveEntry *e, SaveCtx *sc)
{
    HistEntry *h = calloc(HIST_KEEP, sizeof(*h));
    if (!h) { ui_message("Out of memory", "Can't show the edit history."); return; }
    int sel = 0;
    while (!g_quit) {
        int n = history_list(e, h, HIST_KEEP);
        if (n < 0) { ui_message("Can't read the edit history", "%s", fs_error()); break; }
        if (n == 0) {
            ui_message("No changes yet", "Changes made to this save with " APP_NAME " show up here, newest first, each with a way "
                       "to undo it.");
            break;
        }
        UiItem items[HIST_KEEP];
        char whens[HIST_KEEP][40];
        for (int i = 0; i < n; i++) {
            history_when(h[i].when, whens[i], sizeof(whens[i]));
            items[i] = (UiItem){ h[i].what, whens[i], i == 0 ? TONE_ACCENT : TONE_DIM, -1 };
        }
        int r = ui_menu("Edit history", e->game, items, n, sel < n ? sel : 0, save_panel, sc);
        if (r < 0 || r >= n) break;
        sel = r;
        history_undo(e, &h[r]);
    }
    free(h);
}

static void action_favourite(const SaveEntry *e)
{
    bool was = favs_has(e->app_id);
    if (favs_toggle(e->app_id) != 0) { ui_message("Couldn't change favourites", "%s", fs_error()); return; }
    ui_message(was ? "Removed from favourites" : "Added to favourites",
               was ? "%s is no longer shown first." : "%s is now shown first on the home screen and in the list of saves.", e->game);
}

enum { A_COLLECT, A_EDIT, A_PICK, A_INFO, A_BACKUP, A_BACKUPS, A_SLOTS, A_DOWNLOAD, A_SENDPC, A_HISTORY, A_FAV, A_START };

/* Closes the app and has the system start the game. */
static void action_start_game(const SaveEntry *e)
{
    if (!ui_confirm("Start the game?", "Start", "%s starts, and " APP_NAME " closes.", e->game)) return;
    char why[200];
    if (!plat_launch_game(e->app_id, why, sizeof(why))) { ui_message("Couldn't start the game", "%s", why); return; }
    g_quit = true;
}

static void save_page(const SaveEntry *e)
{
    SaveCtx sc = { e, game_kind(e->app_id, e->game) };
    int sel = 0;
    while (!g_quit) {
        UiItem items[13];
        int ids[13], n = 0;
        bool locked = edit_locked(sc.kind);
        if (game_has_collectables(sc.kind)) { items[n] = (UiItem){ "Edit collectables", NULL, TONE_DIM, -1 }; ids[n++] = A_COLLECT; }
        items[n] = (UiItem){ "Restore a backup", "If the game breaks", TONE_ACCENT, -1 };          ids[n++] = A_BACKUPS;
        items[n] = (UiItem){ "Edit " DEFAULT_FILE, locked ? "View only" : NULL, TONE_DANGER, -1 }; ids[n++] = A_EDIT;
        items[n] = (UiItem){ "Pick a file", locked ? "View only" : NULL, TONE_DANGER, -1 };       ids[n++] = A_PICK;
        if (sc.kind == GAME_SPLATOON2) { items[n] = (UiItem){ "Save info", NULL, TONE_DIM, -1 }; ids[n++] = A_INFO; }
        items[n] = (UiItem){ "Back up now", NULL, TONE_DIM, -1 };                                 ids[n++] = A_BACKUP;
        items[n] = (UiItem){ "Save slots", "Keep several saves", TONE_DIM, -1 };                  ids[n++] = A_SLOTS;
        items[n] = (UiItem){ "Download a save", "NX_Saves", TONE_DIM, -1 };                       ids[n++] = A_DOWNLOAD;
        items[n] = (UiItem){ "Send to PC", "USB or Wi-Fi", TONE_DIM, -1 };                       ids[n++] = A_SENDPC;
        items[n] = (UiItem){ "Edit history", "Undo a change", TONE_DIM, -1 };                     ids[n++] = A_HISTORY;
        items[n] = (UiItem){ favs_has(e->app_id) ? "Remove from favourites" : "Add to favourites", "Shown first", TONE_DIM, -1 };
        ids[n++] = A_FAV;
        if (plat_can_launch()) { items[n] = (UiItem){ "Start the game", NULL, TONE_DIM, -1 }; ids[n++] = A_START; }

        int r = ui_menu(e->game, e->user, items, n, sel, save_panel, &sc);
        if (r < 0) return;
        sel = r;
        switch (ids[r]) {
            case A_COLLECT: action_collect(e, sc.kind); break;
            case A_EDIT:    action_edit(e, sc.kind, false); break;
            case A_PICK:    action_edit(e, sc.kind, true); break;
            case A_INFO:    action_splat2_info(e); break;
            case A_BACKUP:  action_backup(e); break;
            case A_BACKUPS: action_backups(e, &sc); break;
            case A_SLOTS:   action_slots(e, &sc); break;
            case A_DOWNLOAD: action_download(e); break;
            case A_SENDPC:  action_send_pc(e); break;
            case A_HISTORY: action_history(e, &sc); break;
            case A_FAV:     action_favourite(e); break;
            case A_START:   action_start_game(e); if (g_quit) return; break;
        }
    }
}

/* ---------- settings ---------- */

static const int MAX_CHOICES[] = { 0, 3, 5, 10, 20 };
enum { S_THEME, S_BACKUP, S_CONFIRM, S_KEEP, S_VIEW, S_ENCRYPTED, S_FOLDER, S_MENUS, S_ITEMS, S_PICS, S_HOME, S_CLOCK, S_SOUNDS, S_LANG, S_UPDATES, S_RESET, S_COUNT };

static void settings_items(UiItem *it, char *keep, size_t keepsz)
{
    if (g_set.max_backups) snprintf(keep, keepsz, "%d", g_set.max_backups);
    else snprintf(keep, keepsz, "All");
    it[S_THEME]     = (UiItem){ "Theme", g_set.dark_theme ? "Dark" : "Light", TONE_ACCENT, -1 };
    it[S_BACKUP]    = (UiItem){ "Back up before saving", g_set.backup_before_write ? "On" : "Off",
                                g_set.backup_before_write ? TONE_ACCENT : TONE_DANGER, -1 };
    it[S_CONFIRM]   = (UiItem){ "Ask before saving", g_set.confirm_writes ? "On" : "Off", TONE_ACCENT, -1 };
    it[S_KEEP]      = (UiItem){ "Backups to keep per game", keep, TONE_ACCENT, -1 };
    it[S_VIEW]      = (UiItem){ "Open files in", g_set.value_view ? "Value view" : "Hex view", TONE_ACCENT, -1 };
    it[S_ENCRYPTED] = (UiItem){ "Allow editing encrypted saves", g_set.allow_encrypted_edit ? "On" : "Off",
                                g_set.allow_encrypted_edit ? TONE_DANGER : TONE_ACCENT, -1 };
    it[S_FOLDER]    = (UiItem){ "Backup folder", g_set.backup_root, TONE_DIM, -1 };
    it[S_MENUS]     = (UiItem){ "Game menus", g_set.game_menus ? "Like the game" : "Simple", TONE_ACCENT, -1 };
    it[S_ITEMS]     = (UiItem){ "Item pages", g_set.item_grid ? "Like the game's menu" : "Always a list", TONE_ACCENT, -1 };
    it[S_PICS]      = (UiItem){ "Item pictures from the game", g_set.item_pictures ? "On" : "Off", TONE_ACCENT, -1 };
    it[S_HOME]      = (UiItem){ "Start on", g_set.home_screen ? "Home screen" : "List of saves", TONE_ACCENT, -1 };
    it[S_CLOCK]     = (UiItem){ "Clock", g_set.clock_24h ? "24-hour" : "12-hour", TONE_ACCENT, -1 };
    it[S_SOUNDS]    = (UiItem){ "Sounds", g_set.sounds ? "On" : "Off", TONE_ACCENT, -1 };
    int li = -1;
    for (int i = 0; i < LANG_COUNT; i++) if (!strcmp(g_set.lang, lang_code(i))) li = i;
    it[S_LANG]      = (UiItem){ "Language", li < 0 ? "Like the console" : lang_name(li), TONE_ACCENT, -1 };
    it[S_UPDATES]   = (UiItem){ "Check for updates", g_set.update_check ? "When it starts" : "Off", TONE_ACCENT, -1 };
    it[S_RESET]     = (UiItem){ "Reset settings", NULL, TONE_DIM, -1 };
}

static void settings_change(int row)
{
    Settings before = g_set;
    switch (row) {
        case S_THEME: g_set.dark_theme = !g_set.dark_theme; break;
        case S_BACKUP:
            if (g_set.backup_before_write &&
                !ui_confirm("Turn off backups?", "Turn off",
                            "Without a backup, a bad edit can't be undone. Restores still back up first."))
                return;
            g_set.backup_before_write = !g_set.backup_before_write;
            break;
        case S_CONFIRM: g_set.confirm_writes = !g_set.confirm_writes; break;
        case S_KEEP: {
            size_t n = sizeof(MAX_CHOICES) / sizeof(*MAX_CHOICES), i = 0;
            while (i < n && MAX_CHOICES[i] != g_set.max_backups) i++;
            g_set.max_backups = MAX_CHOICES[(i + 1) % n];
            break;
        }
        case S_VIEW: g_set.value_view = !g_set.value_view; break;
        case S_MENUS: g_set.game_menus = !g_set.game_menus; break;
        case S_ITEMS: g_set.item_grid = !g_set.item_grid; break;
        case S_PICS: g_set.item_pictures = !g_set.item_pictures; break;
        case S_HOME: g_set.home_screen = !g_set.home_screen; break;
        case S_CLOCK: g_set.clock_24h = !g_set.clock_24h; break;
        case S_SOUNDS: g_set.sounds = !g_set.sounds; break;
        case S_LANG: {
            int li = -1;   /* -1: like the console, then each language in turn */
            for (int i = 0; i < LANG_COUNT; i++) if (!strcmp(g_set.lang, lang_code(i))) li = i;
            li = li + 1 >= LANG_COUNT ? -1 : li + 1;
            snprintf(g_set.lang, sizeof(g_set.lang), "%s", li < 0 ? "auto" : lang_code(li));
            lang_set(g_set.lang);
            break;
        }
        case S_UPDATES: g_set.update_check = !g_set.update_check; break;
        case S_ENCRYPTED:
            if (!g_set.allow_encrypted_edit &&
                !ui_confirm("Allow editing encrypted saves?", "Allow",
                            "Splatoon 2 and 3 saves are encrypted and signed. Changing bytes will almost certainly "
                            "make the game reject or reset the save. Only turn this on to experiment with backups ready.\n\n%s",
                            BAN_WARNING))
                return;
            g_set.allow_encrypted_edit = !g_set.allow_encrypted_edit;
            break;
        case S_FOLDER: {
            char in[BACKUP_ROOT_MAX];
            if (!ui_keyboard("Backup folder on the SD card", g_set.backup_root, in, sizeof(in))) return;
            size_t n = strlen(in);
            while (n > 1 && in[n - 1] == '/') in[--n] = '\0';
            const char *why = settings_check_root(in);
            if (why) { ui_message("Can't use that folder", "%s", why); return; }
            snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s", in);
            ui_message("Backup folder changed", "New backups go to %s.\nOld backups stay where they were.", in);
            break;
        }
        case S_RESET:
            if (!ui_confirm("Reset settings?", "Reset", "All settings go back to their defaults. Backups are not touched."))
                return;
            settings_defaults(&g_set);
            lang_set(g_set.lang);
            break;
    }
    gfx_set_theme(g_set.dark_theme);
    if (settings_save() != 0) {
        ui_message("Couldn't save settings", "%s\n\nThe change applies until you close the app.", fs_error());
    }
    (void)before;
}

/* ---------- about ---------- */

static void draw_about(SDL_Rect a)
{
    int x = a.x + 20, y = a.y + 10, w = a.w - 40;
    gfx_text(FONT_LARGE, APP_NAME " " APP_VERSION, x, y, T.text, ALIGN_LEFT);
    y += 52;
    y += gfx_text_wrap(FONT_NORMAL, APP_CREDIT, x, y, w, T.accent, true) + 14;
    y += gfx_text_wrap(FONT_NORMAL,
                       "Back up, edit and restore your game saves. Edits are written only when you save, "
                       "after a backup of the whole save.", x, y, w, T.text, true) + 18;
    y += gfx_text_wrap(FONT_NORMAL, BAN_WARNING, x, y, w, T.danger, true) + 18;
    y += gfx_text_wrap(FONT_SMALL,
                       "Named editors: Splatoon 2 and 3, Super Mario Odyssey, Mario Kart 8 Deluxe, Breath of the Wild, "
                       "Tears of the Kingdom, Miitopia, Tomodachi Life and Bloons TD 5.", x, y, w, T.text_dim, true) + 18;
    gfx_text_wrap(FONT_SMALL,
                  "Built with libnx and SDL2. Splatoon 2 code from effective-spoon (GPL-3.0), Splatoon 3 format from "
                  "Kalamar (MIT), game reading from nxdumptool by DarkMatterCore (GPL-3.0). Save formats from Marc "
                  "Robledo's savegame-editors, Brionjv's Miitopia editor and ltd-save-editor. Thanks to JKSV and EdiZon.",
                  x, y, w, T.text_dim, true);
}

/* The Download saves side page: what it is, and a row of the first game icons. */
static void draw_download_info(SDL_Rect area, const SaveEntry *saves, int count)
{
    int y = area.y + 20;
    y += gfx_text_wrap(FONT_NORMAL, "Get saves that other players shared in the NX_Saves collection on GitHub.\n\n"
                       "Press A to see every game on this Switch as an icon. Pick one to see all of its saves to download.",
                       area.x + 10, y, area.w - 20, T.text, true) + 30;
    for (int i = 0, x = area.x + 10; i < count && x + 100 <= area.x + area.w; i++, x += 112) {
        UiItem it = { saves[i].game, NULL, TONE_DIM, saves[i].icon >= 0 ? saves[i].icon : UI_ICON_LETTER };
        ui_draw_icon(&it, x, y, 100);
    }
}

/* ---------- main screen ---------- */

enum { CAT_SAVES, CAT_BACKUP_ONLY, CAT_DOWNLOAD, CAT_SETTINGS, CAT_ABOUT, CAT_TOOLS, CAT_COUNT };

/* Games with a named editor (or Luigi's Mansion 3's checksum-fixing editor) go in Saves; every other
 * game is in Backup only, with the same page: backups, restore, the hex editor and downloads. */
static bool has_editor(const SaveEntry *e)
{
    GameKind k = game_kind(e->app_id, e->game);
    return game_has_collectables(k) || k == GAME_LM3;
}

/* ---------- search ---------- */

/* Asks for part of a game's name and returns the save picked from the games that match
 * (one of idx[0..n-1]), or -1. With only one match it is picked straight away. */
static int search_saves(const SaveEntry *saves, const int *idx, int n)
{
    static char last[64];
    char q[64];
    if (n <= 0 || !ui_keyboard("Search for a game", last, q, sizeof(q))) return -1;
    snprintf(last, sizeof(last), "%s", q);
    int *hit = malloc((size_t)n * sizeof(*hit));
    UiItem *items = malloc((size_t)n * sizeof(*items));
    if (!hit || !items) { free(hit); free(items); ui_message("Out of memory", "Can't search."); return -1; }
    int nh = 0;
    for (int i = 0; i < n; i++)
        if (search_match(saves[idx[i]].game, q)) {
            const SaveEntry *e = &saves[idx[i]];
            hit[nh] = idx[i];
            items[nh++] = (UiItem){ e->game, e->user, TONE_DIM, e->icon >= 0 ? e->icon : UI_ICON_LETTER };
        }
    int pick = -1;
    if (nh == 0) {
        char shown[64];
        search_norm(q, shown, sizeof(shown));
        ui_message("No games found", "None of the games here has \"%s\" in its name.", shown[0] ? q : "that");
    } else if (nh == 1) {
        pick = hit[0];
    } else {
        char sub[100];
        snprintf(sub, sizeof(sub), "%d games match \"%.40s\"", nh, q);
        int r = ui_menu("Search", sub, items, nh, 0, NULL, NULL);
        if (r >= 0) pick = hit[r];
    }
    free(hit);
    free(items);
    return pick;
}

/* The list of saves. from_home: opened with the Editor button, so B on the left goes back. It also
 * closes when the "Start on" setting changes, so the other screen can take over. */
static void main_screen(SaveEntry *saves, int count, bool from_home)
{
    static const char *const cats[CAT_COUNT] = { "Saves", "Backup only", "Download saves", "Settings", "About", "Tools" };
    size_t cap = (size_t)(count > 0 ? count : 1);
    UiItem *items = calloc(cap, sizeof(*items)), *bo_items = calloc(cap, sizeof(*bo_items));
    int *ed_ix = calloc(cap, sizeof(int)), *bo_ix = calloc(cap, sizeof(int));
    if (!items || !bo_items || !ed_ix || !bo_ix) {
        free(items); free(bo_items); free(ed_ix); free(bo_ix);
        ui_message("Out of memory", "Can't show the save list.");
        return;
    }
    int ed_n = 0, bo_n = 0;
    /* Favourites first; built again after a save page, where a favourite may have changed. */
#define BUILD_LISTS() do { \
        ed_n = bo_n = 0; \
        for (int i = 0; i < count; i++) { if (has_editor(&saves[i])) ed_ix[ed_n++] = i; else bo_ix[bo_n++] = i; } \
        favs_order(saves, ed_ix, ed_n); \
        favs_order(saves, bo_ix, bo_n); \
        for (int i = 0; i < ed_n; i++) items[i] = (UiItem){ saves[ed_ix[i]].game, saves[ed_ix[i]].user, \
                favs_has(saves[ed_ix[i]].app_id) ? TONE_ACCENT : TONE_DIM, saves[ed_ix[i]].icon >= 0 ? saves[ed_ix[i]].icon : UI_ICON_LETTER }; \
        for (int i = 0; i < bo_n; i++) bo_items[i] = (UiItem){ saves[bo_ix[i]].game, saves[bo_ix[i]].user, \
                favs_has(saves[bo_ix[i]].app_id) ? TONE_ACCENT : TONE_DIM, saves[bo_ix[i]].icon >= 0 ? saves[bo_ix[i]].icon : UI_ICON_LETTER }; \
    } while (0)
    BUILD_LISTS();

    int cat = CAT_SAVES;
    bool in_content = true;
    UiList lists[CAT_COUNT] = { 0 };
    SDL_Rect content = { CONTENT_X, TOPBAR_H + 20, CONTENT_W, BOTTOM_Y - TOPBAR_H - 40 };
    static const Hint side_hints[] = { { BTN_Y, "Search" }, { BTN_A, "OK" }, { BTN_PLUS, "Exit" } };
    static const Hint side_hints_home[] = { { BTN_Y, "Search" }, { BTN_A, "OK" }, { BTN_B, "Home" }, { BTN_PLUS, "Exit" } };
    static const Hint content_hints[] = { { BTN_Y, "Search" }, { BTN_A, "OK" }, { BTN_B, "Back" }, { BTN_PLUS, "Exit" } };
    int *all_ix = calloc(cap, sizeof(int));
    if (!all_ix) {
        free(items); free(bo_items); free(ed_ix); free(bo_ix);
        ui_message("Out of memory", "Can't show the save list.");
        return;
    }
    for (int i = 0; i < count; i++) all_ix[i] = i;

    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        bool open_dl = false, open_tools = false;
        const Hint *hints = in_content ? content_hints : from_home ? side_hints_home : side_hints;
        int nh = in_content || from_home ? 4 : 3;
        ui_hints_input(hints, nh, &in);
        if (in.down & BTN_PLUS) { g_quit = true; ui_end(); break; }
        bool want_search = (in.down & BTN_Y) && count > 0;
        if (want_search) in.down &= ~(u32)BTN_Y;

        UiItem set_items[S_COUNT];
        char keep[16];
        settings_items(set_items, keep, sizeof(keep));
        const UiItem *cur = cat == CAT_SAVES ? items : cat == CAT_BACKUP_ONLY ? bo_items : set_items;
        int cur_n = cat == CAT_SAVES ? ed_n : cat == CAT_BACKUP_ONLY ? bo_n : cat == CAT_SETTINGS ? S_COUNT : 0;

        /* Sidebar: tap a category, or move with the D-pad. */
        for (int i = 0; i < CAT_COUNT; i++) {
            SDL_Rect r = { 30, TOPBAR_H + 30 + i * 74, SIDEBAR_W - 60, 70 };
            if (in.tap && ui_in_rect(in.tap_x, in.tap_y, r)) {
                cat = i;
                in_content = false;
                in.tap = false;
                if (i == CAT_DOWNLOAD) open_dl = true;
                if (i == CAT_TOOLS) open_tools = true;
            }
        }
        if (!in_content) {
            if (in.down & BTN_DOWN && cat < CAT_COUNT - 1) cat++;
            if (in.down & BTN_UP && cat > 0) cat--;
            if (from_home && in.down & (BTN_B | BTN_LEFT)) { ui_end(); break; }
            if (in.down & BTN_A && cat == CAT_DOWNLOAD) open_dl = true;
            else if (in.down & BTN_A && cat == CAT_TOOLS) open_tools = true;
            else if (in.down & (BTN_A | BTN_RIGHT) && cat != CAT_ABOUT && cat != CAT_DOWNLOAD && cat != CAT_TOOLS) { in_content = true; in.down &= ~(u32)BTN_A; }
        } else {
            if (in.down & (BTN_B | BTN_LEFT)) { in_content = false; in.down &= ~(u32)(BTN_B | BTN_LEFT); }
        }

        int activated = -1;
        if (cat != CAT_ABOUT && cat != CAT_DOWNLOAD && cat != CAT_TOOLS) {
            Input li = in;
            if (!in_content) li.down = 0; /* the list only takes buttons when focused */
            activated = ui_list_update(&lists[cat], cur_n, content, &li, in_content);
            if (activated >= 0) in_content = true;
        }

        /* Draw. */
        ui_topbar(APP_NAME, plat_applet_mode() ? "Applet mode" : NULL);
        for (int i = 0; i < CAT_COUNT; i++) {
            int y = TOPBAR_H + 30 + i * 74;
            bool sel = i == cat;
            if (sel && !in_content) gfx_rrect_outline(30, y, SIDEBAR_W - 60, 70, 10, 4, T.accent, T.sel_fill);
            if (sel) gfx_rect(44, y + 16, 5, 38, T.accent);
            gfx_text(FONT_NORMAL, tr(cats[i]), 66, y + (70 - gfx_font_height(FONT_NORMAL)) / 2,
                     sel ? T.accent : T.text, ALIGN_LEFT);
        }
        if (cat == CAT_ABOUT) draw_about(content);
        else if (cat == CAT_DOWNLOAD) draw_download_info(content, saves, count);
        else if (cat == CAT_TOOLS)
            gfx_text_wrap(FONT_NORMAL, tr("Back up every save at once, check saves for damage and look for updates. Press A to open."), content.x + 20, content.y + 40, content.w - 40, T.text_dim, true);
        else {
            if (cat == CAT_SAVES && ed_n == 0)
                gfx_text_wrap(FONT_NORMAL, count ? "None of the games on this Switch has an editor yet. Their saves are under Backup only."
                                                 : "No game saves found.",
                              content.x + 20, content.y + 40, content.w - 40, T.text_dim, true);
            else if (cat == CAT_BACKUP_ONLY && bo_n == 0)
                gfx_text_wrap(FONT_NORMAL, "Every game on this Switch has an editor. Games without one are listed here, "
                              "with backups, restore, the hex editor and downloads.",
                              content.x + 20, content.y + 40, content.w - 40, T.text_dim, true);
            else
                ui_list_draw(&lists[cat], cur, cur_n, content, in_content);
        }
        ui_hints_draw(hints, nh);
        ui_end();

        if (want_search) {
            int pick = search_saves(saves, all_ix, count);
            if (pick >= 0) { save_page(&saves[pick]); BUILD_LISTS(); }
        } else if (open_dl) download_screen(saves, count);
        else if (open_tools) tools_screen(saves, count);
        else if (activated >= 0) {
            int was = -1;
            if (cat == CAT_SAVES && activated < ed_n) save_page(&saves[was = ed_ix[activated]]);
            else if (cat == CAT_BACKUP_ONLY && activated < bo_n) save_page(&saves[was = bo_ix[activated]]);
            else if (cat == CAT_SETTINGS) settings_change(activated);
            if (was >= 0) {   /* keep the same game picked if the order changed */
                BUILD_LISTS();
                const int *ix = cat == CAT_SAVES ? ed_ix : bo_ix;
                int nn = cat == CAT_SAVES ? ed_n : bo_n;
                for (int k = 0; k < nn; k++) if (ix[k] == was) lists[cat].sel = k;
            }
        }
        if (g_set.home_screen != from_home) break;
    }
    free(items);
    free(bo_items);
    free(ed_ix);
    free(bo_ix);
    free(all_ix);
#undef BUILD_LISTS
}

/* ---------- home screen buttons ---------- */

static void about_box(void)
{
    ui_message("About " APP_NAME " " APP_VERSION,
               APP_CREDIT "\n\nBack up, edit and restore your game saves. Edits are written only when you save, after a backup of "
               "the whole save.\n\n%s\n\nBuilt with libnx and SDL2. Save research from the EdiZon configs, Marc Robledo's "
               "savegame-editors, Kalamar, effective-spoon, NHSE, PKHeX, turtle-insect's editors and others, all listed "
               "in the README. Reading game files uses code from nxdumptool by DarkMatterCore (GPL-3.0). Thanks to "
               "JKSV and EdiZon.", BAN_WARNING);
}

static void settings_screen(void)
{
    int sel = 0;
    while (!g_quit) {
        UiItem it[S_COUNT + 1];
        char keep[16];
        settings_items(it, keep, sizeof(keep));
        it[S_COUNT] = (UiItem){ "About " APP_NAME, APP_VERSION, TONE_DIM, -1 };
        int r = ui_menu("Settings", NULL, it, S_COUNT + 1, sel, NULL, NULL);
        if (r < 0) return;
        sel = r;
        if (r == S_COUNT) about_box();
        else settings_change(r);
        if (!g_set.home_screen) return;   /* the list of saves takes over */
    }
}

/* Album: every backup of the games shown on the home screen, newest first. */
typedef struct { int si; char name[96]; char label[48]; char note[128]; bool oldest; } AlbumEnt;

static int cmp_album(const void *a, const void *b)
{
    const AlbumEnt *x = a, *y = b;
    int c = strcmp(y->name, x->name);
    return c ? c : x->si - y->si;
}

#define ALBUM_MAX 4000

static void album_screen(const Home *h)
{
    int start = 0;
    for (;;) {
        AlbumEnt *ents = calloc(ALBUM_MAX, sizeof(*ents));
        if (!ents) { ui_message("Out of memory", "Couldn't list the backups."); return; }
        int n = 0;
        bool more = false;
        for (int k = 0; k < h->nshown; k++) {
            const SaveEntry *e = &h->saves[h->shown[k]];
            char **names = NULL;
            int c = backup_list(e, &names);
            for (int i = 0; i < c; i++) {
                if (n == ALBUM_MAX) { more = true; break; }
                AlbumEnt *a = &ents[n++];
                a->si = h->shown[k];
                snprintf(a->name, sizeof(a->name), "%s", names[i]);
                pretty_backup_name(names[i], a->label, sizeof(a->label));
                if (!backup_note(e, names[i], a->note, sizeof(a->note))) a->note[0] = '\0';
                a->oldest = i == c - 1;
            }
            backup_free_list(names, c > 0 ? c : 0);
        }
        if (n == 0) {
            free(ents);
            ui_message("No backups yet", "None of %s's games has a backup yet. One is made by itself before every change, "
                       "or use Back up now on a game's page.", home_user_name(h));
            return;
        }
        qsort(ents, (size_t)n, sizeof(*ents), cmp_album);
        UiItem *items = calloc((size_t)n, sizeof(*items));
        if (!items) { free(ents); ui_message("Out of memory", "Couldn't list the backups."); return; }
        for (int i = 0; i < n; i++) {
            const SaveEntry *e = &h->saves[ents[i].si];
            items[i] = (UiItem){ e->game, ents[i].label, i == 0 ? TONE_ACCENT : TONE_DIM, e->icon >= 0 ? e->icon : UI_ICON_LETTER };
        }
        char sub[96];
        snprintf(sub, sizeof(sub), "%s%d backup%s, newest first", more ? "The newest " : "", n, n == 1 ? "" : "s");
        int r = ui_menu("Album", sub, items, n, start < n ? start : 0, NULL, NULL);
        bool again = false;
        if (r >= 0 && r < n) {
            start = r;
            const AlbumEnt *a = &ents[r];
            again = backup_choice(&h->saves[a->si], a->name, a->label, a->note, a->oldest);
        }
        free(items);
        free(ents);
        if (!again && r < 0) return;
        if (g_quit) return;
    }
}

/* Share: a copy of one save as a .zip on the SD card. */
static void share_one(const SaveEntry *e)
{
    char dir[PATH_LEN], path[PATH_LEN];
    if (!path_join(dir, sizeof(dir), plat_app_dir(), "shared")) { ui_message("Couldn't share the save", "The path is too long."); return; }
    if (!ui_confirm("Share this save?", "Make the zip",
                    "A copy of %s's save (%s) goes into a zip file on the SD card, in:\n%s\n\n"
                    "The save itself isn't changed. A save can hold your player name and other things from your game, "
                    "so only share it with people you trust.", e->game, e->device ? "every user" : e->user, dir))
        return;
    ZipwResult r;
    int rc = pack_save(e, dir, path, sizeof(path), &r);
    if (rc == 0) {
        char a[32], b[32];
        size_text(r.bytes_in, a, sizeof(a));
        size_text(r.zip_size, b, sizeof(b));
        ui_message("Save shared", "%d file%s (%s) are in:\n%s\n\nThe zip is %s, and it was read back and checked. "
                   "Copy it off the SD card to share it.", r.files, r.files == 1 ? "" : "s", a, path, b);
    } else if (rc == -1) {
        ui_message("Couldn't share the save", "%s\n\nNothing was left on the SD card.", r.error);
    }
}

static void share_screen(const Home *h)
{
    if (h->nshown == 0) { ui_message("Nothing to share", "%s has no game saves yet.", home_user_name(h)); return; }
    UiItem *items = calloc((size_t)h->nshown, sizeof(*items));
    if (!items) { ui_message("Out of memory", "Couldn't show the games."); return; }
    for (int i = 0; i < h->nshown; i++) {
        const SaveEntry *e = &h->saves[h->shown[i]];
        items[i] = (UiItem){ e->game, e->device ? "Every user" : e->user, TONE_DIM, e->icon >= 0 ? e->icon : UI_ICON_LETTER };
    }
    int sel = 0;
    while (!g_quit) {
        int r = ui_grid("Share a save", "Pick a game to copy its save into a zip file", items, h->nshown, sel, NULL, NULL);
        if (r < 0 || r >= h->nshown) break;
        sel = r;
        share_one(&h->saves[h->shown[r]]);
    }
    free(items);
}

/* Apps: the maker's other homebrew, from the list in the maker's own GitHub repository. */
static const char NOTHING_YET[] = "Nothing here yet. More homebrew apps from the maker of " APP_NAME
                                  " will show up here once they're out.";

/* Where this copy of the app was started from (the Homebrew Menu passes it), if it's a plain .nro
 * on the SD card. An update replaces that file, so it lands where the player keeps the app. */
static char g_self_nro[PATH_LEN];

static void self_path_set(const char *argv0)
{
    g_self_nro[0] = '\0';
    if (!argv0) return;
    size_t n = strlen(argv0);
    if (n < 11 || n >= sizeof(g_self_nro) || strncmp(argv0, "sdmc:/", 6) != 0 || strcmp(argv0 + n - 4, ".nro") != 0 ||
        strstr(argv0, "..") || strstr(argv0, "//") || strchr(argv0, '\\'))
        return;
    snprintf(g_self_nro, sizeof(g_self_nro), "%s", argv0);
}

/* catalog_paths, but this app's own update goes where it was started from. */
static bool app_paths(const CatApp *a, char *dir, size_t dsz, char *file, size_t fsz)
{
    if (!strcmp(a->id, CATALOG_REPO) && g_self_nro[0]) {
        const char *slash = strrchr(g_self_nro, '/');
        size_t dl = (size_t)(slash - g_self_nro);
        if (dl >= dsz || strlen(g_self_nro) >= fsz) return false;
        memcpy(dir, g_self_nro, dl);
        dir[dl] = '\0';
        snprintf(file, fsz, "%s", g_self_nro);
        return true;
    }
    return catalog_paths(plat_switch_dir(), a, dir, dsz, file, fsz);
}

static void app_installed(const CatApp *a, char *ver, size_t vsz, bool *present)
{
    char dir[PATH_LEN], file[PATH_LEN];
    ver[0] = '\0';
    *present = app_paths(a, dir, sizeof(dir), file, sizeof(file)) && access(file, F_OK) == 0;
    if (*present && !catalog_nro_version(file, ver, vsz)) snprintf(ver, vsz, "?");
    if (!*present && !strcmp(a->id, "savequill")) snprintf(ver, vsz, "%s", APP_VERSION);   /* this copy */
}

/* asked: the player already said yes (the update question), so don't ask again. */
static void install_app(const CatApp *a, bool asked)
{
    char dir[PATH_LEN], file[PATH_LEN], part[PATH_LEN], newp[PATH_LEN], oldp[PATH_LEN], dl[PATH_LEN], ver[24];
    bool present;
    app_installed(a, ver, sizeof(ver), &present);
    if (!app_paths(a, dir, sizeof(dir), file, sizeof(file)) ||
        snprintf(newp, sizeof(newp), "%s.new", file) >= (int)sizeof(newp) ||
        snprintf(oldp, sizeof(oldp), "%s.old", file) >= (int)sizeof(oldp) ||
        !path_join(dl, sizeof(dl), plat_app_dir(), "downloads") || !path_join(part, sizeof(part), dl, "app.nro.part")) {
        ui_message("Couldn't install", "The path is too long.");
        return;
    }
    char sz[32];
    size_text(a->size, sz, sizeof(sz));
    if (asked) {
        /* the update question already said what happens */
    } else if (present) {
        if (!ui_confirm("Replace the installed copy?", "Replace",
                        "%s %s is already in:\n%s\n\nReplace it with version %s (%s)? The old copy is removed once the new "
                        "one is in place and checked.", a->name, ver, file, a->version, sz))
            return;
    } else if (!ui_confirm("Install this app?", "Install", "%s %s (%s) goes into:\n%s\n\nIt comes from %s's GitHub, and "
                           "its SHA-256 is checked before anything is installed.", a->name, a->version, sz, file, CATALOG_OWNER)) {
        return;
    }
    if (fs_mkdirs(dl) != 0) { ui_message("Couldn't install", "Can't write to the SD card: %s", fs_error()); return; }
    FILE *f = fopen(part, "wb");
    if (!f) { ui_message("Couldn't install", "Can't write to the SD card."); return; }
    NetResult r;
    char what[96];
    snprintf(what, sizeof(what), "Downloading %s...", a->name);
    DlProg pr = { what, a->size, 0 };
    int rc = plat_http_get(a->url, GH_RAW_HEADERS, f, a->size, dl_progress, &pr, &r);
    if (fclose(f) != 0 && rc == 0) { rc = -1; snprintf(r.error, sizeof(r.error), "Writing to the SD card failed."); }
    char why[400];
    if (rc != 0) {
        remove(part);
        if (net_why(&r, why, sizeof(why))) ui_message("Download failed", "%s\n\nNothing was installed.", why);
        return;
    }
    const char *bad = catalog_check_file(part, a);
    char got_ver[24];
    if (!bad && (!catalog_nro_version(part, got_ver, sizeof(got_ver)) || catalog_vcmp(got_ver, a->version) != 0))
        bad = "The download's own version doesn't match the version it was listed as, so it wasn't installed.";
    if (bad) { remove(part); ui_message("Not installed", "%s", bad); return; }
    if (fs_mkdirs(dir) != 0) { remove(part); ui_message("Couldn't install", "Can't make %s: %s", dir, fs_error()); return; }
    remove(newp);
    if (rename(part, newp) != 0) { remove(part); ui_message("Couldn't install", "Can't move the download into %s.", dir); return; }
    bad = catalog_check_file(newp, a);
    if (bad) { remove(newp); ui_message("Not installed", "%s", bad); return; }
    remove(oldp);
    if (present && rename(file, oldp) != 0) { remove(newp); ui_message("Couldn't install", "The installed copy couldn't be moved aside, so nothing changed."); return; }
    if (rename(newp, file) != 0) {
        if (present) rename(oldp, file);   /* put the old copy back */
        remove(newp);
        ui_message("Couldn't install", "The new copy couldn't be put in place, so nothing changed.");
        return;
    }
    remove(oldp);
    if (!strcmp(a->id, "savequill"))
        ui_message("Updated", APP_NAME " %s is in %s. Close and open " APP_NAME " again to use it.", a->version, file);
    else
        ui_message("Installed", "%s %s is in %s. Open it from the Homebrew Menu.", a->name, a->version, file);
}

static void apps_screen(void)
{
    if (!catalog_ready()) { ui_message("Apps", "%s", NOTHING_YET); return; }
    char dir[PATH_LEN], tmp[PATH_LEN], why[400];
    if (!dl_paths(dir, sizeof(dir), "apps.json", tmp, sizeof(tmp))) { ui_message("Apps", "Can't write to the SD card: %s", fs_error()); return; }
    FILE *f = fopen(tmp, "w+b");
    if (!f) { ui_message("Apps", "Can't write to the SD card."); return; }
    NetResult r;
    DlProg pr = { "Getting the list of apps...", 0, 0 };
    ui_progress(pr.what, -1.0);
    int rc = plat_http_get(CATALOG_URL, GH_RAW_HEADERS, f, CATALOG_MAX_BYTES, dl_progress, &pr, &r);
    u8 *buf = NULL;
    long len = 0;
    if (rc == 0 && fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= CATALOG_MAX_BYTES &&
        fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)len)) && fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    remove(tmp);
    if (rc != 0) {
        free(buf);
        if (r.status == 404) ui_message("Apps", "%s", NOTHING_YET);
        else if (net_why(&r, why, sizeof(why))) ui_message("Couldn't get the list of apps", "%s", why);
        return;
    }
    Catalog *cat = malloc(sizeof(*cat));
    if (!buf || !cat) { free(buf); free(cat); ui_message("Apps", "Couldn't read the list of apps."); return; }
    bool ok = catalog_parse(buf, (size_t)len, cat, why, sizeof(why));
    free(buf);
    if (!ok) { free(cat); ui_message("Couldn't read the list of apps", "%s", why); return; }
    if (cat->count == 0 && cat->skipped > 0) {
        free(cat);
        ui_message("Couldn't read the list of apps", "None of the apps in the list passed the safety checks, so nothing is shown.");
        return;
    }
    if (cat->count == 0) { free(cat); ui_message("Apps", "%s", NOTHING_YET); return; }
    int sel = 0;
    while (!g_quit) {
        UiItem items[CATALOG_MAX_APPS];
        char vals[CATALOG_MAX_APPS][48];
        for (int i = 0; i < cat->count; i++) {
            char ver[24];
            bool present;
            app_installed(&cat->apps[i], ver, sizeof(ver), &present);
            int tone = TONE_DIM;
            if (!ver[0]) snprintf(vals[i], sizeof(vals[i]), "%s  |  Not installed", cat->apps[i].version);
            else if (strcmp(ver, "?") && catalog_vcmp(ver, cat->apps[i].version) < 0) { snprintf(vals[i], sizeof(vals[i]), "Update to %s", cat->apps[i].version); tone = TONE_ACCENT; }
            else snprintf(vals[i], sizeof(vals[i]), "%s  |  Installed", ver);
            items[i] = (UiItem){ cat->apps[i].name, vals[i], tone, -1 };
        }
        char sub[64];
        snprintf(sub, sizeof(sub), "From %s on GitHub", CATALOG_OWNER);
        int pick = ui_menu("Apps", sub, items, cat->count, sel, NULL, NULL);
        if (pick < 0 || pick >= cat->count) break;
        sel = pick;
        const CatApp *a = &cat->apps[pick];
        char body[700], sz[32];
        size_text(a->size, sz, sizeof(sz));
        snprintf(body, sizeof(body), "%s%sVersion %s, %s.", a->description, a->description[0] ? "\n\n" : "", a->version, sz);
        const char *const b[] = { "Cancel", "Install" };
        if (ui_dialog(a->name, body, b, 2, 1) == 1) install_app(a, false);
    }
    free(cat);
}

/* ---------- updates (the newest release on GitHub) ---------- */

/* Gets the newest release. 1: found (in *a), 0: none or not newer (why says), -1: couldn't check (why says). */
static int update_fetch(CatApp *a, char *why, size_t whysz, bool quiet)
{
    why[0] = '\0';
    if (!catalog_ready()) { snprintf(why, whysz, "This copy of " APP_NAME " was built without a GitHub account to check, so it can't look for updates."); return -1; }
    char dir[PATH_LEN], tmp[PATH_LEN];
    if (!dl_paths(dir, sizeof(dir), "release.json", tmp, sizeof(tmp))) { snprintf(why, whysz, "Can't write to the SD card: %s", fs_error()); return -1; }
    FILE *f = fopen(tmp, "w+b");
    if (!f) { snprintf(why, whysz, "Can't write to the SD card."); return -1; }
    NetResult r;
    DlProg pr = { "Looking for updates...", 0, 0 };
    if (!quiet) ui_progress(pr.what, -1.0);
    int rc = plat_http_get(RELEASE_URL, GH_LIST_HEADERS, f, RELEASE_MAX_BYTES, quiet ? NULL : dl_progress, &pr, &r);
    u8 *buf = NULL;
    long len = 0;
    if (rc == 0 && fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= RELEASE_MAX_BYTES &&
        fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)len)) && fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    remove(tmp);
    if (rc != 0) {
        free(buf);
        if (r.status == 404) { snprintf(why, whysz, "There's no release of " APP_NAME " on GitHub yet."); return 0; }
        if (!net_why(&r, why, whysz)) snprintf(why, whysz, "The check was stopped.");
        return -1;
    }
    if (!buf) { snprintf(why, whysz, "GitHub's answer couldn't be read."); return -1; }
    bool ok = catalog_parse_release(buf, (size_t)len, a, why, whysz);
    free(buf);
    if (!ok) return -1;
    if (catalog_vcmp(a->version, APP_VERSION) <= 0) {
        snprintf(why, whysz, "You have the newest version, " APP_VERSION ".");
        return 0;
    }
    return 1;
}

/* Looks for an update and offers it. quiet: the check when the app starts, which says nothing unless
 * there is one. */
static void update_check(bool quiet)
{
    CatApp a;
    char why[400];
    int r = update_fetch(&a, why, sizeof(why), quiet);
    if (quiet) {
        g_set.update_last = (long long)time(NULL);
        settings_save();
    }
    if (r == 1) {
        char sz[32], body[500];
        size_text(a.size, sz, sizeof(sz));
        snprintf(body, sizeof(body), "%s %s is out (you have " APP_VERSION "), %s.\n\nUpdate now? The download is checked "
                 "against its SHA-256 from GitHub, and your copy is only replaced once the new one is in place and checked.%s",
                 APP_NAME, a.version, sz, quiet ? " You can turn this check off in Settings." : "");
        const char *const b[] = { "Not now", "Update" };
        if (ui_dialog("Update " APP_NAME "?", body, b, 2, 1) == 1) install_app(&a, true);
    } else if (!quiet) {
        ui_message(r == 0 ? "No update" : "Couldn't look for updates", "%s", why);
    }
}

/* Once a day at most, only with a connection, and only if the setting is on. */
static void update_check_on_start(void)
{
    if (!g_set.update_check || !catalog_ready() || plat_applet_mode()) return;
    long long now = (long long)time(NULL);
    if (g_set.update_last > 0 && now >= g_set.update_last && now - g_set.update_last < 24 * 3600) return;
    PlatStatus st;
    plat_status(&st);
    if (st.wifi < 0 && !st.wired) return;
    update_check(true);
}

/* ---------- back up everything ---------- */

#define BACKUP_ALL_ROOM (8ll * 1024 * 1024)   /* left free on the SD card after each backup */

static long long free_space(const char *path)
{
    struct statvfs v;
    if (statvfs(path, &v) != 0) return -1;
    return (long long)v.f_bavail * (long long)v.f_frsize;
}

static void backup_all(const SaveEntry *saves, int count)
{
    if (count <= 0) { ui_message("Back up everything", "No game saves were found."); return; }
    if (!ui_confirm("Back up everything?", "Back up",
                    "Make a backup of all %d saves on this Switch? Each one goes with that game's other backups, in:\n%s\n\n"
                    "Close any game that's running first. Press B to stop between saves.", count, g_set.backup_root))
        return;
    if (fs_mkdirs(g_set.backup_root) != 0) { ui_message("Couldn't back up", "Can't make the backup folder: %s", fs_error()); return; }
    int done = 0, skipped = 0;
    char skip_list[600] = "", first_err[300] = "";
    bool stopped = false, full = false;
    for (int i = 0; i < count && !g_quit; i++) {
        const SaveEntry *e = &saves[i];
        char msg[300];
        snprintf(msg, sizeof(msg), "Backing up %d of %d: %s, %s", i + 1, count, e->game, e->user);
        if (!ui_progress(msg, (double)i / count)) { stopped = true; break; }
        bool ok = false;
        if (plat_mount_save(e, true) != 0) {
            if (!first_err[0]) snprintf(first_err, sizeof(first_err), "%s: %s", e->game, fs_error());
        } else {
            long long need = health_tree_size(plat_save_root()), have = free_space(g_set.backup_root);
            if (need >= 0 && have >= 0 && need + BACKUP_ALL_ROOM > have) {
                full = true;
                plat_unmount_save();
                break;
            }
            char out[PATH_LEN];
            ok = backup_make(e, plat_save_root(), out, sizeof(out), "Made with Back up everything") == 0;
            if (!ok && !first_err[0]) snprintf(first_err, sizeof(first_err), "%s: %s", e->game, fs_error());
            plat_unmount_save();
        }
        if (ok) done++;
        else {
            skipped++;
            size_t l = strlen(skip_list);
            if (l < sizeof(skip_list) - 80) snprintf(skip_list + l, sizeof(skip_list) - l, "\n- %s (%s)", e->game, e->user);
        }
    }
    char head[200];
    if (full) snprintf(head, sizeof(head), "The SD card is nearly full, so it stopped before the next save. %d of %d backed up.", done, count);
    else if (stopped) snprintf(head, sizeof(head), "Stopped. %d of %d saves were backed up.", done, count);
    else if (!skipped) snprintf(head, sizeof(head), "All %d saves were backed up.", done);
    else snprintf(head, sizeof(head), "%d of %d saves were backed up.", done, count);
    if (skipped)
        ui_message(full || stopped ? "Back up everything stopped" : "Backed up", "%s\n\n%d couldn't be backed up:%s%s%s\n\n"
                   "A game that is running can't be backed up: close it and try again.", head, skipped, skip_list,
                   first_err[0] ? "\n\nFirst problem: " : "", first_err);
    else
        ui_message(full || stopped ? "Back up everything stopped" : "Backed up", "%s\n\nThey are in:\n%s", head, g_set.backup_root);
}

/* ---------- save health check ---------- */

typedef struct { int idx, status; char msg[400]; } HealthRow;

static void health_all(const SaveEntry *saves, int count)
{
    if (count <= 0) { ui_message("Save health", "No game saves were found."); return; }
    HealthRow *rows = calloc((size_t)count, sizeof(*rows));
    UiItem *items = calloc((size_t)count, sizeof(*items));
    if (!rows || !items) { free(rows); free(items); ui_message("Out of memory", "Can't check the saves."); return; }
    int n = 0, bad = 0, good = 0;
    bool stopped = false;
    for (int i = 0; i < count && !g_quit; i++) {
        const SaveEntry *e = &saves[i];
        char msg[300];
        snprintf(msg, sizeof(msg), "Checking %d of %d: %s", i + 1, count, e->game);
        if (!ui_progress(msg, (double)i / count)) { stopped = true; break; }
        HealthRow *r = &rows[n++];
        r->idx = i;
        if (plat_mount_save(e, true) != 0) {
            r->status = -2;
            snprintf(r->msg, sizeof(r->msg), "The save can't be opened, so it wasn't checked. If the game is running, close it "
                     "first.\n\n%s", fs_error());
            continue;
        }
        HealthRead hr;
        if (!health_read_all(plat_save_root(), &hr)) {
            r->status = HEALTH_BAD;
            snprintf(r->msg, sizeof(r->msg), "The save opens, but its files can't be listed.");
        } else if (hr.bad) {
            r->status = HEALTH_BAD;
            snprintf(r->msg, sizeof(r->msg), "%d of %d files can't be read to their end. %s: %s", hr.bad, hr.files + hr.bad,
                     hr.first_bad, hr.why);
        } else {
            char em[300] = "";
            int st = health_editor(game_kind(e->app_id, e->game), plat_save_root(), em, sizeof(em));
            r->status = st;
            if (st == HEALTH_EDITOR_NO)
                snprintf(r->msg, sizeof(r->msg), "All %d files read fine. %.200s\n\nThis can mean a file is damaged, or that it "
                         "comes from a game version the editor doesn't know yet. Backups and restores still work.", hr.files, em);
            else if (st == HEALTH_GOOD) snprintf(r->msg, sizeof(r->msg), "All %d files read fine. %.250s", hr.files, em);
            else snprintf(r->msg, sizeof(r->msg), "All %d files read fine. %.250s", hr.files,
                          st == HEALTH_NO_FILES ? em : "This game has no editor, so what's inside them can't be checked.");
        }
        plat_unmount_save();
    }
    /* Problems first. */
    for (int pass = 0, k = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
            bool problem = rows[i].status == HEALTH_BAD || rows[i].status == HEALTH_EDITOR_NO || rows[i].status == -2;
            if (problem != (pass == 0)) continue;
            HealthRow t = rows[k]; rows[k] = rows[i]; rows[i] = t;
            k++;
        }
    for (int i = 0; i < n; i++) {
        const SaveEntry *e = &saves[rows[i].idx];
        int st = rows[i].status;
        if (st == HEALTH_BAD || st == HEALTH_EDITOR_NO) bad++;
        if (st == HEALTH_GOOD) good++;
        items[i] = (UiItem){ e->game, st == HEALTH_BAD ? "Needs a look" : st == HEALTH_EDITOR_NO ? "Editor can't open it" :
                                      st == -2 ? "Not checked" : st == HEALTH_GOOD ? "Looks right" : "Files read fine",
                             st == HEALTH_BAD || st == HEALTH_EDITOR_NO ? TONE_DANGER : st == HEALTH_GOOD ? TONE_OK : TONE_DIM,
                             e->icon >= 0 ? e->icon : UI_ICON_LETTER };
    }
    char sub[120];
    if (bad) snprintf(sub, sizeof(sub), "%d need%s a look%s", bad, bad == 1 ? "s" : "", stopped ? " (stopped early)" : "");
    else snprintf(sub, sizeof(sub), "No problems found in %d saves%s", n, stopped ? " (stopped early)" : "");
    int sel = 0;
    while (!g_quit && n > 0) {
        int r = ui_menu("Save health", sub, items, n, sel, NULL, NULL);
        if (r < 0 || r >= n) break;
        sel = r;
        const SaveEntry *e = &saves[rows[r].idx];
        char title[200];
        snprintf(title, sizeof(title), "%s (%s)", e->game, e->user);
        ui_message(title, "%s%s", rows[r].msg, rows[r].status == HEALTH_BAD ?
                   "\n\nIf the game has trouble with it, open the save's page and use Restore a backup." : "");
    }
    free(rows);
    free(items);
}

/* ---------- tools ---------- */

static void tools_screen(const SaveEntry *saves, int count)
{
    int sel = 0;
    while (!g_quit) {
        char nsaves[32];
        snprintf(nsaves, sizeof(nsaves), "%d save%s", count, count == 1 ? "" : "s");
        UiItem items[3] = {
            { "Back up everything", nsaves, TONE_ACCENT, -1 },
            { "Check save health", "Look for damaged saves", TONE_DIM, -1 },
            { "Check for updates", APP_VERSION, TONE_DIM, -1 },
        };
        int r = ui_menu("Tools", APP_NAME, items, 3, sel, NULL, NULL);
        if (r < 0) return;
        sel = r;
        if (r == 0) backup_all(saves, count);
        else if (r == 1) health_all(saves, count);
        else update_check(false);
    }
}

static void home_loop(SaveEntry *saves, int count, const bool *editor)
{
    Home h;
    if (!home_init(&h, saves, editor, count)) { ui_message("Out of memory", "Can't show the home screen."); g_set.home_screen = false; return; }
    while (!g_quit && g_set.home_screen) {
        int out = -1, r = home_run(&h, &out);
        if (r == HOME_EXIT) g_quit = true;
        else if (r == HOME_GAME && out >= 0 && out < count) { save_page(&saves[out]); home_keep(&h, out); }
        else if (r == HOME_START_GAME && out >= 0 && out < count) action_start_game(&saves[out]);
        else if (r == HOME_SEARCH) {
            int pick = search_saves(saves, h.shown, h.nshown);
            if (pick >= 0 && pick < count) {
                for (int k = 0; k < h.nshown; k++)   /* the found game stays picked on the home screen */
                    if (h.shown[k] == pick) { h.game_sel = k; h.zone = HZ_GAMES; h.target = home_reveal(h.target, k, h.nshown); }
                save_page(&saves[pick]);
                home_keep(&h, pick);
            }
        }
        else if (r == HOME_BUTTON) {
            switch (out) {
                case HB_APPS:      apps_screen(); break;
                case HB_DOWNLOADS: download_screen(saves, count); break;
                case HB_ALBUM:     album_screen(&h); break;
                case HB_EDITOR:    main_screen(saves, count, true); break;
                case HB_SHARE:     share_screen(&h); break;
                case HB_SETTINGS:  settings_screen(); break;
                case HB_TOOLS:     tools_screen(saves, count); break;
                case HB_POWER:     g_quit = true; break;
            }
        }
    }
    home_free(&h);
}

/* ---------- start-up ---------- */

/* Moves settings, backups and downloads from the folder used before the app was named Savequill. */
static void move_app_dir(void)
{
    const char *old = plat_app_dir_old(), *now = plat_app_dir();
    if (!appdir_move_needed(old)) return;
    Input in;
    if (ui_begin(&in)) {
        ui_topbar(APP_NAME, NULL);
        gfx_text(FONT_NORMAL, "Moving your settings and backups to the new folder...", SCREEN_W / 2, SCREEN_H / 2,
                 T.text_dim, ALIGN_CENTER);
        ui_end();
    }
    AppDirMove r;
    if (appdir_move(old, now, &r) != 0) {
        plat_app_dir_keep_old(true);
        ui_message("Couldn't move the data folder",
                   "%s\n\nNothing was deleted. " APP_NAME " keeps using %s for now and tries again next time it starts.",
                   r.error, old);
        return;
    }
    char extra[600] = "";
    size_t n = 0;
    if (r.conflicts > 0)
        n += (size_t)snprintf(extra + n, sizeof(extra) - n,
                              "\n\n%d file%s in both folders didn't match. The new folder's copy is kept, and the old one is in %s/" APPDIR_CONFLICT ".",
                              r.conflicts, r.conflicts == 1 ? "" : "s", now);
    if (r.kept > 0 && n < sizeof(extra))
        n += (size_t)snprintf(extra + n, sizeof(extra) - n,
                              "\n\n%d file%s stayed in %s. Check %s before you delete that folder.",
                              r.kept, r.kept == 1 ? "" : "s", old, r.kept == 1 ? "it" : "them");
    else if (r.old_app && n < sizeof(extra))
        n += (size_t)snprintf(extra + n, sizeof(extra) - n,
                              "\n\n%s still holds the old copy of the app, which you can delete.", old);
    ui_message("Data folder moved", "Your settings, backups and downloads are now in %s.%s", now, extra);
}

int main(int argc, char *argv[])
{
    if (!plat_init()) return 1;
    self_path_set(argc > 0 ? argv[0] : NULL);
    settings_defaults(&g_set);   /* the real settings are read once the data folder has been moved */

    int ret = 1;
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *frame = NULL, *backdrop = NULL;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) goto out;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");   /* smooth game icons when scaled */
    win = SDL_CreateWindow(APP_NAME, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, SCREEN_W, SCREEN_H, 0);
    if (!win) goto out;
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE);
    if (!ren) goto out;
    frame = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W, SCREEN_H);
    backdrop = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W, SCREEN_H);
    size_t font_size = 0;
    const void *font = plat_font(&font_size);
    if (!frame || !backdrop || !gfx_init(ren, font, font_size) || !ui_init(ren, frame, backdrop)) goto out;
    {
        size_t ext_size = 0;
        const void *ext = plat_font_ext(&ext_size);
        if (ext) gfx_init_icons(ext, ext_size);   /* optional: drawn badges otherwise */
    }
    gfx_set_theme(g_set.dark_theme);
    move_app_dir();
    settings_load();
    lang_set(g_set.lang);
    favs_load();
    gfx_set_theme(g_set.dark_theme);
    sound_init();   /* silent if the console gives no audio */

    Input in;
    if (ui_begin(&in)) {
        ui_topbar(APP_NAME, NULL);
        gfx_text(FONT_NORMAL, tr("Loading your saves..."), SCREEN_W / 2, SCREEN_H / 2, T.text_dim, ALIGN_CENTER);
        ui_end();
    }
    SaveEntry *saves = NULL;
    int count = saves_list(&saves, plat_ns_ok());
    if (count < 0) {
        ui_message("Couldn't list saves", "%s", fs_error());
        count = 0;
    }
    if (plat_applet_mode())
        ui_message("Applet mode", "The app was opened from the Album, so it has less memory and some saves may not open.\n\n"
                   "For full access, hold R while starting any game, then open " APP_NAME " from the Homebrew Menu.");
    update_check_on_start();
    bool *editor = calloc((size_t)(count > 0 ? count : 1), sizeof(bool));
    for (int i = 0; editor && i < count; i++) editor[i] = has_editor(&saves[i]);
    while (!g_quit) {
        if (g_set.home_screen && editor) home_loop(saves, count, editor);
        else main_screen(saves, count, false);
        if (!editor && g_set.home_screen) break;   /* no memory for the home screen: the list was shown */
    }
    free(editor);
    free(saves);
    saves_free_icons();
    ret = 0;

out:
    sound_exit();
    gfx_exit();
    if (backdrop) SDL_DestroyTexture(backdrop);
    if (frame) SDL_DestroyTexture(frame);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    plat_exit();
    return ret;
}
