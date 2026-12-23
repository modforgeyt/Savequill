// Collectables editor: named values for every game that has one.
#include "collect.h"
#include "acnh.h"
#include "games.h"
#include "plat.h"
#include "splat2.h"
#include "splat3.h"
#include "btd5.h"
#include "fsutil.h"
#include "bymlview.h"
#include "mk8.h"
#include "settings.h"
#include "smo.h"
#include "ui.h"
#include "pictures.h"
#include "art.h"
#include "layout.h"
#include "skin.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include "gameread.h"
#include <time.h>

/* field_screen results: a link index (>= 0), or one of these. FE_TAB0 - i is "go to tab i". */
enum { FE_BACK = -1, FE_SAVE = -2, FE_PREV = -3, FE_NEXT = -4, FE_UNLOCK = -5, FE_TAB0 = -100 };

/* Page tabs for the field screen, when the game's look moves between pages left and right. */
typedef struct { const char *const *names; int n, cur; } Tabs;
static Tabs s_tabs;

static void tabs_set(const char *const *names, int n, int cur) { s_tabs = (Tabs){ names, n, cur }; }
static void tabs_clear(void) { s_tabs = (Tabs){ NULL, 0, 0 }; }

/* The page to show after a field_screen result in tab mode, or -1 if the result isn't a page move. */
static int tabs_next_page(int r, int cur, int n)
{
    if (n <= 0) return -1;
    if (r == FE_PREV) return (cur + n - 1) % n;
    if (r == FE_NEXT) return (cur + 1) % n;
    if (r <= FE_TAB0 && FE_TAB0 - r < n) return FE_TAB0 - r;
    return -1;
}

/* ---------- reading the file ---------- */

static u8 *read_file(const char *path, size_t *size)
{
    struct stat st;
    *size = 0;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (u64)st.st_size > HEX_MAX_FILE) return NULL;
    u8 *b = malloc((size_t)st.st_size);
    FILE *f = b ? fopen(path, "rb") : NULL;
    size_t got = f ? fread(b, 1, (size_t)st.st_size, f) : 0;
    if (f) fclose(f);
    if (got != (size_t)st.st_size) { free(b); return NULL; }
    *size = got;
    return b;
}

/* Writes only the bytes that differ. On success the old copy is updated. */
static bool write_diff(EditCtx *ctx, const char *path, u8 *old, const u8 *now, size_t size, const char *what)
{
    size_t lo = 0, hi = size;
    while (lo < size && old[lo] == now[lo]) lo++;
    if (lo == size) { ui_message("Nothing to save", "The file already holds these values."); return false; }
    while (hi > lo && old[hi - 1] == now[hi - 1]) hi--;
    if (!edit_write(ctx, path, now, lo, hi, what)) return false;
    memcpy(old + lo, now + lo, hi - lo);
    return true;
}

/* ---------- the field list screen ---------- */

static const char *bulk_word(const Field *f, int n)
{
    bool b = false, num = false;
    for (int i = 0; i < n; i++) {
        if (!f[i].bulk) continue;
        if (f[i].kind == FIELD_BOOL) b = true;
        else num = true;
    }
    return b && num ? "On or their highest" : b ? "On" : "their highest";
}

/* Item pages the game itself shows as an inventory are a grid shaped like the game's (layout.c);
 * Y switches between that grid and a list. Every other page is a list. */
#define GRID_MIN_ITEMS 2

static int field_screen(const char *title, const char *sub, Field *f, int n, int *sel, const char *bulk_label)
{
    UiItem *items = calloc((size_t)(n ? n : 1), sizeof(*items));
    char (*vals)[64] = calloc((size_t)(n ? n : 1), sizeof(*vals));
    if (!items || !vals) {
        free(items);
        free(vals);
        ui_message("Out of memory", "Couldn't show this list.");
        return FE_BACK;
    }
    int *pic = calloc((size_t)(n ? n : 1), sizeof(int));
    if (!pic) {
        free(items);
        free(vals);
        ui_message("Out of memory", "Couldn't show this list.");
        return FE_BACK;
    }
    bool any_pic = false;
    for (int i = 0; i < n; i++) {
        if (f[i].kind == FIELD_TEXT) { pic[i] = -1; continue; }
        pic[i] = art_find(f[i].id);                                     /* the game's own picture */
        if (pic[i] < 0) pic[i] = pics_find(f[i].id, f[i].label);        /* or one from the SD card */
        if (pic[i] >= 0) any_pic = true;
    }
    int bulk = field_bulk_count(f, n);
    const bool tabs = s_tabs.names && s_tabs.n > 0 && s_tabs.cur >= 0 && s_tabs.cur < s_tabs.n;
    const int top = tabs ? SKIN_TABS_H : 0;
    ui_set_top_extra(top);
    int shape = layout_shape(sub, title);
    bool can_grid = n >= GRID_MIN_ITEMS && shape >= 0;
    UiList l = { *sel, 0 };
    UiGrid g = { *sel, 0, true, shape >= 0 ? shape : UI_SHAPE_CARDS };
    SDL_Rect garea = ui_grid_area(g.shape);
    SDL_Rect area = { 90, TOPBAR_H + 20 + top, SCREEN_W - 180, BOTTOM_Y - TOPBAR_H - 40 - top };
    if (l.sel > 0 && l.sel < n && (float)((l.sel + 1) * ROW_H) > area.h) l.scroll = (float)((l.sel + 1) * ROW_H - area.h);
    int result = FE_BACK;
    while (!g_quit) {
        for (int i = 0; i < n; i++) {
            field_value_text(&f[i], vals[i], sizeof(vals[i]));
            int tone = f[i].changed ? TONE_OK
                     : f[i].kind == FIELD_BOOL ? (f[i].value ? TONE_ACCENT : TONE_DIM)
                     : f[i].kind == FIELD_INT || f[i].kind == FIELD_FLOAT ? TONE_ACCENT : TONE_DIM;
            items[i] = (UiItem){ f[i].label, vals[i], tone, pic[i] };
        }
        bool grid = can_grid && g_set.item_grid;
        if (grid || any_pic) for (int i = 0; i < n; i++) if (items[i].icon < 0) items[i].icon = UI_ICON_LETTER;
        int cur = grid ? g.sel : l.sel;
        const char *a_label = "Change";
        if (n > 0 && cur < n) {
            if (f[cur].kind == FIELD_LINK) a_label = "Open";
            else if (f[cur].kind == FIELD_BOOL) a_label = "On/Off";
        }
        Hint hints[6];
        int nh = 0;
        if (n > 0) hints[nh++] = (Hint){ BTN_A, a_label };
        if (bulk) hints[nh++] = (Hint){ BTN_X, bulk_label };
        if (can_grid) hints[nh++] = (Hint){ BTN_Y, grid ? "List" : "Grid" };
        if (tabs) hints[nh++] = (Hint){ BTN_MINUS, "Unlock everything" };
        hints[nh++] = (Hint){ BTN_PLUS, "Save" };
        hints[nh++] = (Hint){ BTN_B, "Back" };

        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, nh, &in);
        int ret = 0; /* 1 = leave with result */
        if (tabs) {
            /* L and R (and left and right at a page's edge, or a tap on a tab) move between pages,
             * like the game's own menu. ZL and ZR scroll long pages instead. */
            int t = SKIN_TAB_NONE;
            if (in.tap) {
                t = skin_tabs_hit(s_tabs.names, s_tabs.n, s_tabs.cur, in.tap_x, in.tap_y);
                if (t != SKIN_TAB_NONE) in.tap = false;
            }
            if (in.down & BTN_L) t = SKIN_TAB_PREV;
            if (in.down & BTN_R) t = SKIN_TAB_NEXT;
            in.down &= ~(u32)(BTN_L | BTN_R);
            if (in.down & BTN_ZL) in.down |= BTN_L;
            if (in.down & BTN_ZR) in.down |= BTN_R;
            int cols = ui_grid_cols(g.shape);
            if (in.down & BTN_LEFT && (!grid || n == 0 || g.sel % cols == 0)) { t = SKIN_TAB_PREV; in.down &= ~(u32)BTN_LEFT; }
            if (in.down & BTN_RIGHT && (!grid || n == 0 || g.sel % cols == cols - 1 || g.sel >= n - 1)) {
                t = SKIN_TAB_NEXT;
                in.down &= ~(u32)BTN_RIGHT;
            }
            if (s_tabs.n > 1) {
                if (t == SKIN_TAB_PREV) { result = FE_PREV; ret = 1; }
                else if (t == SKIN_TAB_NEXT) { result = FE_NEXT; ret = 1; }
                else if (t >= 0 && t < s_tabs.n && t != s_tabs.cur) { result = FE_TAB0 - t; ret = 1; }
            }
            if (!ret && (in.down & BTN_MINUS)) { result = FE_UNLOCK; ret = 1; }
        }
        int act = ret ? -1 : grid ? ui_grid_update(&g, n, garea, &in) : ui_list_update(&l, n, area, &in, true);
        bool do_bulk = false, flip = false;
        if (ret) { /* page move or Unlock all, already decided */ }
        else if (in.down & BTN_B) { result = FE_BACK; ret = 1; }
        else if (in.down & BTN_PLUS) { result = FE_SAVE; ret = 1; }
        else if (bulk && (in.down & BTN_X)) do_bulk = true;
        else if (can_grid && (in.down & BTN_Y)) { flip = true; act = -1; }

        if (tabs) {
            ui_topbar(sub, NULL);
            skin_tabs_draw(s_tabs.names, s_tabs.n, s_tabs.cur);
        } else {
            ui_topbar(title, sub);
        }
        if (n == 0)
            gfx_text_wrap(FONT_NORMAL, "This save has nothing on this page that can be changed safely.",
                          area.x + 40, area.y + 40, area.w - 80, T.text_dim, true);
        else if (grid) ui_grid_draw(&g, items, n, garea, NULL);
        else ui_list_draw(&l, items, n, area, true);
        ui_hints_draw(hints, nh);
        ui_end();
        *sel = grid ? g.sel : l.sel;
        if (ret) break;
        if (flip) {
            /* Same item stays picked; the choice is kept in Settings. */
            g_set.item_grid = !g_set.item_grid;
            settings_save();
            if (g_set.item_grid) { g.sel = l.sel; g.reveal = true; }
            else {
                l.sel = g.sel;
                float rtop = (float)(l.sel * ROW_H), bottom = rtop + ROW_H;
                if (rtop < l.scroll) l.scroll = rtop;
                if (bottom > l.scroll + area.h) l.scroll = bottom - area.h;
            }
            continue;
        }

        if (do_bulk && ui_confirm(bulk_label, bulk_label, "Set all %d values on this page to %s?", bulk,
                                  bulk_word(f, n))) {
            int c = field_bulk(f, n);
            if (!c) ui_message("Already done", "Every value on this page is already set.");
        }
        if (act < 0 || act >= n) continue;
        Field *x = &f[act];
        if (x->kind == FIELD_LINK) { result = act; break; }
        if (x->kind == FIELD_BOOL) { field_toggle(x); continue; }
        if (x->kind == FIELD_TEXT) {
            ui_message(x->label, "This is text (%s), so it can't be changed here. Wrong text can stop the game "
                                 "from loading the save.", x->text);
            continue;
        }
        if (x->kind == FIELD_INT && x->choices && x->max >= x->min && x->max - x->min < 1000) {
            int cnt = (int)(x->max - x->min + 1);
            UiItem *ci = calloc((size_t)cnt, sizeof(*ci));
            if (!ci) { ui_message("Out of memory", "Couldn't show the choices."); continue; }
            for (int i = 0; i < cnt; i++) ci[i] = (UiItem){ x->choices[i], NULL, TONE_DIM, -1 };
            int start = x->value >= x->min && x->value <= x->max ? (int)(x->value - x->min) : 0;
            int r = ui_menu(x->label, title, ci, cnt, start, NULL, NULL);
            free(ci);
            if (r >= 0 && r < cnt && x->min + r != x->value) { x->value = x->min + r; x->changed = true; }
            continue;
        }
        char guide[160], init[64], in_text[64], why[128];
        if (x->kind == FIELD_INT && x->max > x->min && x->max - x->min < INT64_MAX)
            snprintf(guide, sizeof(guide), "%s (%" PRId64 " to %" PRId64 ")", x->label, x->min, x->max);
        else
            snprintf(guide, sizeof(guide), "%s", x->label);
        field_value_text(x, init, sizeof(init));
        if (!ui_keyboard(guide, init, in_text, sizeof(in_text))) continue;
        if (!field_parse(x, in_text, why, sizeof(why))) ui_message("Can't use that", "%s", why);
    }
    free(items);
    free(vals);
    free(pic);
    ui_set_top_extra(0);
    return g_quit ? FE_BACK : result;
}

/* ---------- Super Mario Odyssey ---------- */

static void count_text(const Field *f, int n, char *out, size_t outsz)
{
    int on = 0;
    for (int i = 0; i < n; i++) on += f[i].kind == FIELD_BOOL && f[i].value;
    snprintf(out, outsz, "%d of %d", on, n);
}

/* ---------- Unlock all: every list's "max / turn on" at once ---------- */

static const char UNLOCK_LABEL[] = "Unlock all";
static const char UNLOCK_HINT[] = "Every list at once";

static bool unlock_ask(void)
{
    return ui_confirm("Unlock everything?", "Unlock all",
                      "This turns on and maxes every value in every list of this save, the same as pressing "
                      "the list's own button in each one. Nothing is written until you choose Save changes.");
}

static void missed_message(int missed)
{
    ui_message("Some changes didn't fit",
               "%d change%s didn't go in as you set %s. Some values are limited by another one (like HP by "
               "Max HP), and some saves have no room for longer text. Open the list again to see what's there now.",
               missed, missed == 1 ? "" : "s", missed == 1 ? "it" : "them");
}

static void unlock_done(int changed)
{
    if (changed > 0) ui_message("Unlocked", "%d value%s changed. Choose Save changes to write them.", changed, changed == 1 ? "" : "s");
    else ui_message("Nothing to unlock", "Everything is already on or at its highest.");
}

/* Returns field_screen's result. */
static int smo_category(SmoSave *s, int cat, bool *dirty)
{
    Field *f = NULL;
    int n = smo_cat_fields(s, cat, &f);
    if (n < 0) { ui_message("Out of memory", "Couldn't open %s.", smo_cat_name(cat)); return FE_BACK; }
    int sel = 0;
    int r = field_screen(smo_cat_name(cat), "Super Mario Odyssey", f, n, &sel,
                         cat == SMO_COINS ? "Max" : "Unlock all");
    if (fields_changed(f, n)) {
        int missing = smo_cat_apply(s, cat, f, n);
        *dirty = true;
        if (missing < 0) ui_message("Out of memory", "Some changes weren't kept.");
        else if (missing > 0)
            ui_message("List is full", "%d item(s) didn't fit, because this save's list has no free slots left. "
                       "Turn something else off first.", missing);
    }
    free(f);
    return r;
}

/* Browses the whole save one level at a time. Returns FE_SAVE if Save was pressed, FE_BACK when left,
 * or, on the top level in tab mode, a page move or FE_UNLOCK. */
static int smo_all_values(SmoSave *s, bool *dirty)
{
    const Tabs outer = s_tabs;
    BymlNode *stack[BYML_MAX_DEPTH + 1];
    int sels[BYML_MAX_DEPTH + 1];
    char crumbs[BYML_MAX_DEPTH + 1][48];
    int depth = 0;
    stack[0] = &s->doc.root;
    sels[0] = 0;
    snprintf(crumbs[0], sizeof(crumbs[0]), "All values");
    int out = FE_BACK;
    while (!g_quit && depth >= 0) {
        Field *f = NULL;
        int n = bymlview_fields(stack[depth], &f);
        if (n < 0) { ui_message("Out of memory", "Couldn't open this list."); break; }
        char sub[200] = "";
        for (int i = 1; i <= depth; i++) {
            size_t len = strlen(sub);
            snprintf(sub + len, sizeof(sub) - len, "%s%s", i > 1 ? " > " : "", crumbs[i]);
        }
        if (depth) tabs_clear();    /* deeper levels are plain lists with a path */
        else s_tabs = outer;
        int r = field_screen(depth ? crumbs[depth] : "All values", depth ? sub : "Super Mario Odyssey", f, n,
                             &sels[depth], "Turn all on");
        if (fields_changed(f, n)) {
            bymlview_apply(stack[depth], f, n);
            *dirty = true;
        }
        if (r >= 0 && r < n && depth < BYML_MAX_DEPTH && byml_is_container(&stack[depth]->kids[r])) {
            snprintf(crumbs[depth + 1], sizeof(crumbs[0]), "%.40s", f[r].label);
            stack[depth + 1] = &stack[depth]->kids[r];
            sels[++depth] = 0;
        } else if (r == FE_SAVE) {
            out = FE_SAVE;
            depth = -1;
        } else if (r == FE_BACK) {
            depth--;
        } else if (depth == 0 && r < FE_SAVE) {
            out = r;      /* page move or Unlock all */
            depth = -1;
        }
        free(f);
    }
    s_tabs = outer;
    return out;
}

/* Unlock all: every item list at once. */
static void smo_unlock(SmoSave *s, bool *dirty)
{
    if (!unlock_ask()) return;
    int changed = 0, missing = 0;
    for (int c = 0; c < SMO_CAT_COUNT; c++) {
        if (!smo_cat_present(s, c)) continue;
        Field *f = NULL;
        int fc = smo_cat_fields(s, c, &f);
        int k = fc > 0 ? field_bulk(f, fc) : 0;
        if (k > 0) {
            int miss = smo_cat_apply(s, c, f, fc);
            if (miss > 0) missing += miss;
            changed += k;
            *dirty = true;
        }
        free(f);
    }
    unlock_done(changed);
    if (missing > 0)
        ui_message("Some lists are full", "%d item(s) didn't fit, because this save's lists have no free slots left.", missing);
}

/* Leaving an editor: true when it's fine to go (nothing unsaved, or the user agreed to lose it). */
static bool may_leave(bool dirty)
{
    return g_quit || !dirty || ui_confirm("Discard changes?", "Discard", "Your unsaved changes will be lost.");
}

static void smo_save(EditCtx *ctx, const char *path, SmoSave *s, u8 *orig, bool *dirty)
{
    u8 *now = NULL;
    char err[160];
    if (!smo_build(s, orig, &now, err, sizeof(err))) { ui_message("Can't save", "%s\n\nNothing was written.", err); return; }
    char what[PATH_LEN + 96];
    snprintf(what, sizeof(what), "Write your changes to %s? The checksum is fixed for you.", path);
    if (write_diff(ctx, path, orig, now, s->size, what)) *dirty = false;
    else if (!memcmp(orig, now, s->size)) *dirty = false;
    free(now);
}

void collect_smo(EditCtx *ctx, const char *path, const char *name)
{
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", "%s couldn't be read.", name); return; }
    SmoSave s;
    char err[160];
    if (!smo_load(orig, size, &s, err, sizeof(err))) {
        ui_message("Can't open this file", "%s\n\nThe hex editor can still open it.", err);
        free(orig);
        return;
    }
    if (!s.crc_ok)
        ui_message("Checksum didn't match", "%s's stored checksum is wrong already. It will be fixed when you save.", name);
    bool dirty = false;
    int sel = 0;
    skin_enter("Super Mario Odyssey");
    const bool tabs = skin_nav() == SKIN_NAV_TABS;
    /* Tab mode: the item pages, then All values, left and right like the game's pause pages. */
    const char *names[SMO_CAT_COUNT + 1];
    int cats[SMO_CAT_COUNT], nc = 0, page = 0;
    for (int c = 0; c < SMO_CAT_COUNT; c++)
        if (smo_cat_present(&s, c)) { cats[nc] = c; names[nc++] = smo_cat_name(c); }
    names[nc] = "All values";
    while (!g_quit) {
        bool save = false;
        if (tabs) {
            tabs_set(names, nc + 1, page);
            int r = page < nc ? smo_category(&s, cats[page], &dirty) : smo_all_values(&s, &dirty);
            tabs_clear();
            int np = tabs_next_page(r, page, nc + 1);
            if (np >= 0) { page = np; continue; }
            if (r == FE_UNLOCK) { smo_unlock(&s, &dirty); continue; }
            if (r == FE_BACK) { if (may_leave(dirty)) break; continue; }
            save = r == FE_SAVE;
        } else {
            UiItem items[SMO_CAT_COUNT + 3];
            int ids[SMO_CAT_COUNT + 3], n = 0;
            char vals[SMO_CAT_COUNT][24];
            for (int c = 0; c < SMO_CAT_COUNT; c++) {
                if (!smo_cat_present(&s, c)) continue;
                Field *f = NULL;
                int fc = smo_cat_fields(&s, c, &f);
                if (fc < 0) fc = 0;
                if (c == SMO_COINS && fc == 1) snprintf(vals[c], sizeof(vals[c]), "%" PRId64, f[0].value);
                else count_text(f, fc, vals[c], sizeof(vals[c]));
                free(f);
                items[n] = (UiItem){ smo_cat_name(c), vals[c], TONE_ACCENT, -1 };
                ids[n++] = c;
            }
            items[n] = (UiItem){ UNLOCK_LABEL, "Coins and every item list", TONE_ACCENT, -1 };            ids[n++] = 102;
            items[n] = (UiItem){ "All values (moons, coins, captures and more)", NULL, TONE_DIM, -1 }; ids[n++] = 100;
            items[n] = (UiItem){ "Save changes", dirty ? "Not saved yet" : NULL, TONE_OK, -1 };       ids[n++] = 101;
            char sub[160];
            snprintf(sub, sizeof(sub), "%s - %s", ctx->save->user, name);
            int r = ui_menu("Super Mario Odyssey", sub, items, n, sel, NULL, NULL);
            if (r < 0) {
                if (may_leave(dirty)) break;
                continue;
            }
            sel = r;
            if (ids[r] == 102) { smo_unlock(&s, &dirty); continue; }
            if (ids[r] == 100) save = smo_all_values(&s, &dirty) == FE_SAVE;
            else if (ids[r] == 101) save = true;
            else save = smo_category(&s, ids[r], &dirty) == FE_SAVE;
        }
        if (save && !g_quit) {
            if (dirty) smo_save(ctx, path, &s, orig, &dirty);
            else ui_message("Nothing to save", "You haven't changed anything yet.");
        }
    }
    skin_leave();
    smo_free(&s);
    free(orig);
}

/* ---------- Mario Kart 8 Deluxe ---------- */

void collect_mk8(EditCtx *ctx, const char *path)
{
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", MK8_FILE " couldn't be read."); return; }
    char err[200];
    if (!mk8_check(orig, size, err, sizeof(err))) {
        ui_message("Can't open this file", "%s", err);
        free(orig);
        return;
    }
    u8 *now = malloc(size);
    if (!now) { free(orig); ui_message("Out of memory", "Couldn't open the save."); return; }
    memcpy(now, orig, size);
    ui_message("Check one number first",
               "These stat positions come from 2018 research. Newer game updates may have moved them.\n\n"
               "Open \"Coins and driving stats\" and compare Coins with the coin count the game shows. "
               "If it's different, go back without saving.");
    bool dirty = false;
    int sel = 0, page = 0;
    skin_enter("Mario Kart 8 Deluxe");
    const bool tabs = skin_nav() == SKIN_NAV_TABS;
    const char *names[MK8_GROUPS];
    for (int g = 0; g < MK8_GROUPS; g++) names[g] = mk8_group_name(g);
    while (!g_quit) {
        int r;
        bool save = false;
        if (tabs) {
            r = page;
        } else {
            UiItem items[MK8_GROUPS + 2];
            for (int g = 0; g < MK8_GROUPS; g++) items[g] = (UiItem){ mk8_group_name(g), NULL, TONE_DIM, -1 };
            items[MK8_GROUPS] = (UiItem){ UNLOCK_LABEL, UNLOCK_HINT, TONE_ACCENT, -1 };
            items[MK8_GROUPS + 1] = (UiItem){ "Save changes", dirty ? "Not saved yet" : NULL, TONE_OK, -1 };
            r = ui_menu("Mario Kart 8 Deluxe", ctx->save->user, items, MK8_GROUPS + 2, sel, NULL, NULL);
            if (r < 0) {
                if (may_leave(dirty)) break;
                continue;
            }
            sel = r;
            save = r == MK8_GROUPS + 1;
        }
        if (r < MK8_GROUPS) {
            Field *f = NULL;
            int n = mk8_fields(now, size, r, &f);
            if (n < 0) { ui_message("Out of memory", "Couldn't open this list."); if (!tabs) continue; n = 0; f = NULL; }
            int fs = 0;
            if (tabs) tabs_set(names, MK8_GROUPS, page);
            int fr = field_screen(mk8_group_name(r), "Mario Kart 8 Deluxe", f, n, &fs, "Max all");
            tabs_clear();
            if (fields_changed(f, n)) {
                mk8_apply(now, size, r, f, n);
                dirty = true;
            }
            free(f);
            save = fr == FE_SAVE;
            if (tabs) {
                int np = tabs_next_page(fr, page, MK8_GROUPS);
                if (np >= 0) { page = np; continue; }
                if (fr == FE_UNLOCK) r = MK8_GROUPS;
                else if (fr == FE_BACK) { if (may_leave(dirty)) break; continue; }
            }
        }
        if (r == MK8_GROUPS) {
            if (!unlock_ask()) continue;
            int changed = 0;
            for (int g = 0; g < MK8_GROUPS; g++) {
                Field *f = NULL;
                int n = mk8_fields(now, size, g, &f);
                int c = n > 0 ? field_bulk(f, n) : 0;
                if (c > 0) { mk8_apply(now, size, g, f, n); changed += c; dirty = true; }
                free(f);
            }
            unlock_done(changed);
            continue;
        }
        if (!save || g_quit) continue;
        if (!dirty) { ui_message("Nothing to save", "You haven't changed anything yet."); continue; }
        if (!ui_confirm("Do the numbers match?", "They match",
                        "Did Coins (before your change) match the coin count the game shows? If not, these "
                        "positions don't fit your game version and saving could damage the save."))
            continue;
        mk8_fix_crc(now, size);
        char what[PATH_LEN + 96];
        snprintf(what, sizeof(what), "Write your changes to %s? The checksum is fixed for you.", path);
        if (write_diff(ctx, path, orig, now, size, what) || !memcmp(orig, now, size)) dirty = false;
    }
    skin_leave();
    free(now);
    free(orig);
}

/* ---------- games that use the shared group screen (games.h) ---------- */

/* Turns the edited buffer into the bytes to write (same size as the file). */
typedef GameBuildFn BuildFn;

/* orig and size are the file as it is now; they change when a write changes the file's size
 * (only allowed with may_resize). */
static void group_loop(EditCtx *ctx, const char *path, const char *name, const GameMod *m,
                       u8 **origp, size_t *sizep, u8 *w, size_t wn, BuildFn build, const char *check_q,
                       bool may_resize)
{
    bool dirty = false;
    int sel = 0, page = 0;
    UiItem *items = calloc((size_t)m->groups + 2, sizeof(*items));
    char (*vals)[24] = calloc((size_t)m->groups + 1, sizeof(*vals));
    const int unlock_row = m->groups, save_row = m->groups + 1;
    if (!items || !vals) { free(items); free(vals); ui_message("Out of memory", "Couldn't open the editor."); return; }
    skin_enter(m->title);
    int nav = m->groups > 0 ? skin_nav() : SKIN_NAV_MENU;
    if (nav == SKIN_NAV_APPS && m->groups + 2 > SKIN_APPS_MAX) nav = SKIN_NAV_MENU;   /* too many for the phone */
    while (!g_quit) {
        int r;
        if (nav == SKIN_NAV_TABS) {
            r = page;   /* straight onto the page, like the game's own menu */
        } else {
            for (int g = 0; g < m->groups; g++) {
                Field *f = NULL;
                int n = m->fields(w, wn, g, &f);
                free(f);
                if (n > 0) snprintf(vals[g], sizeof(vals[g]), "%d value%s", n, n == 1 ? "" : "s");
                else snprintf(vals[g], sizeof(vals[g]), "Nothing to change");
                items[g] = (UiItem){ m->group_names[g], vals[g], n > 0 ? TONE_ACCENT : TONE_DIM, -1 };
            }
            items[unlock_row] = (UiItem){ UNLOCK_LABEL, UNLOCK_HINT, TONE_ACCENT, -1 };
            items[save_row] = (UiItem){ "Save changes", dirty ? "Not saved yet" : NULL, TONE_OK, -1 };
            char sub[160];
            snprintf(sub, sizeof(sub), "%s - %s", ctx->save->user, name);
            r = nav == SKIN_NAV_APPS ? skin_apps(m->title, sub, items, m->groups + 2, sel)
                                     : ui_menu(m->title, sub, items, m->groups + 2, sel, NULL, NULL);
            if (r < 0) {
                if (may_leave(dirty)) break;
                continue;
            }
            sel = r;
        }
        bool save = r == save_row;
        if (r >= 0 && r < m->groups) {
            Field *f = NULL;
            int n = m->fields(w, wn, r, &f);
            if (n < 0) { ui_message("Out of memory", "Couldn't open this list."); if (nav != SKIN_NAV_TABS) continue; n = 0; f = NULL; }
            if (n == 0 && nav != SKIN_NAV_TABS) {
                free(f);
                ui_message(m->group_names[r], "This save has nothing in this list that can be changed safely.");
                continue;
            }
            int fs = 0;
            if (nav == SKIN_NAV_TABS) tabs_set(m->group_names, m->groups, page);
            int fr = field_screen(m->group_names[r], m->title, f, n, &fs, m->bulk);
            tabs_clear();
            if (fields_changed(f, n)) {
                int miss = game_apply(m, w, wn, r, f, n);
                if (miss > 0) missed_message(miss);
                dirty = true;
            }
            free(f);
            save = fr == FE_SAVE;
            if (nav == SKIN_NAV_TABS) {
                int np = tabs_next_page(fr, page, m->groups);
                if (np >= 0) { page = np; continue; }
                if (fr == FE_UNLOCK) r = unlock_row;
                else if (fr == FE_BACK) { if (may_leave(dirty)) break; continue; }
            }
        }
        if (r == unlock_row) {
            if (!unlock_ask()) continue;
            int changed = 0, missed = 0;
            bool oom = false;
            for (int g = 0; g < m->groups; g++) {
                Field *f = NULL;
                int n = m->fields(w, wn, g, &f);
                if (n < 0) { oom = true; continue; }
                int c = n > 0 ? field_bulk(f, n) : 0;
                if (c > 0) {
                    int miss = game_apply(m, w, wn, g, f, n);
                    if (miss > 0) missed += miss;
                    changed += c - (miss > 0 ? miss : 0);
                    dirty = true;
                }
                free(f);
            }
            if (oom) ui_message("Out of memory", "Some lists couldn't be unlocked.");
            if (missed > 0) missed_message(missed);
            if (changed > 0 || missed == 0) unlock_done(changed);
            continue;
        }
        if (!save || g_quit) continue;
        if (!dirty) { ui_message("Nothing to save", "You haven't changed anything yet."); continue; }
        if (check_q && !ui_confirm("Do the numbers match?", "They match", "%s", check_q)) continue;
        u8 *out = w;
        size_t outn = wn;
        char err[200] = "";
        if (build && !build(w, wn, &out, &outn, err, sizeof(err))) {
            ui_message("Can't save", "%s\n\nNothing was written.", err);
            continue;
        }
        char what[PATH_LEN + 200];
        snprintf(what, sizeof(what), "Write your changes to %s?%s%s", path, m->save_note[0] ? " " : "", m->save_note);
        if (outn == *sizep) {
            if (write_diff(ctx, path, *origp, out, outn, what) || !memcmp(*origp, out, outn)) dirty = false;
        } else if (!may_resize) {
            ui_message("Can't save", "The new file came out a different size. Nothing was written.");
        } else {
            u8 *copy = malloc(outn);
            if (!copy) {
                ui_message("Out of memory", "Nothing was written.");
            } else if (edit_write_file(ctx, path, out, outn, *sizep, what)) {
                memcpy(copy, out, outn);
                free(*origp);
                *origp = copy;
                *sizep = outn;
                dirty = false;
            } else {
                free(copy);
            }
        }
        if (out != w) free(out);
    }
    skin_leave();
    free(items);
    free(vals);
}

/* Animal Crossing: personal.dat can only be read with its personalHeader.dat, so the editor gets both
 * as one buffer, and only personal.dat is written. */
static void collect_acnh(EditCtx *ctx, const char *path, const char *name)
{
    char hpath[PATH_LEN];
    size_t pl = strlen(path);
    if (pl < 4 || strcmp(path + pl - 4, ".dat") != 0 || pl + 7 >= sizeof(hpath)) {
        ui_message("Can't read the save", "%s isn't a personal.dat file.", name);
        return;
    }
    memcpy(hpath, path, pl - 4);
    memcpy(hpath + pl - 4, "Header.dat", 11);
    size_t size, hsize;
    u8 *orig = read_file(path, &size);
    u8 *hdr = orig ? read_file(hpath, &hsize) : NULL;
    if (!orig || !hdr) {
        ui_message("Can't read the save", "%s or its personalHeader.dat couldn't be read.", name);
        free(orig);
        return;
    }
    char err[300];
    u8 *both = hsize == ACNH_HDR && size <= SIZE_MAX - ACNH_HDR ? malloc(ACNH_HDR + size) : NULL;
    u8 *w = NULL;
    size_t wn = 0;
    if (hsize != ACNH_HDR) {
        ui_message("Can't open this file", "personalHeader.dat is %zu bytes instead of %d.\n\nBack up and restore still work.",
                   hsize, ACNH_HDR);
    } else if (!both) {
        ui_message("Out of memory", "Couldn't open the editor.");
    } else {
        memcpy(both, hdr, ACNH_HDR);
        memcpy(both + ACNH_HDR, orig, size);
        if (!game_open(&MOD_ACNH, both, ACNH_HDR + size, &w, &wn, err, sizeof(err)))
            ui_message("Can't open this file", "%s\n\nBack up and restore still work.", err);
        else
            group_loop(ctx, path, name, &MOD_ACNH, &orig, &size, w, wn, MOD_ACNH.build, NULL, false);
    }
    free(w);
    free(both);
    free(hdr);
    free(orig);
}

void collect_game(EditCtx *ctx, const char *path, const char *name, const GameMod *m)
{
    if (m == &MOD_ACNH) { collect_acnh(ctx, path, name); return; }
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", "%s couldn't be read.", name); return; }
    char err[300];
    u8 *w = NULL;
    size_t wn = 0;
    if (!game_open(m, orig, size, &w, &wn, err, sizeof(err))) {
        ui_message("Can't open this file", "%s\n\nBack up and restore still work.", err);
    } else {
        group_loop(ctx, path, name, m, &orig, &size, w, wn, m->build, NULL, m->build != NULL);
    }
    free(w);
    free(orig);
}

/* ---------- Splatoon 2: decrypt, edit, encrypt and sign again ---------- */

static bool splat2_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    u8 rnd[32];
    if (!plat_random(rnd, sizeof(rnd))) { snprintf(err, errsz, "Couldn't get random numbers for the new key."); return false; }
    int e = splat2_encode_checked(w, wn, rnd, out, outn);
    if (e != S2_OK) { snprintf(err, errsz, "Encrypting the save failed: %s", splat2_err(e)); return false; }
    return true;
}

void collect_splat2(EditCtx *ctx, const char *path, const char *ban_warning)
{
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", "save.dat couldn't be read."); return; }
    u8 *plain = NULL;
    size_t pn = 0;
    int e = splat2_decode(orig, size, &plain, &pn);
    char err[300];
    if (e != S2_OK) {
        ui_message("Can't open this save", "%s\n\nThe save wasn't changed. Back up and restore still work.", splat2_err(e));
    } else if (!MOD_SPLAT2.check(plain, pn, err, sizeof(err))) {
        ui_message("Can't edit this save", "%s", err);
    } else {
        ui_message("Before you edit", "%s\n\nThis save's signature checked out, so it decrypted correctly. "
                   "Still, open \"Money, snails and level\" and compare Money and Level with the game before saving.",
                   ban_warning);
        group_loop(ctx, path, "save.dat", &MOD_SPLAT2, &orig, &size, plain, pn, splat2_build,
                   "Did Money and Level (before your changes) match what the game shows? If not, don't save.", false);
    }
    free(plain);
    free(orig);
}

/* ---------- Splatoon 3: key table from the player's own game, then decrypt, edit, encrypt ---------- */

static u32 s3_table[S3_TABLE_N];
#define S3_MAIN_MAX (256u * 1024u * 1024u)
static const u8 S3_KT_MAGIC[4] = { 'S', '3', 'K', 'T' };
#define S3_TITLE_ID 0x0100C2500FC20000ULL

static bool s3_path(char *out, size_t outsz, const char *file)
{
    int r = snprintf(out, outsz, "%s/splatoon3/%s", plat_app_dir(), file);
    return r > 0 && (size_t)r < outsz;
}

static bool s3_load_table_from(const char *name, u32 t[S3_TABLE_N])
{
    char p[PATH_LEN];
    u8 b[4 + 4 * S3_TABLE_N + 1];
    if (!s3_path(p, sizeof(p), name)) return false;
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    size_t got = fread(b, 1, sizeof(b), f);
    fclose(f);
    if (got != sizeof(b) - 1 || memcmp(b, S3_KT_MAGIC, 4) != 0) return false;
    for (int k = 0; k < S3_TABLE_N; k++) t[k] = le32(b + 4 + 4 * k);
    return true;
}

static bool s3_load_table(u32 t[S3_TABLE_N]) { return s3_load_table_from("key_table.bin", t); }

/* The table read from the running game is kept apart until it has opened a save. */
#define S3_RUNNING_TABLE "key_table_from_game.bin"

static bool s3_store_table_as(const char *name, const u32 t[S3_TABLE_N])
{
    char dir[PATH_LEN], p[PATH_LEN];
    u8 b[4 + 4 * S3_TABLE_N];
    if (!s3_path(dir, sizeof(dir), "") || !s3_path(p, sizeof(p), name) || fs_mkdirs(dir) != 0) return false;
    memcpy(b, S3_KT_MAGIC, 4);
    for (int k = 0; k < S3_TABLE_N; k++) put32(b + 4 + 4 * k, t[k]);
    FILE *f = fopen(p, "wb");
    if (!f) return false;
    bool ok = fwrite(b, 1, sizeof(b), f) == sizeof(b);
    if (fclose(f) != 0) ok = false;
    if (!ok) remove(p);
    return ok;
}

static bool s3_store_table(const u32 t[S3_TABLE_N]) { return s3_store_table_as("key_table.bin", t); }

static u8 *s3_read_main(const char *path, size_t *n)
{
    struct stat st;
    *n = 0;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (u64)st.st_size > S3_MAIN_MAX) return NULL;
    u8 *b = malloc((size_t)st.st_size);
    FILE *f = b ? fopen(path, "rb") : NULL;
    size_t got = f ? fread(b, 1, (size_t)st.st_size, f) : 0;
    if (f) fclose(f);
    if (got != (size_t)st.st_size) { free(b); return NULL; }
    *n = got;
    return b;
}

/* ---------- main and RSDB from an nxdumptool dump on the SD card ----------
 * The app can't open the game's program itself (the system lets only its own loader do that), so it
 * looks for the files nxdumptool dumps, by name, wherever nxdumptool put them. */
#define S3_FIND_MAX    12
#define S3_SCAN_DEPTH  8
#define S3_SCAN_BUDGET 200000   /* directory entries looked at, at most */
#define S3_QUEUE_MAX   4096     /* folders waiting to be looked in, at most */

typedef struct { char path[PATH_LEN]; time_t mtime; } S3Found;
typedef struct { S3Found f[S3_FIND_MAX]; int n, budget; bool more; } S3Finds;

static bool s3_name_is_dump_dir(const char *n)
{
    char low[64];
    size_t i = 0;
    for (; n[i] && i < sizeof(low) - 1; i++) low[i] = (char)(n[i] >= 'A' && n[i] <= 'Z' ? n[i] + 32 : n[i]);
    low[i] = '\0';
    return strstr(low, "nxdt") || strstr(low, "nxdump");
}

/* Breadth first from top, so a main a few folders down is found before the thousands of files in a
 * RomFS dump; once a folder level has a match, deeper levels aren't searched. */
static void s3_scan(const char *top, int max_depth, const char *name, bool want_dir, S3Finds *out)
{
    char **q = calloc(S3_QUEUE_MAX, sizeof(*q));
    if (!q) return;
    int head = 0, tail = 0, level_end, depth = 0;
    q[tail++] = strdup(top);
    level_end = tail;
    bool found_here = false;
    while (head < tail && out->budget > 0) {
        char *dir = q[head];
        q[head++] = NULL;
        DIR *d = dir ? opendir(dir) : NULL;
        struct dirent *de;
        while (d && (de = readdir(d)) && out->budget > 0) {
            out->budget--;
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            bool match = !strcmp(de->d_name, name);
            bool maybe_dir = de->d_type == DT_DIR || de->d_type == DT_UNKNOWN;
            if (!match && !maybe_dir) continue;
            char p[PATH_LEN];
            struct stat st;
            if (!path_join(p, sizeof(p), dir, de->d_name) || stat(p, &st) != 0) continue;
            bool isdir = S_ISDIR(st.st_mode);
            if (match && isdir == want_dir && (isdir || S_ISREG(st.st_mode))) {
                found_here = true;
                if (out->n < S3_FIND_MAX) {
                    snprintf(out->f[out->n].path, sizeof(out->f[out->n].path), "%s", p);
                    out->f[out->n].mtime = st.st_mtime;
                    out->n++;
                } else {
                    out->more = true;
                }
                continue;
            }
            if (isdir && depth < max_depth) {
                if (tail < S3_QUEUE_MAX) q[tail++] = strdup(p);
                else out->more = true;
            }
        }
        if (d) closedir(d);
        free(dir);
        if (head == level_end) {   /* one folder level done */
            if (found_here) break;
            depth++;
            level_end = tail;
        }
    }
    for (int i = head; i < tail; i++) free(q[i]);
    free(q);
}

static int s3_newest_first(const void *a, const void *b)
{
    time_t x = ((const S3Found *)a)->mtime, y = ((const S3Found *)b)->mtime;
    return x < y ? 1 : x > y ? -1 : 0;
}

/* Every file (or folder) called name in the app's splatoon3 folder and in nxdumptool's folders on
 * the SD card (any top-level folder whose name has "nxdt" or "nxdump" in it, also inside /switch),
 * newest first. */
static void s3_find(const char *name, bool want_dir, S3Finds *out)
{
    memset(out, 0, sizeof(*out));
    out->budget = S3_SCAN_BUDGET;
    char p[PATH_LEN];
    if (s3_path(p, sizeof(p), "")) s3_scan(p, 0, name, want_dir, out);   /* only its top level */
    const char *tops[2] = { plat_sd_root(), plat_switch_dir() };
    for (int t = 0; t < 2; t++) {
        DIR *d = opendir(tops[t]);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d))) {
            if (!s3_name_is_dump_dir(de->d_name)) continue;
            struct stat st;
            if (path_join(p, sizeof(p), tops[t], de->d_name) && stat(p, &st) == 0 && S_ISDIR(st.st_mode))
                s3_scan(p, S3_SCAN_DEPTH, name, want_dir, out);
        }
        closedir(d);
    }
    if (out->n > 1) qsort(out->f, (size_t)out->n, sizeof(out->f[0]), s3_newest_first);
}


/* Keeps the ability names, if they look right. */
static void s3_keep_abilities(const char *t)
{
    char p[PATH_LEN];
    s32 v;
    if (!s3_path(p, sizeof(p), "abilities.txt") || !s3_enum_value(t, "MainInk_Save", 12, &v) || v != 0) return;
    FILE *f = fopen(p, "wb");
    if (!f) return;
    size_t len = strlen(t);
    bool wrote = fwrite(t, 1, len, f) == len;
    if (fclose(f) != 0 || !wrote) remove(p);
}

bool collect_splat3_running(void)
{
    size_t n = 0;
    u32 off[3], size[3];
    bool running = false;
    char err[300] = "";
    ui_busy("Looking for Splatoon 3 running...");
    u8 *img = plat_running_main(S3_TITLE_ID, &n, off, size, &running, err, sizeof(err));
    if (!running) return false;
    if (img) {
        ui_busy("Reading the key from Splatoon 3...");
        u32 t[S3_TABLE_N];
        char *ab = calloc(1, S3_ENUM_MAX + 1);
        char aerr[200];
        bool tok = splat3_table_from_image(img, n, off, size, t, err, sizeof(err));
        bool aok = ab && splat3_abilities_from_image(img, n, off, size, ab, S3_ENUM_MAX + 1, aerr, sizeof(aerr));
        free(img);
        char dir[PATH_LEN];
        if (aok && s3_path(dir, sizeof(dir), "") && fs_mkdirs(dir) == 0) s3_keep_abilities(ab);
        free(ab);
        if (tok && s3_store_table_as(S3_RUNNING_TABLE, t)) {
            ui_message("Key read from Splatoon 3",
                       "The save's key was read from the game that's running. The save can't be opened while the game "
                       "runs, so:\n\n1. Press Home, then X, to close Splatoon 3.\n2. Open Edit collectables again.\n\n"
                       "The key is checked against your save's checksum before anything is changed, so a wrong key "
                       "can't be used. The game itself wasn't changed.");
            return true;
        }
        if (tok) snprintf(err, sizeof(err), "The key couldn't be written to the SD card.");
    }
    ui_message("Can't read the key from Splatoon 3",
               "Splatoon 3 is running, but the app couldn't read the save's key from it. Nothing was changed.\n\n"
               "Details: %s\n\nThe save can't be opened while the game runs: press Home, then X, to close it.", err);
    return true;
}

/* The ability names, kept from the main file (gear records need them). NULL if not known. */
static char *s3_abilities(void)
{
    char p[PATH_LEN], err[300];
    if (!s3_path(p, sizeof(p), "abilities.txt")) return NULL;
    char *t = calloc(1, S3_ENUM_MAX + 1);
    if (!t) return NULL;
    FILE *f = fopen(p, "rb");
    if (f) {
        size_t got = fread(t, 1, S3_ENUM_MAX + 1, f);
        fclose(f);
        s32 v;
        if (got > 0 && got <= S3_ENUM_MAX && strlen(t) == got && s3_enum_value(t, "MainInk_Save", 12, &v) && v == 0) return t;
    }
    S3Finds *mains = malloc(sizeof(*mains));
    bool ok = false;
    if (mains) {
        s3_find("main", false, mains);
        for (int i = 0; i < mains->n && !ok; i++) {
            size_t mn;
            ui_busy("Reading the ability list from main...");
            u8 *m = s3_read_main(mains->f[i].path, &mn);
            ok = m && splat3_abilities_from_main(m, mn, t, S3_ENUM_MAX + 1, err, sizeof(err));
            free(m);
        }
        free(mains);
    }
    s32 v;
    if (!ok || !s3_enum_value(t, "MainInk_Save", 12, &v) || v != 0) { free(t); return NULL; }
    f = fopen(p, "wb");
    if (f) {
        size_t len = strlen(t);
        bool wrote = fwrite(t, 1, len, f) == len;
        if (fclose(f) != 0 || !wrote) remove(p);
    }
    return t;
}

/* The game's item lists for "Unlock items": from the installed game's RSDB folder (its update
 * included), else from a copy on the SD card. On return rsdb holds the SD card path. */
static char s3_items_why[200];
static bool s3_items_load(S3Items *it, char *rsdb, size_t rsdbsz)
{
    struct stat st;
    char root[PATH_LEN], dir[PATH_LEN], err[400] = "";
    bool ok = false, tried = false;
    s3_items_why[0] = '\0';
    if (!plat_game_data_open(S3_TITLE_ID, root, sizeof(root))) {
        snprintf(s3_items_why, sizeof(s3_items_why), "%s", plat_game_last_error());
    } else {
        if (path_join(dir, sizeof(dir), root, "RSDB") && stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) {
            tried = true;
            char *abil = s3_abilities();
            ui_busy("Reading the item lists from the game...");
            ok = s3items_load(dir, abil, it, err, sizeof(err));
            free(abil);
        }
        plat_game_data_close();
    }
    bool have_copy = s3_path(rsdb, rsdbsz, "RSDB") && stat(rsdb, &st) == 0 && S_ISDIR(st.st_mode);
    if (!s3_path(rsdb, rsdbsz, "RSDB")) rsdb[0] = '\0';
    if (ok) return true;
    if (have_copy) {
        char *abil = s3_abilities();
        ui_busy("Reading the game's item lists...");
        ok = s3items_load(rsdb, abil, it, err, sizeof(err));
        free(abil);
    }
    if (!ok) {   /* an RSDB folder in an nxdumptool RomFS dump, newest first */
        S3Finds *dirs = malloc(sizeof(*dirs));
        if (dirs) {
            ui_busy("Looking for the game's item lists on the SD card...");
            s3_find("RSDB", true, dirs);
            char *abil = dirs->n ? s3_abilities() : NULL;
            for (int i = 0; i < dirs->n && !ok; i++) {
                if (have_copy && !strcmp(dirs->f[i].path, rsdb)) continue;
                tried = true;
                ui_busy("Reading the game's item lists...");
                ok = s3items_load(dirs->f[i].path, abil, it, err, sizeof(err));
            }
            free(abil);
            free(dirs);
        }
    }
    if (!ok && (tried || have_copy)) ui_message("Can't read the item lists", "%s\n\nThe other values can still be edited.", err);
    return ok;
}

static bool splat3_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (wn != sizeof(S3Work)) { snprintf(err, errsz, "Internal error."); return false; }
    const S3Work *s = (const S3Work *)(const void *)w;
    u32 seed;
    if (!plat_random(&seed, sizeof(seed))) { snprintf(err, errsz, "Couldn't get a random number for the new seed."); return false; }
    int e = splat3_encode_checked(s3_table, seed, s->plain, s->pn, out, outn);
    if (e != S3_OK) { snprintf(err, errsz, "Encrypting the save failed: %s", splat3_err(e)); return false; }
    return true;
}

void collect_splat3(EditCtx *ctx, const char *path, const char *ban_warning)
{
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", "save.dat couldn't be read."); return; }
    u8 *plain = NULL;
    size_t pn = 0;
    int e = S3_BAD_CHECK;
    bool had_table = s3_load_table(s3_table);
    if (had_table) e = splat3_decode(s3_table, orig, size, &plain, &pn);
    if (e == S3_BAD_CHECK && s3_load_table_from(S3_RUNNING_TABLE, s3_table)) {
        /* read from the running game earlier: keep it once it has opened this save */
        e = splat3_decode(s3_table, orig, size, &plain, &pn);
        if (e == S3_OK && s3_store_table(s3_table)) {
            char p[PATH_LEN];
            if (s3_path(p, sizeof(p), S3_RUNNING_TABLE)) remove(p);
            ui_message("Key table found", "The key read from Splatoon 3 opened this save, so it's the right one. It's kept on "
                       "the SD card now.");
        }
    }

    if (e == S3_BAD_CHECK) {
        char err[300] = "", used[PATH_LEN] = "", gr_why[600] = "";
        int tried = 0;
        bool table_ok = false;
        /* First main straight from Splatoon 3 on this Switch (nxdumptool's way, with prod.keys). */
        {
            u8 *gm = NULL;
            size_t gmn = 0;
            ui_busy("Reading main from Splatoon 3 on this Switch...");
            if (gameread_exefs_file(S3_TITLE_ID, "main", (size_t)256 << 20, &gm, &gmn, gr_why, sizeof(gr_why))) {
                if (!splat3_table_from_main(gm, gmn, s3_table, err, sizeof(err))) {
                    snprintf(gr_why, sizeof(gr_why), "%s", err);
                } else {
                    e = splat3_decode(s3_table, orig, size, &plain, &pn);
                    if (e != S3_BAD_CHECK) {
                        table_ok = true;
                        snprintf(used, sizeof(used), "Splatoon 3 on this Switch");
                    } else {
                        snprintf(gr_why, sizeof(gr_why), "Splatoon 3 on this Switch is another version than this save. "
                                 "Update the game, play it once, then try again.");
                    }
                }
                char *ab = calloc(1, S3_ENUM_MAX + 1), dir[PATH_LEN], aerr[200];
                if (ab && splat3_abilities_from_main(gm, gmn, ab, S3_ENUM_MAX + 1, aerr, sizeof(aerr)) &&
                    s3_path(dir, sizeof(dir), "") && fs_mkdirs(dir) == 0)
                    s3_keep_abilities(ab);
                free(ab);
                free(gm);
            }
        }
        /* Then main from the SD card: a copy in the app's folder, or wherever nxdumptool dumped it, newest first */
        S3Finds *mains = table_ok ? NULL : malloc(sizeof(*mains));
        if (!table_ok && !mains) { ui_message("Can't open this save", "Not enough memory. Nothing was changed."); free(orig); return; }
        if (mains) {
        if (!mains) { ui_message("Can't open this save", "Not enough memory. Nothing was changed."); free(orig); return; }
        ui_busy("Looking for main on the SD card...");
        s3_find("main", false, mains);
        }
        for (int i = 0; mains && i < mains->n && !table_ok; i++) {
            size_t mn = 0;
            ui_busy("Reading main...");
            u8 *m = s3_read_main(mains->f[i].path, &mn);
            tried++;
            if (!m) { snprintf(err, sizeof(err), "%s couldn't be read, or it's bigger than 256 MB.", mains->f[i].path); continue; }
            if (splat3_table_from_main(m, mn, s3_table, err, sizeof(err))) {
                e = splat3_decode(s3_table, orig, size, &plain, &pn);
                if (e != S3_BAD_CHECK) {
                    table_ok = true;
                    snprintf(used, sizeof(used), "%s", mains->f[i].path);
                } else {
                    snprintf(err, sizeof(err), "%s is from another game version than this save. Dump it again after "
                             "updating the game.", mains->f[i].path);
                }
            }
            free(m);
        }
        bool more = mains && mains->more;
        free(mains);
        if (!table_ok) {
            char found[420];
            if (!tried) snprintf(found, sizeof(found), "No main file was found on the SD card.");
            else if (tried == 1) snprintf(found, sizeof(found), "%s", err);
            else snprintf(found, sizeof(found), "%d main files were found, but none opened this save%s. Last: %s", tried,
                          more ? " (more were skipped)" : "", err);
            ui_message("The save's key is needed",
                       "%sThe save is locked with a key inside Splatoon 3, and it couldn't be read from the game.\n\n"
                       "From the game: %s\nOn the SD card: %s\n\n"
                       "The game is read with your console's prod.keys in /switch (made with Lockpick_RCM). Or dump "
                       "main with nxdumptool (Splatoon 3, nca / nca fs dump options, dump update, Program #0, FS "
                       "section #1: ExeFS) and the app finds it. Nothing was changed.",
                       had_table ? "The saved key doesn't open this save (the game may have been updated).\n\n" : "",
                       gr_why, found);
            free(plain);
            free(orig);
            return;
        }
        bool from_game = !strcmp(used, "Splatoon 3 on this Switch");
        if (e == S3_OK && !s3_store_table(s3_table))
            ui_message("Key table not kept", "The save opened, but the key table couldn't be written to the SD card. %s",
                       from_game ? "The app reads it from the game again next time." : "Keep main where it is for next time.");
        else if (e == S3_OK && from_game)
            ui_message("Key table found", "The key table was read from Splatoon 3 on this Switch and opened this save, so "
                       "it's the right one. It's kept on the SD card now, so the game is only read again after an update.");
        else if (e == S3_OK)
            ui_message("Key table found", "The key table in\n%s\nopened this save, so it's the right one. It's kept on the "
                       "SD card now, so main isn't needed again until a game update.", used);
    }

    char err[300];
    if (e != S3_OK) {
        ui_message("Can't open this save", "%s\n\nThe save wasn't changed. Back up and restore still work.", splat3_err(e));
    } else {
        S3Items items;
        char rsdb[PATH_LEN] = "";
        bool have_items = s3_items_load(&items, rsdb, sizeof(rsdb));
        S3Work work = { plain, pn, have_items ? &items : NULL, (s64)time(NULL) };
        Field *f0 = NULL, *f1 = NULL;
        int n0 = MOD_SPLAT3.fields((u8 *)&work, sizeof(work), 0, &f0);
        int n1 = MOD_SPLAT3.fields((u8 *)&work, sizeof(work), 1, &f1);
        free(f0);
        free(f1);
        if (!MOD_SPLAT3.check((u8 *)&work, sizeof(work), err, sizeof(err))) {
            ui_message("Can't edit this save", "%s", err);
        } else if (n0 <= 0 && n1 <= 0) {
            ui_message("Nothing to edit", "The save opened, but none of the values this editor knows are in it. Nothing was changed.");
        } else {
            u32 v = splat3_version(plain);
            char unl[2200];
            if (have_items)
                snprintf(unl, sizeof(unl), "\n\nUnlock items adds weapons, gear, banners, title words and emotes from your game's own "
                         "lists. Nintendo's servers see what you own when you play online, and owning things you haven't earned "
                         "can get the account banned.%s",
                         items.gear_ok ? "" : " Gear also needs main (read from the game, or copied to the SD card) for its ability list.");
            else
                snprintf(unl, sizeof(unl), "\n\nTo unlock weapons, gear, banners, title words and emotes, the app needs the "
                         "game's item lists. It couldn't read them from Splatoon 3 on this Switch, so dump the RomFS of "
                         "Splatoon 3 with its latest update in nxdumptool, then copy its RSDB folder to\n%s%s%s", rsdb,
                         s3_items_why[0] ? "\n\nDetails: " : "", s3_items_why);
            ui_message("Before you edit", "%s\n\nMoney, snails and Level are also kept on Nintendo's servers, so going online may put the "
                       "server's numbers back, and Nintendo may see the change.\n\nThis save's checksum checked out "
                       "(game version %u.%u.%u), so it decrypted correctly. Still, compare Money, snails and Level with the "
                       "game before saving.",
                       ban_warning, (unsigned)(v >> 16), (unsigned)((v >> 8) & 0xFF), (unsigned)(v & 0xFF));
            ui_message("Unlock items", "%s", unl + 2);
            group_loop(ctx, path, "save.dat", &MOD_SPLAT3, &orig, &size, (u8 *)&work, sizeof(work), splat3_build,
                       "Did Money, snails and Level (before your changes) match what the game shows? If not, don't save.",
                       true);
        }
        plain = work.plain;
        if (have_items) s3items_free(&items);
    }
    free(plain);
    free(orig);
}

/* ---------- Bloons TD 5: DGDATA profile, checksum fixed on save ---------- */

static bool btd5_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (wn != sizeof(Btd5Work)) { snprintf(err, errsz, "Internal error."); return false; }
    const Btd5Work *s = (const Btd5Work *)(const void *)w;
    int e = btd5_encode_checked(s->j, s->n, s->upper_hex, out, outn);
    if (e != BTD5_OK) { snprintf(err, errsz, "Encoding the profile failed: %s", btd5_err(e)); return false; }
    return true;
}

void collect_btd5(EditCtx *ctx, const char *path, const char *name)
{
    size_t size;
    u8 *orig = read_file(path, &size);
    if (!orig) { ui_message("Can't read the save", "%s couldn't be read.", name); return; }
    Btd5Work work;
    int e = btd5_decode(orig, size, &work);
    if (e != BTD5_OK) {
        ui_message("Can't open this file", "%s\n\nNothing was changed. Back up and restore still work.", btd5_err(e));
    } else {
        int total = 0;
        for (int g = 0; g < MOD_BTD5.groups; g++) {
            Field *f = NULL;
            int n = MOD_BTD5.fields((u8 *)&work, sizeof(work), g, &f);
            free(f);
            if (n > 0) total += n;
        }
        if (total == 0) {
            ui_message("Nothing to edit", "The file opened, but none of the values this editor knows are in it. Nothing was changed.");
        } else {
            ui_message("Before you edit",
                       "This file's checksum checked out, so it was read correctly. The format is known from the PC and "
                       "Android versions of Bloons TD 5, but hasn't been tried on a Switch save before, so compare "
                       "Monkey Money and Rank with the game before saving. A full backup is made first.\n\n"
                       "If your profile is linked to a Ninja Kiwi account, the game may put the account's values back.");
            group_loop(ctx, path, name, &MOD_BTD5, &orig, &size, (u8 *)&work, sizeof(work), btd5_build,
                       "Did Monkey Money and Rank (before your changes) match what the game shows? If not, don't save.", true);
        }
    }
    free(work.j);
    free(orig);
}
