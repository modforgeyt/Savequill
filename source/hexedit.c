#include "hexedit.h"
#include "games.h"
#include "backup.h"
#include "history.h"
#include "fsutil.h"
#include "settings.h"
#include "ui.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define GRID_Y   166
#define CELL_H   30
#define ROWS     15
#define HEX_X    200
#define CELL_W   40
#define ASCII_X  890
#define ASCII_W  20

u32 crc32_calc(const u8 *data, size_t len)
{
    static u32 table[256];
    static bool ready = false;
    if (!ready) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    u32 crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

/* ---------- input parsing ---------- */

static const char *skip_spaces(const char *s) { while (*s == ' ') s++; return s; }

static bool ends_clean(const char *end)
{
    end = skip_spaces(end);
    return *end == '\0';
}

bool parse_byte(const char *s, u8 *out)
{
    s = skip_spaces(s);
    if (!*s || *s == '-' || *s == '+') return false;
    char *end;
    errno = 0;
    unsigned long v = strtoul(s, &end, 16);
    if (errno || end == s || !ends_clean(end) || v > 0xFF) return false;
    *out = (u8)v;
    return true;
}

bool parse_u32_value(const char *s, u32 *out)
{
    s = skip_spaces(s);
    if (!*s || *s == '+') return false;
    char *end;
    errno = 0;
    if (*s == '-') {
        long long v = strtoll(s, &end, 10);
        if (errno || end == s + 1 || !ends_clean(end) || v < INT32_MIN || v >= 0) return false;
        *out = (u32)(s32)v;
        return true;
    }
    unsigned long long v = strtoull(s, &end, 10);
    if (errno || end == s || !ends_clean(end) || v > 0xFFFFFFFFull) return false;
    *out = (u32)v;
    return true;
}

bool parse_offset(const char *s, size_t limit, size_t *out)
{
    s = skip_spaces(s);
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!*s || *s == '-' || *s == '+') return false;
    char *end;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 16);
    if (errno || end == s || !ends_clean(end) || v >= limit) return false;
    *out = (size_t)v;
    return true;
}

/* ---------- editor state ---------- */

typedef struct {
    u8 *buf;
    size_t size;
    size_t cursor;
    size_t top_row;
    float drag;
    bool value_view;
    size_t dirty_lo, dirty_hi; /* changed range [lo, hi); empty when lo >= hi */
} Hex;

static bool is_dirty(const Hex *h) { return h->dirty_lo < h->dirty_hi; }

static void mark_dirty(Hex *h, size_t off, size_t len)
{
    if (!is_dirty(h)) { h->dirty_lo = off; h->dirty_hi = off + len; return; }
    if (off < h->dirty_lo) h->dirty_lo = off;
    if (off + len > h->dirty_hi) h->dirty_hi = off + len;
}

static size_t row_bytes(const Hex *h) { return h->value_view ? 4 : 16; }
static size_t row_count(const Hex *h) { return (h->size + row_bytes(h) - 1) / row_bytes(h); }

static void keep_cursor_visible(Hex *h)
{
    size_t row = h->cursor / row_bytes(h);
    if (row < h->top_row) h->top_row = row;
    if (row >= h->top_row + ROWS) h->top_row = row - ROWS + 1;
}

static void clamp_top(Hex *h)
{
    size_t rows = row_count(h);
    size_t max_top = rows > ROWS ? rows - ROWS : 0;
    if (h->top_row > max_top) h->top_row = max_top;
}

/* ---------- drawing ---------- */

static int hex_cell_x(int c) { return HEX_X + c * CELL_W + (c >= 8 ? 14 : 0); }

static void draw(const Hex *h, const EditCtx *ctx, const char *name)
{
    char sub[96];
    snprintf(sub, sizeof(sub), "%zu bytes%s", h->size,
             ctx->read_only ? "  -  Read-only" : is_dirty(h) ? "  -  Unsaved changes" : "");
    ui_topbar(name, sub);

    /* Values at the cursor. */
    char info[200];
    if (h->size) {
        size_t o = h->cursor;
        int n = snprintf(info, sizeof(info), "Offset 0x%zX    u8 %u", o, h->buf[o]);
        if (o + 2 <= h->size && n > 0 && (size_t)n < sizeof(info))
            n += snprintf(info + n, sizeof(info) - (size_t)n, "    u16 %u", (unsigned)(h->buf[o] | h->buf[o + 1] << 8));
        if (o + 4 <= h->size && n > 0 && (size_t)n < sizeof(info)) {
            u32 v = rd32(h->buf + o);
            float f;
            memcpy(&f, &v, sizeof(f));
            snprintf(info + n, sizeof(info) - (size_t)n, "    u32 %lu    s32 %ld    float %g",
                     (unsigned long)v, (long)(s32)v, (double)f);
        }
    } else {
        snprintf(info, sizeof(info), "This file is empty.");
    }
    gfx_text_fit(FONT_SMALL, info, 60, TOPBAR_H + 14, SCREEN_W - 120, T.accent, ALIGN_LEFT);

    char cell[32];
    int fh = gfx_font_height(FONT_SMALL);
    int ty = GRID_Y - 30;
    gfx_text(FONT_SMALL, "Offset", 60, ty, T.text_dim, ALIGN_LEFT);
    if (h->value_view) {
        gfx_text(FONT_SMALL, "Bytes", HEX_X, ty, T.text_dim, ALIGN_LEFT);
        gfx_text(FONT_SMALL, "u32", 600, ty, T.text_dim, ALIGN_RIGHT);
        gfx_text(FONT_SMALL, "s32", 820, ty, T.text_dim, ALIGN_RIGHT);
        gfx_text(FONT_SMALL, "float", 1100, ty, T.text_dim, ALIGN_RIGHT);
    } else {
        for (int c = 0; c < 16; c++) {
            snprintf(cell, sizeof(cell), "%02X", c);
            gfx_text(FONT_SMALL, cell, hex_cell_x(c) + 18, ty, T.text_dim, ALIGN_CENTER);
        }
        gfx_text(FONT_SMALL, "Text", ASCII_X, ty, T.text_dim, ALIGN_LEFT);
    }

    size_t rb = row_bytes(h);
    for (int r = 0; r < ROWS; r++) {
        size_t row = h->top_row + (size_t)r;
        size_t base = row * rb;
        if (base >= h->size) break;
        int y = GRID_Y + r * CELL_H;
        int text_y = y + (CELL_H - fh) / 2;
        bool cur_row = h->cursor / rb == row;
        if (h->value_view && cur_row) gfx_rrect(50, y, SCREEN_W - 100, CELL_H, 6, T.sel_fill);

        snprintf(cell, sizeof(cell), "%08zX", base);
        gfx_text(FONT_SMALL, cell, 60, text_y, T.text_dim, ALIGN_LEFT);

        for (size_t c = 0; c < rb && base + c < h->size; c++) {
            size_t o = base + c;
            int x = hex_cell_x((int)c);
            bool cur = o == h->cursor;
            bool changed = o >= h->dirty_lo && o < h->dirty_hi;
            if (cur) gfx_rrect(x, y + 1, 36, CELL_H - 2, 6, T.accent);
            snprintf(cell, sizeof(cell), "%02X", h->buf[o]);
            gfx_text(FONT_SMALL, cell, x + 18, text_y, cur ? T.bg : changed ? T.danger : T.text, ALIGN_CENTER);
            if (!h->value_view) {
                char ch[2] = { (h->buf[o] >= 0x20 && h->buf[o] < 0x7F) ? (char)h->buf[o] : '.', 0 };
                int ax = ASCII_X + (int)c * ASCII_W;
                if (cur) gfx_rrect(ax - 2, y + 1, ASCII_W, CELL_H - 2, 4, T.sel_fill);
                gfx_text(FONT_SMALL, ch, ax + ASCII_W / 2 - 2, text_y, T.text_dim, ALIGN_CENTER);
            }
        }
        if (h->value_view && base + 4 <= h->size) {
            u32 v = rd32(h->buf + base);
            float f;
            memcpy(&f, &v, sizeof(f));
            snprintf(cell, sizeof(cell), "%lu", (unsigned long)v);
            gfx_text(FONT_SMALL, cell, 600, text_y, T.text, ALIGN_RIGHT);
            snprintf(cell, sizeof(cell), "%ld", (long)(s32)v);
            gfx_text(FONT_SMALL, cell, 820, text_y, T.text, ALIGN_RIGHT);
            snprintf(cell, sizeof(cell), "%.6g", (double)f);
            gfx_text(FONT_SMALL, cell, 1100, text_y, T.text, ALIGN_RIGHT);
        }
    }

    /* Scroll bar. */
    size_t rows = row_count(h);
    if (rows > ROWS) {
        int area_h = ROWS * CELL_H;
        int bar_h = (int)((size_t)area_h * ROWS / rows);
        if (bar_h < 24) bar_h = 24;
        size_t max_top = rows - ROWS;
        int bar_y = GRID_Y + (int)((double)(area_h - bar_h) * (double)h->top_row / (double)max_top);
        gfx_rrect(SCREEN_W - 40, bar_y, 8, bar_h, 3, T.text_dim);
    }
}

/* Finds the byte under a touch point. */
static bool hit_byte(const Hex *h, int x, int y, size_t *out)
{
    if (y < GRID_Y || y >= GRID_Y + ROWS * CELL_H) return false;
    size_t row = h->top_row + (size_t)((y - GRID_Y) / CELL_H);
    size_t rb = row_bytes(h);
    for (size_t c = 0; c < rb; c++) {
        int cx = hex_cell_x((int)c);
        bool in_hex = x >= cx - 2 && x < cx + CELL_W - 2;
        bool in_ascii = !h->value_view && x >= ASCII_X + (int)c * ASCII_W - 2 && x < ASCII_X + (int)(c + 1) * ASCII_W - 2;
        if (in_hex || in_ascii) {
            size_t o = row * rb + c;
            if (o >= h->size) return false;
            *out = o;
            return true;
        }
    }
    if (h->value_view && x >= 50 && x < SCREEN_W - 50) { /* anywhere on a value row */
        size_t o = row * rb;
        if (o >= h->size) return false;
        *out = o;
        return true;
    }
    return false;
}

/* ---------- actions ---------- */

static bool locked(const EditCtx *ctx)
{
    if (!ctx->read_only) return false;
    ui_message("Editing is locked",
               "This game's save is encrypted, so changing bytes would break it.\n\n"
               "You can still view it, and back it up or restore it from the save's page.");
    return true;
}

/* Asks first (if Settings says so) and makes the backup. */
static bool before_write(EditCtx *ctx, const char *what)
{
    bool want_backup = g_set.backup_before_write || ctx->always_backup;
    bool need_backup = want_backup && !ctx->backed_up;
    if (g_set.confirm_writes &&
        !ui_confirm("Save changes?", "Save", "%s\n\n%s", what,
                    need_backup ? "The whole save is backed up first."
                    : want_backup ? "A backup was already made this session."
                                  : "Backups before saving are turned off in Settings."))
        return false;

    if (need_backup) {
        ui_busy("Backing up the save...");
        if (backup_make(ctx->save, ctx->dev_root, ctx->backup_path, sizeof(ctx->backup_path), "Before saving changes") != 0) {
            ui_message("Backup failed", "Nothing was written.\n\n%s", fs_error());
            return false;
        }
        ctx->backed_up = true;
    }
    return true;
}

/* A line in the edit history: "Edited <file>", with the backup from before. */
static void log_edit(const EditCtx *ctx, const char *path)
{
    size_t rl = strlen(ctx->dev_root);
    const char *rel = !strncmp(path, ctx->dev_root, rl) ? path + rl : path;
    while (*rel == '/') rel++;
    char what[HIST_WHAT];
    snprintf(what, sizeof(what), "Edited %s", rel[0] ? rel : path);
    if (history_add(ctx->save, what, ctx->backed_up ? ctx->backup_path : NULL) != 0)
        ui_message("Couldn't add to the edit history", "%s\n\nYour changes are saved.", fs_error());
}

static bool after_write(const EditCtx *ctx, int rc, const char *path)
{
    if (rc != 0) {
        if (ctx->backed_up)
            ui_message("Save failed", "%s\n\nIf the game has problems, restore this backup:\n%s", fs_error(), ctx->backup_path);
        else
            ui_message("Save failed", "%s", fs_error());
        return false;
    }
    log_edit(ctx, path);
    if (ctx->backed_up) ui_message("Saved", "Your changes are saved.\n\nBackup: %s", ctx->backup_path);
    else ui_message("Saved", "Your changes are saved.");
    return true;
}

bool edit_write(EditCtx *ctx, const char *path, const u8 *buf, size_t lo, size_t hi, const char *what)
{
    if (!before_write(ctx, what)) return false;
    ui_busy("Saving...");
    return after_write(ctx, fs_write_range(path, buf + lo, (off_t)lo, hi - lo, ctx->dev, saves_commit_chunk(ctx->save)), path);
}

bool edit_write_file(EditCtx *ctx, const char *path, const u8 *buf, size_t n, size_t old_size, const char *what)
{
    if (n == 0 || !before_write(ctx, what)) return false;
    ui_busy("Saving...");
    size_t chunk = saves_commit_chunk(ctx->save);
    int rc;
    if (n > old_size) {
        rc = fs_set_size(path, n, ctx->dev);
        if (rc == 0) rc = fs_write_range(path, buf, 0, n, ctx->dev, chunk);
    } else {
        rc = fs_write_range(path, buf, 0, n, ctx->dev, chunk);
        if (rc == 0 && n < old_size) rc = fs_set_size(path, n, ctx->dev);
    }
    return after_write(ctx, rc, path);
}

static void save_changes(EditCtx *ctx, Hex *h, const char *path)
{
    char what[PATH_LEN + 64];
    snprintf(what, sizeof(what), "Write %zu changed byte(s) to %s?", h->dirty_hi - h->dirty_lo, path);
    if (edit_write(ctx, path, h->buf, h->dirty_lo, h->dirty_hi, what)) h->dirty_lo = h->dirty_hi = 0;
}

static void edit_byte(const EditCtx *ctx, Hex *h)
{
    if (locked(ctx)) return;
    char in[8], init[8];
    snprintf(init, sizeof(init), "%02X", h->buf[h->cursor]);
    if (!ui_keyboard("New byte value in hex (00 to FF)", init, in, sizeof(in))) return;
    u8 v;
    if (!parse_byte(in, &v)) { ui_message("Not a byte", "\"%s\" isn't a hex value from 00 to FF.", in); return; }
    if (h->buf[h->cursor] != v) { h->buf[h->cursor] = v; mark_dirty(h, h->cursor, 1); }
}

static void edit_value(const EditCtx *ctx, Hex *h)
{
    if (locked(ctx)) return;
    size_t at = h->value_view ? h->cursor - h->cursor % 4 : h->cursor;
    if (at + 4 > h->size) { ui_message("Can't edit here", "There aren't 4 bytes left at this offset."); return; }
    char in[24], init[24];
    snprintf(init, sizeof(init), "%lu", (unsigned long)rd32(h->buf + at));
    if (!ui_keyboard("New 32-bit value (decimal, can be negative)", init, in, sizeof(in))) return;
    u32 v;
    if (!parse_u32_value(in, &v)) {
        ui_message("Not a number", "\"%s\" isn't a whole number from -2147483648 to 4294967295.", in);
        return;
    }
    if (rd32(h->buf + at) != v) { wr32(h->buf + at, v); mark_dirty(h, at, 4); }
}

static void go_to(Hex *h)
{
    char in[24];
    if (!ui_keyboard("Go to offset (hex)", "", in, sizeof(in))) return;
    size_t o;
    if (parse_offset(in, h->size, &o)) h->cursor = o;
    else ui_message("Not an offset", "Enter a hex offset from 0 to %zX.", h->size - 1);
}

/* Luigi's Mansion 3 (.save files): CRC-32 at 0 over 0x8 to the end, and at 4 the length after
 * that header. Found by checking every file of a full save; no public document describes it. */
static void fix_crc_lm3(Hex *h)
{
    if (h->size < 8 || rd32(h->buf + 4) != h->size - 8) {
        ui_message("Not this layout", "This file doesn't have Luigi's Mansion 3's checksum header (its length at offset 4 "
                   "doesn't match), so there's nothing to fix.");
        return;
    }
    u32 old = rd32(h->buf), now = crc32_calc(h->buf + 8, h->size - 8);
    if (old == now) {
        ui_message("CRC32 is correct", "The checksum at offset 0 already matches (%08lX).", (unsigned long)now);
        return;
    }
    if (ui_confirm("Fix CRC32?", "Fix it", "Stored at offset 0: %08lX\nCalculated over 0x8 to the end: %08lX",
                   (unsigned long)old, (unsigned long)now)) {
        wr32(h->buf, now);
        mark_dirty(h, 0, 4);
    }
}

/* Luigi's Mansion 2 HD profiles: two sections, each with its own checksum. */
static void fix_crc_lm2(Hex *h)
{
    if (h->size != 0xF44) { ui_message("Not a profile", "Only profile1.txt to profile3.txt (3908 bytes) have this layout."); return; }
    u8 *copy = malloc(h->size);
    if (!copy) { ui_message("Out of memory", "Couldn't check the checksums."); return; }
    memcpy(copy, h->buf, h->size);
    lm2_fix(copy, h->size);
    if (!memcmp(copy, h->buf, 4) && !memcmp(copy + 0x1A, h->buf + 0x1A, 4)) {
        ui_message("Checksums are correct", "Both checksums already match.");
    } else if (ui_confirm("Fix both checksums?", "Fix them", "The title screen part (offset 0) and the game part "
                          "(offset 1A) each get a new CRC.")) {
        memcpy(h->buf, copy, 4);
        memcpy(h->buf + 0x1A, copy + 0x1A, 4);
        mark_dirty(h, 0, 0x1E);
    }
    free(copy);
}

static void fix_crc(const EditCtx *ctx, Hex *h)
{
    if (locked(ctx)) return;
    if (ctx->kind == GAME_LM3) { fix_crc_lm3(h); return; }
    if (ctx->kind == GAME_LM2HD) { fix_crc_lm2(h); return; }
    if (h->size < 8) { ui_message("File too small", "This file is too small to have a CRC32 header."); return; }
    u32 old = rd32(h->buf), now = crc32_calc(h->buf + 4, h->size - 4);
    if (old == now) {
        ui_message("CRC32 is correct", "The checksum at offset 0 already matches (%08lX).", (unsigned long)now);
        return;
    }
    if (ui_confirm("Fix CRC32?", "Fix it",
                   "Stored at offset 0: %08lX\nCalculated over 0x4 to the end: %08lX\n\n"
                   "Only use this on saves known to have this layout, like Super Mario Odyssey.",
                   (unsigned long)old, (unsigned long)now)) {
        wr32(h->buf, now);
        mark_dirty(h, 0, 4);
    }
}

/* ---------- main loop ---------- */

void hexedit_run(EditCtx *ctx, const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        ui_message("Can't open file", "%s (errno %d)", path, errno);
        return;
    }
    if (st.st_size < 0 || (u64)st.st_size > HEX_MAX_FILE) {
        ui_message("File too big", "The editor opens files up to %u MB.", HEX_MAX_FILE / (1024 * 1024));
        return;
    }

    Hex h = { 0 };
    h.size = (size_t)st.st_size;
    h.value_view = g_set.value_view;
    h.buf = malloc(h.size ? h.size : 1);
    if (!h.buf) {
        ui_message("Not enough memory", "Start the Homebrew Menu by holding R while starting a game, then try again.");
        return;
    }
    FILE *f = fopen(path, "rb");
    if (!f || fread(h.buf, 1, h.size, f) != h.size) {
        if (f) fclose(f);
        free(h.buf);
        ui_message("Can't read file", "%s", path);
        return;
    }
    fclose(f);

    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;

    static const Hint rw_hints[] = {
        { BTN_A, "Byte" }, { BTN_X, "Value" }, { BTN_Y, "Go to" }, { BTN_ZL, "View" },
        { BTN_MINUS, "Fix CRC" }, { BTN_PLUS, "Save" }, { BTN_B, "Back" },
    };
    static const Hint ro_hints[] = { { BTN_Y, "Go to" }, { BTN_ZL, "View" }, { BTN_B, "Back" } };
    const Hint *hints = ctx->read_only ? ro_hints : rw_hints;
    int nh = ctx->read_only ? 3 : 7;

    enum { ACT_NONE, ACT_BYTE, ACT_VALUE, ACT_GOTO, ACT_CRC, ACT_SAVE, ACT_BACK };
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, nh, &in);
        int act = ACT_NONE;

        if (in.down & BTN_B) act = ACT_BACK;
        else if (h.size > 0) {
            size_t c = h.cursor, rb = row_bytes(&h);
            size_t page = (size_t)ROWS * rb;
            if (in.down & BTN_RIGHT) { if (c + 1 < h.size) h.cursor = c + 1; }
            if (in.down & BTN_LEFT)  { if (c > 0) h.cursor = c - 1; }
            if (in.down & BTN_DOWN)  { if (c + rb < h.size) h.cursor = c + rb; }
            if (in.down & BTN_UP)    { if (c >= rb) h.cursor = c - rb; }
            if (in.down & BTN_R)     h.cursor = (h.size - c > page) ? c + page : h.size - 1;
            if (in.down & BTN_L)     h.cursor = c > page ? c - page : 0;
            if (in.down & BTN_ZL)    h.value_view = !h.value_view;
            if (in.down & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | BTN_L | BTN_R | BTN_ZL)) keep_cursor_visible(&h);

            if (in.down & BTN_A) act = ACT_BYTE;
            else if (in.down & BTN_X) act = ACT_VALUE;
            else if (in.down & BTN_Y) act = ACT_GOTO;
            else if (in.down & BTN_MINUS) act = ACT_CRC;
            else if (in.down & BTN_PLUS) act = ACT_SAVE;

            /* Touch: drag scrolls, tap selects, a tap on the selected byte edits it. */
            if (in.touching && in.drag_dy && in.start_y >= GRID_Y - 40 && in.start_y < BOTTOM_Y) {
                h.drag -= (float)in.drag_dy;
                while (h.drag >= CELL_H) { h.top_row++; h.drag -= CELL_H; }
                while (h.drag <= -CELL_H) { if (h.top_row) h.top_row--; h.drag += CELL_H; }
            }
            if (!in.touching) h.drag = 0;
            size_t hit;
            if (in.tap && hit_byte(&h, in.tap_x, in.tap_y, &hit)) {
                if (h.value_view && hit - hit % 4 == h.cursor - h.cursor % 4) act = ACT_VALUE;
                else if (!h.value_view && hit == h.cursor) act = ACT_BYTE;
                else h.cursor = hit;
            }
            clamp_top(&h);
        }

        /* Draw first, so dialogs opened below show this screen dimmed behind them. */
        draw(&h, ctx, name);
        ui_hints_draw(hints, nh);
        ui_end();

        switch (act) {
            case ACT_BYTE:  edit_byte(ctx, &h); break;
            case ACT_VALUE: edit_value(ctx, &h); break;
            case ACT_GOTO:  go_to(&h); keep_cursor_visible(&h); clamp_top(&h); break;
            case ACT_CRC:   fix_crc(ctx, &h); break;
            case ACT_SAVE:
                if (locked(ctx)) break;
                if (is_dirty(&h)) save_changes(ctx, &h, path);
                else ui_message("Nothing to save", "You haven't changed anything yet.");
                break;
            case ACT_BACK:
                if (!is_dirty(&h) || ui_confirm("Discard changes?", "Discard", "Your unsaved changes will be lost.")) {
                    free(h.buf);
                    return;
                }
                break;
        }
    }
    free(h.buf);
}
