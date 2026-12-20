#include "sound.h"
#include "ui.h"
#include "pictures.h"
#include "art.h"
#include "skin.h"
#include "lang.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool g_quit = false;

static SDL_Texture *s_frame, *s_backdrop;
static bool s_last_modal;
static u32 s_prev_held;
static int s_repeat;
static bool s_was_touch, s_moved;
static int s_last_y, s_last_x, s_touch_frames;

#define DIRS (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT)
#define TAP_SLOP 22

bool ui_init(SDL_Renderer *ren, SDL_Texture *frame, SDL_Texture *backdrop)
{
    (void)ren;
    s_frame = frame;
    s_backdrop = backdrop;
    return frame && backdrop;
}

bool ui_in_rect(int x, int y, SDL_Rect r)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static bool s_back_sound = true;
void ui_back_sound(bool on) { s_back_sound = on; }

static bool read_input(Input *in)
{
    memset(in, 0, sizeof(*in));
    RawInput raw;
    if (g_quit || !plat_read_input(&raw)) {
        g_quit = true;
        return false;
    }
    in->held = raw.held;
    in->down = raw.held & ~s_prev_held;
    in->fresh = in->down;
    s_prev_held = raw.held;
    if (raw.held & DIRS) {
        if (in->down & DIRS) s_repeat = 18;
        else if (--s_repeat <= 0) { in->down |= raw.held & DIRS; s_repeat = 4; }
    }

    static int start_x, start_y;
    if (raw.touch) {
        if (!s_was_touch) {
            start_x = raw.tx;
            start_y = raw.ty;
            s_last_y = raw.ty;
            s_last_x = raw.tx;
            s_moved = false;
            s_touch_frames = 0;
        }
        in->touching = true;
        in->start_x = start_x;
        in->start_y = start_y;
        s_touch_frames++;
        if (!s_moved && (abs(raw.tx - start_x) > TAP_SLOP || abs(raw.ty - start_y) > TAP_SLOP)) {
            s_moved = true;
            in->drag_dy = raw.ty - start_y;
            in->drag_dx = raw.tx - start_x;
        } else if (s_moved) {
            in->drag_dy = raw.ty - s_last_y;
            in->drag_dx = raw.tx - s_last_x;
        }
        s_last_y = raw.ty;
        s_last_x = raw.tx;
    } else if (s_was_touch && !s_moved && s_touch_frames < 60) {
        in->tap = true;
        in->tap_x = in->start_x = start_x;
        in->tap_y = in->start_y = start_y;
    }
    s_was_touch = raw.touch;
    if (in->down & BTN_B && s_back_sound) sound_play(SND_BACK);
    return true;
}

bool ui_begin(Input *in)
{
    if (!read_input(in)) return false;
    SDL_SetRenderTarget(g_ren, s_frame);
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, T.bg);
    if (skin_active()) skin_backdrop();
    s_last_modal = false;
    return true;
}

bool ui_begin_modal(Input *in)
{
    if (!s_last_modal) {
        /* Keep the screen under the dialog, so it can be drawn dimmed. */
        SDL_SetRenderTarget(g_ren, s_backdrop);
        SDL_RenderCopy(g_ren, s_frame, NULL, NULL);
    }
    if (!read_input(in)) return false;
    SDL_SetRenderTarget(g_ren, s_frame);
    SDL_RenderCopy(g_ren, s_backdrop, NULL, NULL);
    gfx_rect(0, 0, SCREEN_W, SCREEN_H, T.overlay);
    s_last_modal = true;
    return true;
}

void ui_end(void)
{
    plat_frame_done(s_frame);
    SDL_SetRenderTarget(g_ren, NULL);
    SDL_RenderCopy(g_ren, s_frame, NULL, NULL);
    SDL_RenderPresent(g_ren);
    gfx_frame_tick();
    art_new_frame();
}

void ui_topbar(const char *title, const char *subtitle)
{
    title = tr(title);
    subtitle = tr(subtitle);
    if (skin_active()) { skin_topbar(title, subtitle); return; }
    int th = gfx_font_height(FONT_TITLE);
    int x = 72;
    gfx_text_fit(FONT_TITLE, title, x, (TOPBAR_H - th) / 2, subtitle ? 700 : 1100, T.text, ALIGN_LEFT);
    if (subtitle) gfx_text_fit(FONT_NORMAL, subtitle, SCREEN_W - 72, (TOPBAR_H - gfx_font_height(FONT_NORMAL)) / 2,
                               420, T.text_dim, ALIGN_RIGHT);
    gfx_hline(30, TOPBAR_H, SCREEN_W - 60, T.text);
    gfx_hline(30, BOTTOM_Y, SCREEN_W - 60, T.text);
}

/* ---------- button hints ---------- */

#define HINT_BADGE 30

static int hint_layout(const Hint *h, int n, SDL_Rect *rects)
{
    int x = SCREEN_W - 60;
    for (int i = n - 1; i >= 0; i--) {
        int bw = HINT_BADGE;
        int lw = gfx_text_width(FONT_NORMAL, tr(h[i].label));
        int w = bw + 10 + lw;
        if (w < 90) w = 90; /* big enough to tap */
        x -= w;
        rects[i] = (SDL_Rect){ x - 8, BOTTOM_Y + 4, w + 16, SCREEN_H - BOTTOM_Y - 8 };
        x -= 34;
    }
    return x;
}

void ui_hints_input(const Hint *h, int n, Input *in)
{
    if (!in->tap || n <= 0 || n > 10) return;
    SDL_Rect r[10];
    hint_layout(h, n, r);
    for (int i = 0; i < n; i++)
        if (ui_in_rect(in->tap_x, in->tap_y, r[i])) {
            in->down |= h[i].btn;
            in->tap = false; /* used up */
        }
}

void ui_hints_draw(const Hint *h, int n)
{
    if (n <= 0 || n > 10) return;
    SDL_Rect r[10];
    hint_layout(h, n, r);
    if (skin_active()) skin_hints_bar(r[0].x);
    int cy = BOTTOM_Y + (SCREEN_H - BOTTOM_Y) / 2;
    int fh = gfx_font_height(FONT_NORMAL);
    for (int i = 0; i < n; i++) {
        int x = r[i].x + 8;
        int bw = gfx_button_badge(h[i].btn, x, cy, HINT_BADGE);
        gfx_text(FONT_NORMAL, tr(h[i].label), x + bw + 10, cy - fh / 2, T.text, ALIGN_LEFT);
    }
}

/* ---------- list ---------- */

static float max_scroll(int count, SDL_Rect area)
{
    float m = (float)(count * ROW_H - area.h);
    return m > 0 ? m : 0;
}

int ui_list_update(UiList *l, int count, SDL_Rect area, Input *in, bool focused)
{
    if (count <= 0) { l->sel = 0; l->scroll = 0; return -1; }
    if (l->sel >= count) l->sel = count - 1;
    if (l->sel < 0) l->sel = 0;

    int activated = -1;
    int page = area.h / ROW_H;
    if (page < 1) page = 1;
    bool moved = false;

    if (focused) {
        int before = l->sel;
        bool edge = false;
        if (in->down & BTN_DOWN) { if (l->sel < count - 1) { l->sel++; moved = true; } else edge = true; }
        if (in->down & BTN_UP)   { if (l->sel > 0) { l->sel--; moved = true; } else edge = true; }
        if (in->down & BTN_R)    { l->sel += page; if (l->sel >= count) l->sel = count - 1; moved = true; }
        if (in->down & BTN_L)    { l->sel -= page; if (l->sel < 0) l->sel = 0; moved = true; }
        if (in->down & BTN_A) activated = l->sel;
        if (activated >= 0) sound_play(SND_SELECT);
        else if (l->sel != before) sound_play(SND_MOVE);
        else if (edge && (in->fresh & DIRS)) sound_play(SND_EDGE);   /* once, not while held */
    }

    /* Touch: drag scrolls, tap picks a row. */
    if (in->touching && in->drag_dy && ui_in_rect(in->start_x, in->start_y, area))
        l->scroll -= (float)in->drag_dy;
    if (in->tap && ui_in_rect(in->tap_x, in->tap_y, area)) {
        int row = (int)((in->tap_y - area.y + l->scroll) / ROW_H);
        if (row >= 0 && row < count) {
            l->sel = row;
            activated = row;
            in->tap = false;
            sound_play(SND_SELECT);
        }
    }

    if (moved) {
        float top = (float)(l->sel * ROW_H), bottom = top + ROW_H;
        if (top < l->scroll) l->scroll = top;
        if (bottom > l->scroll + area.h) l->scroll = bottom - area.h;
    }
    float m = max_scroll(count, area);
    if (l->scroll > m) l->scroll = m;
    if (l->scroll < 0) l->scroll = 0;
    return activated;
}

static Color tone_color(int tone)
{
    switch (tone) {
        case TONE_ACCENT: return T.accent;
        case TONE_DANGER: return T.danger;
        case TONE_OK:     return T.ok;
        default:          return T.text_dim;
    }
}

/* A game icon, or a tile with the first letter of the name when there is none. */
static void draw_icon_r(const UiItem *it, int x, int y, int size, int radius)
{
    if (it->icon >= ART_ID_BASE) {
        int iw = 0, ih = 0;
        const u8 *px = NULL;
        if (gfx_image_cached(it->icon, x, y, size, size)) return;
        if ((px = art_rgba(it->icon, &iw, &ih)) && gfx_image_rgba(it->icon, px, iw, ih, x, y, size, size)) return;
    } else {
        size_t isz = 0;
        const u8 *img = it->icon >= PIC_ID_BASE ? pics_bytes(it->icon, &isz) : it->icon >= 0 ? saves_icon(it->icon, &isz) : NULL;
        if (img && gfx_image(it->icon, img, isz, x, y, size, size)) return;
    }
    char letter[5] = { 0 };
    const char *label = it->label ? it->label : "";
    size_t n = label[0] ? 1 : 0;
    while (n && n < 4 && label[n] && ((unsigned char)label[n] & 0xC0) == 0x80) n++;
    memcpy(letter, label, n);
    int font = size >= 100 ? FONT_TITLE : FONT_LARGE;
    gfx_rrect(x, y, size, size, radius, T.line);
    gfx_text(font, letter, x + size / 2, y + size / 2 - gfx_font_height(font) / 2, T.text, ALIGN_CENTER);
}

void ui_draw_icon(const UiItem *it, int x, int y, int size) { draw_icon_r(it, x, y, size, size / 7); }

void ui_list_draw(const UiList *l, const UiItem *items, int count, SDL_Rect area, bool focused)
{
    if (count <= 0) {
        gfx_text(FONT_NORMAL, "Nothing here yet.", area.x + area.w / 2, area.y + 40, T.text_dim, ALIGN_CENTER);
        return;
    }
    SDL_RenderSetClipRect(g_ren, &area);
    int first = l->scroll > 0 ? (int)(l->scroll / ROW_H) : 0;
    int fh = gfx_font_height(FONT_NORMAL);
    for (int i = first; i < count; i++) {
        int y = area.y + i * ROW_H - (int)l->scroll;
        if (y >= area.y + area.h) break;
        const UiItem *it = &items[i];

        bool heart = skin_sel() == SKIN_SEL_HEART;
        if (i == l->sel) {
            if (focused && skin_active()) skin_select(area.x, y + 2, area.w, ROW_H - 4, skin_radius(10));
            else if (focused) gfx_rrect_outline(area.x, y + 2, area.w, ROW_H - 4, 10, 4, T.accent, T.sel_fill);
            else gfx_rrect(area.x, y + 2, area.w, ROW_H - 4, 10, T.sel_fill);
            if (heart && focused) skin_cursor(area.x + 8, y + ROW_H / 2);
        } else if (i < count - 1 && i + 1 != l->sel && !heart) {
            gfx_hline(area.x + 16, y + ROW_H - 1, area.w - 32, T.line);
        }

        int tx = area.x + 22 + (heart ? 34 : 0);
        Color lc = heart && i == l->sel && focused ? T.accent : T.text;
        if (it->icon >= 0 || it->icon == UI_ICON_LETTER) {
            ui_draw_icon(it, tx, y + 10, 56);
            tx += 72;
        }
        const char *value = tr(it->value);
        int vw = value ? gfx_text_width(FONT_NORMAL, value) : 0;
        if (vw > area.w / 2) vw = area.w / 2;
        int max_label = area.x + area.w - 22 - (vw ? vw + 24 : 0) - tx;
        gfx_text_fit(FONT_NORMAL, tr(it->label), tx, y + (ROW_H - fh) / 2, max_label, lc, ALIGN_LEFT);
        if (value)
            gfx_text_fit(FONT_NORMAL, value, area.x + area.w - 22, y + (ROW_H - fh) / 2, area.w / 2,
                         tone_color(it->tone), ALIGN_RIGHT);
    }
    SDL_RenderSetClipRect(g_ren, NULL);

    float m = max_scroll(count, area);
    if (m > 0) { /* scroll bar */
        int bar_h = area.h * area.h / (count * ROW_H);
        if (bar_h < 30) bar_h = 30;
        int bar_y = area.y + (int)((area.h - bar_h) * (l->scroll / m));
        gfx_rrect(area.x + area.w + 10, bar_y, 8, bar_h, 3, T.text_dim);
    }
}

/* ---------- full-screen menu ---------- */

int ui_menu(const char *title, const char *subtitle, const UiItem *items, int count, int start,
            PanelFn panel, void *ctx)
{
    static const Hint hints[] = { { BTN_A, "OK" }, { BTN_B, "Back" } };
    UiList l = { start, 0 };
    SDL_Rect area = panel ? (SDL_Rect){ CONTENT_X, TOPBAR_H + 20, CONTENT_W, BOTTOM_Y - TOPBAR_H - 40 }
                          : (SDL_Rect){ 90, TOPBAR_H + 20, SCREEN_W - 180, BOTTOM_Y - TOPBAR_H - 40 };
    if (start > 0 && start < count) { /* scroll the starting row into view */
        float bottom = (float)((start + 1) * ROW_H);
        if (bottom > area.h) l.scroll = bottom - area.h;
    }
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, 2, &in);
        int result = ui_list_update(&l, count, area, &in, true);
        if (in.down & BTN_B) result = UI_BACK;
        if (in.down & BTN_PLUS) { result = UI_EXIT; g_quit = true; }

        ui_topbar(title, subtitle);
        if (panel) panel(ctx, (SDL_Rect){ 30, TOPBAR_H, SIDEBAR_W - 30, BOTTOM_Y - TOPBAR_H });
        ui_list_draw(&l, items, count, area, true);
        ui_hints_draw(hints, 2);
        ui_end();
        if (result != -1 || in.down & BTN_B) return result;
    }
    return UI_EXIT;
}

/* ---------- grid of icon tiles ---------- */

typedef struct { int cols, tw, th, gap, icon; bool round, strip; } GridDims;

#define GRID_STRIP_H 56   /* the name strip under SLOTS and CHARMS grids */

static GridDims grid_dims(int shape)
{
    switch (shape) {
    case UI_SHAPE_CARDS:  return (GridDims){ 8, 140, 186, 10, 104, false, false };
    case UI_SHAPE_SLOTS:  return (GridDims){ 8, 128, 128, 10, 100, false, true };
    case UI_SHAPE_CHARMS: return (GridDims){ 9, 112, 112, 14, 92, true, true };
    default:              return (GridDims){ 6, 190, 240, 12, 150, false, false };
    }
}

static int s_top_extra;
void ui_set_top_extra(int px) { s_top_extra = px > 0 && px < 200 ? px : 0; }
int  ui_top_extra(void) { return s_top_extra; }
int  ui_grid_cols(int shape) { return grid_dims(shape).cols; }

SDL_Rect ui_grid_area(int shape)
{
    GridDims d = grid_dims(shape);
    int w = d.cols * (d.tw + d.gap) - d.gap;
    int h = BOTTOM_Y - TOPBAR_H - 26 - s_top_extra - (d.strip ? GRID_STRIP_H + 8 : 0);
    return (SDL_Rect){ (SCREEN_W - w) / 2, TOPBAR_H + 16 + s_top_extra, w, h };
}

int ui_grid_update(UiGrid *g, int count, SDL_Rect area, Input *in)
{
    GridDims d = grid_dims(g->shape);
    const int px = d.tw + d.gap, py = d.th + d.gap;
    int rows = count > 0 ? (count + d.cols - 1) / d.cols : 0;
    float max_s = (float)(rows * py - d.gap - area.h);
    if (max_s < 0) max_s = 0;
    if (g->sel >= count) { g->sel = count > 0 ? count - 1 : 0; g->reveal = true; }
    if (g->sel < 0) g->sel = 0;
    int result = -1;
    if (count > 0) {
        int row = g->sel / d.cols, col = g->sel % d.cols, before = g->sel;
        if (in->down & BTN_RIGHT && g->sel + 1 < count && col + 1 < d.cols) { g->sel++; g->reveal = true; }
        if (in->down & BTN_LEFT && col > 0) { g->sel--; g->reveal = true; }
        if (in->down & BTN_DOWN && row + 1 < rows) { g->sel += d.cols; if (g->sel >= count) g->sel = count - 1; g->reveal = true; }
        if (in->down & BTN_UP && row > 0) { g->sel -= d.cols; g->reveal = true; }
        if (in->down & BTN_R) { g->sel += 2 * d.cols; if (g->sel >= count) g->sel = count - 1; g->reveal = true; }
        if (in->down & BTN_L) { g->sel -= 2 * d.cols; if (g->sel < 0) g->sel = 0; g->reveal = true; }
        if (in->down & BTN_A) result = g->sel;
        if (result >= 0) sound_play(SND_SELECT);
        else if (g->sel != before) sound_play(SND_MOVE);
        else if (in->fresh & DIRS) sound_play(SND_EDGE);
        if (in->touching && in->drag_dy && ui_in_rect(in->start_x, in->start_y, area)) g->scroll -= (float)in->drag_dy;
        if (in->tap && ui_in_rect(in->tap_x, in->tap_y, area)) {
            int c = (in->tap_x - area.x) / px, r = (int)((in->tap_y - area.y + g->scroll) / py);
            int tx = (in->tap_x - area.x) % px, ty = (int)(in->tap_y - area.y + g->scroll) % py;
            int i = r * d.cols + c;
            if (c >= 0 && c < d.cols && r >= 0 && tx < d.tw && ty < d.th && i < count) {
                g->sel = i;
                result = i;
                in->tap = false;
                sound_play(SND_SELECT);
            }
        }
    }
    if (g->reveal && count > 0) {
        float top = (float)((g->sel / d.cols) * py), bottom = top + d.th;
        if (top < g->scroll) g->scroll = top;
        if (bottom > g->scroll + area.h) g->scroll = bottom - area.h;
    }
    g->reveal = false;
    if (g->scroll > max_s) g->scroll = max_s;
    if (g->scroll < 0) g->scroll = 0;
    return result;
}

void ui_grid_draw(const UiGrid *g, const UiItem *items, int count, SDL_Rect area, const char *empty)
{
    GridDims d = grid_dims(g->shape);
    const int px = d.tw + d.gap, py = d.th + d.gap;
    if (count <= 0) {
        gfx_text(FONT_NORMAL, empty ? empty : "Nothing here yet.", area.x + area.w / 2, area.y + 60, T.text_dim, ALIGN_CENTER);
        return;
    }
    int rows = (count + d.cols - 1) / d.cols;
    float max_s = (float)(rows * py - d.gap - area.h);
    int lfont = g->shape == UI_SHAPE_GAMES ? FONT_NORMAL : FONT_SMALL;
    int lh = gfx_font_height(lfont), sh = gfx_font_height(FONT_SMALL);
    SDL_RenderSetClipRect(g_ren, &area);
    for (int i = (int)(g->scroll / py) * d.cols; i < count; i++) {
        int x = area.x + (i % d.cols) * px, y = area.y + (i / d.cols) * py - (int)g->scroll;
        if (y >= area.y + area.h) break;
        const UiItem *it = &items[i];
        int r = d.round ? d.tw / 2 : skin_radius(12);
        if (skin_active()) {
            skin_tile(x, y, d.tw, d.th, r, d.round);
            if (i == g->sel) {
                if (d.round && skin_sel() != SKIN_SEL_SLANT) gfx_rrect_outline(x, y, d.tw, d.th, r, 4, T.accent, T.sel_fill);
                else skin_select(x, y, d.tw, d.th, r);
            }
        } else if (i == g->sel) gfx_rrect_outline(x, y, d.tw, d.th, r, 4, T.accent, T.sel_fill);
        else gfx_rrect(x, y, d.tw, d.th, r, T.panel);
        if (d.strip) {
            draw_icon_r(it, x + (d.tw - d.icon) / 2, y + (d.th - d.icon) / 2, d.icon, d.round ? d.icon / 2 : d.icon / 7);
            /* the amount in the corner, like the game's own inventory */
            if (it->value && it->value[0]) {
                int vw = gfx_text_width(FONT_SMALL, it->value) + 12;
                if (vw > d.tw - 8) vw = d.tw - 8;
                int bx = x + d.tw - vw - 4, by = y + d.th - sh - 8;
                if (d.round) { bx = x + (d.tw - vw) / 2; by = y + d.th - sh - 2; }
                gfx_rrect(bx, by, vw, sh + 4, 6, T.bg);
                gfx_text_fit(FONT_SMALL, it->value, bx + vw / 2, by + 2, vw - 6, tone_color(it->tone), ALIGN_CENTER);
            }
            continue;
        }
        ui_draw_icon(it, x + (d.tw - d.icon) / 2, y + 12, d.icon);
        gfx_text_fit(lfont, it->label ? it->label : "", x + d.tw / 2, y + d.icon + 20, d.tw - 14,
                     i == g->sel ? T.accent : T.text, ALIGN_CENTER);
        if (it->value)
            gfx_text_fit(FONT_SMALL, it->value, x + d.tw / 2, y + d.icon + 24 + lh, d.tw - 14, tone_color(it->tone), ALIGN_CENTER);
    }
    SDL_RenderSetClipRect(g_ren, NULL);
    if (max_s > 0) {
        int bar_h = area.h * area.h / (rows * py);
        if (bar_h < 30) bar_h = 30;
        int bar_y = area.y + (int)((area.h - bar_h) * (g->scroll / max_s));
        gfx_rrect(area.x + area.w + 10, bar_y, 8, bar_h, 3, T.text_dim);
    }
    if (d.strip && g->sel >= 0 && g->sel < count) {
        /* the selected item's name and amount, under the grid */
        const UiItem *it = &items[g->sel];
        int y = area.y + area.h + 8, fh = gfx_font_height(FONT_NORMAL);
        if (skin_active()) skin_panel(area.x, y, area.w, GRID_STRIP_H);
        else gfx_rrect(area.x, y, area.w, GRID_STRIP_H, 12, T.panel);
        int vw = it->value ? gfx_text_width(FONT_NORMAL, it->value) : 0;
        if (vw > area.w / 3) vw = area.w / 3;
        gfx_text_fit(FONT_NORMAL, it->label ? it->label : "", area.x + 24, y + (GRID_STRIP_H - fh) / 2,
                     area.w - 72 - vw, T.accent, ALIGN_LEFT);
        if (it->value)
            gfx_text_fit(FONT_NORMAL, it->value, area.x + area.w - 24, y + (GRID_STRIP_H - fh) / 2, area.w / 3,
                         tone_color(it->tone), ALIGN_RIGHT);
    }
}

int ui_grid(const char *title, const char *subtitle, const UiItem *items, int count, int start,
            const char *x_label, const char *empty)
{
    const Hint hx[] = { { BTN_A, "OK" }, { BTN_X, x_label ? x_label : "" }, { BTN_B, "Back" } };
    const Hint h2[] = { { BTN_A, "OK" }, { BTN_B, "Back" } };
    const Hint *hints = x_label ? hx : h2;
    int nh = x_label ? 3 : 2;
    if (count < 0) count = 0;
    UiGrid g = { start >= 0 && start < count ? start : 0, 0, true, UI_SHAPE_GAMES };
    SDL_Rect area = ui_grid_area(UI_SHAPE_GAMES);
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, nh, &in);
        int result = ui_grid_update(&g, count, area, &in);
        if (x_label && (in.down & BTN_X)) result = UI_GRID_X;
        if (in.down & BTN_B) result = UI_BACK;
        if (in.down & BTN_PLUS) { result = UI_EXIT; g_quit = true; }
        bool done = result != -1 || (in.down & BTN_B);   /* UI_BACK is -1 too */
        ui_topbar(title, subtitle);
        ui_grid_draw(&g, items, count, area, empty);
        ui_hints_draw(hints, nh);
        ui_end();
        if (done) return result;
    }
    return UI_EXIT;
}

/* ---------- dialogs ---------- */

int ui_dialog(const char *title, const char *body, const char *const *buttons, int nb, int def)
{
    if (nb < 1) nb = 1;
    if (nb > 3) nb = 3;
    int sel = (def >= 0 && def < nb) ? def : 0;
    const int w = 780, pad = 40, btn_h = 80;
    title = tr(title);

    while (!g_quit) {
        Input in;
        if (!ui_begin_modal(&in)) break;

        int title_h = title ? gfx_font_height(FONT_LARGE) + 18 : 0;
        int body_h = gfx_text_wrap(FONT_NORMAL, body, 0, 0, w - 2 * pad, T.text, false);
        int h = pad + title_h + body_h + pad + btn_h;
        if (h > SCREEN_H - 60) h = SCREEN_H - 60;
        int x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
        int by = y + h - btn_h, bw = w / nb;

        int chosen = (in.down & BTN_A) ? sel : -2;
        if (in.down & BTN_B) chosen = -1;
        int before = sel;
        if (in.down & BTN_LEFT && sel > 0) sel--;
        if (in.down & BTN_RIGHT && sel < nb - 1) sel++;
        if (sel != before) sound_play(SND_MOVE);
        if (in.tap) {
            for (int i = 0; i < nb; i++)
                if (ui_in_rect(in.tap_x, in.tap_y, (SDL_Rect){ x + i * bw, by, bw, btn_h })) chosen = i;
        }
        if (chosen >= 0) sound_play(SND_SELECT);

        skin_panel(x, y, w, h);
        int ty = y + pad;
        if (title) {
            gfx_text_fit(FONT_LARGE, title, x + pad, ty, w - 2 * pad, T.text, ALIGN_LEFT);
            ty += title_h;
        }
        SDL_RenderSetClipRect(g_ren, &(SDL_Rect){ x, y, w, by - y - 10 });
        gfx_text_wrap(FONT_NORMAL, body, x + pad, ty, w - 2 * pad, T.text, true);
        SDL_RenderSetClipRect(g_ren, NULL);
        gfx_hline(x, by, w, T.line);
        for (int i = 0; i < nb; i++) {
            int bx = x + i * bw;
            if (i > 0) gfx_rect(bx, by + 12, 1, btn_h - 24, T.line);
            if (i == sel && skin_active()) {
                skin_select(bx + 6, by + 6, bw - 12, btn_h - 12, skin_radius(10));
                skin_cursor(bx + 14, by + btn_h / 2);
            } else if (i == sel) gfx_rrect_outline(bx + 6, by + 6, bw - 12, btn_h - 12, 10, 4, T.accent, T.sel_fill);
            gfx_text_fit(FONT_NORMAL, tr(buttons[i]), bx + bw / 2, by + (btn_h - gfx_font_height(FONT_NORMAL)) / 2,
                         bw - 30, T.accent, ALIGN_CENTER);
        }
        ui_end();
        if (chosen != -2) return chosen;
    }
    return -1;
}

void ui_message(const char *title, const char *fmt, ...)
{
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), tr(fmt), ap);   /* a translation keeps the same %-codes (checked by the tests) */
    va_end(ap);
    static const char *const ok[] = { "OK" };
    ui_dialog(title, body, ok, 1, 0);
}

bool ui_confirm(const char *title, const char *yes, const char *fmt, ...)
{
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof(body), tr(fmt), ap);
    va_end(ap);
    const char *const b[] = { "Cancel", yes };
    return ui_dialog(title, body, b, 2, 0) == 1; /* Cancel is the default */
}

void ui_busy(const char *msg)
{
    Input in;
    if (!ui_begin_modal(&in)) return;
    const int w = 620, h = 160;
    int x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    skin_panel(x, y, w, h);
    gfx_circle(x + 70, y + h / 2, 14, T.accent);
    gfx_text_fit(FONT_NORMAL, tr(msg), x + 110, y + (h - gfx_font_height(FONT_NORMAL)) / 2, w - 140, T.text, ALIGN_LEFT);
    ui_end();
}

bool ui_progress(const char *msg, double frac)
{
    Input in;
    if (!ui_begin_modal(&in)) return false;
    static const Hint h[] = { { BTN_B, "Cancel" } };
    ui_hints_input(h, 1, &in);
    const int w = 680, bh = 200;
    int x = (SCREEN_W - w) / 2, y = (SCREEN_H - bh) / 2;
    skin_panel(x, y, w, bh);
    gfx_text_fit(FONT_NORMAL, tr(msg), x + 40, y + 40, w - 80, T.text, ALIGN_LEFT);
    int bx = x + 40, by = y + 120, bw = w - 80;
    gfx_rrect(bx, by, bw, 14, 7, T.line);
    if (frac >= 0) {
        if (frac > 1) frac = 1;
        int fw = (int)(bw * frac);
        if (fw >= 14) gfx_rrect(bx, by, fw, 14, 7, T.accent);
    }
    /* cover the dimmed hints of the screen underneath, so "Cancel" isn't drawn over them */
    gfx_rect(0, BOTTOM_Y + 1, SCREEN_W, SCREEN_H - BOTTOM_Y - 1, T.bg);
    gfx_rect(0, BOTTOM_Y + 1, SCREEN_W, SCREEN_H - BOTTOM_Y - 1, T.overlay);
    ui_hints_draw(h, 1);
    ui_end();
    return !(in.down & BTN_B);
}

bool ui_keyboard(const char *guide, const char *initial, char *out, size_t outsz)
{
    if (!out || outsz < 2) return false;
    out[0] = '\0';
    bool ok = plat_keyboard(guide ? tr(guide) : "", initial ? initial : "", out, outsz);
    out[outsz - 1] = '\0';
    s_prev_held = ~0u; /* ignore buttons still held from the keyboard */
    return ok && out[0];
}
