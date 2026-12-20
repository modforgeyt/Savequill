// The home screen (see home.h). Nothing here comes from the console's own menus: every button
// picture is the app's own, drawn here from smooth shapes (mask.c); the colours are the app's theme.
#include "home.h"
#include "gfx.h"
#include "mask.h"
#include "sound.h"
#include "settings.h"
#include "ui.h"
#include "favs.h"
#include "lang.h"
#include <SDL_image.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const char *const HOME_BUTTON_NAMES[HB_COUNT] = { "Apps", "Downloads", "Album", "Editor", "Share", "Settings", "Tools", "Close" };

#define TILE      256
#define TILE_GAP  22
#define ROW_X     92
#define ROW_Y     150
#define ROW_VIS   (SCREEN_W - 2 * ROW_X)
#define BTN_D     78
#define BTN_STEP  108
#define BTN_CY    522
#define AV        60
#define AV_STEP   74
#define AV_X      40
#define AV_Y      22
#define TILE_ID   0x30000   /* rounded copies of game icons (by icon index) */
#define AVATAR_ID 0x38000   /* round user pictures (by user index) */
#define MASK_ID   0x3C000   /* the smooth shapes below (by MK_ number) */

/* ---------- helpers that the unit tests use too ---------- */

int home_users(const SaveEntry *s, int n, HomeUser *out, int max)
{
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
        if (s[i].device || (s[i].uid[0] == 0 && s[i].uid[1] == 0)) continue;
        bool seen = false;
        for (int j = 0; j < k; j++)
            if (out[j].uid[0] == s[i].uid[0] && out[j].uid[1] == s[i].uid[1]) seen = true;
        if (seen) continue;
        memset(&out[k], 0, sizeof(out[k]));
        out[k].uid[0] = s[i].uid[0];
        out[k].uid[1] = s[i].uid[1];
        snprintf(out[k].name, sizeof(out[k].name), "%s", s[i].user[0] ? s[i].user : "User");
        k++;
    }
    return k;
}

int home_filter(const SaveEntry *s, int n, const u64 *uid, int *out)
{
    int k = 0;
    for (int i = 0; i < n; i++)
        if (!uid || s[i].device || (s[i].uid[0] == uid[0] && s[i].uid[1] == uid[1])) out[k++] = i;
    return k;
}

float home_max_scroll(int n)
{
    int w = n * (TILE + TILE_GAP) - TILE_GAP;
    return w > ROW_VIS ? (float)(w - ROW_VIS) : 0.0f;
}

float home_reveal(float scroll, int i, int n)
{
    if (n <= 0 || i < 0) return 0.0f;
    if (i >= n) i = n - 1;
    float x0 = (float)(i * (TILE + TILE_GAP)), x1 = x0 + TILE;
    if (x0 < scroll) scroll = x0;
    if (x1 > scroll + ROW_VIS) scroll = x1 - ROW_VIS;
    float m = home_max_scroll(n);
    if (scroll > m) scroll = m;
    if (scroll < 0) scroll = 0;
    return scroll;
}

/* ---------- state ---------- */

void home_set_user(Home *h, int u)
{
    if (u < 0 || u > h->nusers) u = h->nusers;
    h->cur_user = u;
    h->nshown = home_filter(h->saves, h->count, u < h->nusers ? h->users[u].uid : NULL, h->shown);
    favs_order(h->saves, h->shown, h->nshown);
    h->game_sel = 0;
    h->scroll = h->target = 0;
}

void home_keep(Home *h, int si)
{
    int zone = h->zone;
    float scroll = h->scroll;
    home_set_user(h, h->cur_user);
    h->zone = zone;
    h->scroll = h->target = scroll;
    for (int k = 0; k < h->nshown; k++)
        if (h->shown[k] == si) { h->game_sel = k; h->target = home_reveal(scroll, k, h->nshown); }
}

bool home_init(Home *h, const SaveEntry *saves, const bool *editor, int count)
{
    memset(h, 0, sizeof(*h));
    h->saves = saves;
    h->editor = editor;
    h->count = count;
    h->shown = calloc((size_t)(count > 0 ? count : 1), sizeof(int));
    if (!h->shown) return false;
    h->nusers = home_users(saves, count, h->users, HOME_MAX_USERS);
    int start = h->nusers ? 0 : h->nusers;
    u64 cur[2];
    if (plat_current_user(cur))
        for (int i = 0; i < h->nusers; i++)
            if (h->users[i].uid[0] == cur[0] && h->users[i].uid[1] == cur[1]) start = i;
    home_set_user(h, start);
    h->zone = h->nshown ? HZ_GAMES : HZ_BUTTONS;
    h->btn_sel = HB_EDITOR;
    return true;
}

void home_free(Home *h)
{
    for (int i = 0; i < h->nusers; i++) free(h->users[i].img);
    free(h->shown);
    memset(h, 0, sizeof(*h));
}

const char *home_user_name(const Home *h)
{
    return h->cur_user < h->nusers ? h->users[h->cur_user].name : tr("Every user");
}

/* ---------- drawing helpers ---------- */

static Color mix(Color a, Color b, float t)
{
    return (Color){ (u8)(a.r + (b.r - a.r) * t), (u8)(a.g + (b.g - a.g) * t), (u8)(a.b + (b.b - a.b) * t), 255 };
}

static void thick_line(float x1, float y1, float x2, float y2, float w, Color c)
{
    float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) return;
    float nx = -dy / len * w / 2, ny = dx / len * w / 2;
    int xs[4] = { (int)lroundf(x1 + nx), (int)lroundf(x2 + nx), (int)lroundf(x2 - nx), (int)lroundf(x1 - nx) };
    int ys[4] = { (int)lroundf(y1 + ny), (int)lroundf(y2 + ny), (int)lroundf(y2 - ny), (int)lroundf(y1 - ny) };
    gfx_poly(xs, ys, 4, c);
    gfx_circle((int)x1, (int)y1, (int)(w / 2), c);
    gfx_circle((int)x2, (int)y2, (int)(w / 2), c);
}

/* Failed pictures, so a bad JPEG isn't decoded again every frame. */
static int s_bad[64], s_nbad;
static bool is_bad(int id) { for (int i = 0; i < s_nbad; i++) if (s_bad[i] == id) return true; return false; }
static void mark_bad(int id) { if (s_nbad < 64) s_bad[s_nbad++] = id; }

/* Draws JPEG/PNG bytes with rounded corners (radius as a share of the size; 0.5 is a circle). */
static bool draw_rounded(int id, const u8 *data, size_t n, int x, int y, int size, float radius)
{
    if (gfx_image_cached(id, x, y, size, size)) return true;
    if (!data || !n || n > 0x80000 || is_bad(id)) return false;
    SDL_RWops *rw = SDL_RWFromConstMem(data, (int)n);
    SDL_Surface *raw = rw ? IMG_Load_RW(rw, 1) : NULL;
    SDL_Surface *s = raw ? SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
    if (raw) SDL_FreeSurface(raw);
    if (!s || s->w < 8 || s->h < 8 || s->w > 1024 || s->h > 1024) {
        if (s) SDL_FreeSurface(s);
        mark_bad(id);
        return false;
    }
    bool ok = false;
    if (SDL_LockSurface(s) == 0) {
        float rr = radius * (float)(s->w < s->h ? s->w : s->h);
        for (int py = 0; py < s->h; py++) {
            u8 *row = (u8 *)s->pixels + (size_t)py * (size_t)s->pitch;
            for (int px = 0; px < s->w; px++) {
                float cx = px + 0.5f, cy = py + 0.5f;
                float qx = cx < rr ? rr - cx : cx > s->w - rr ? cx - (s->w - rr) : 0;
                float qy = cy < rr ? rr - cy : cy > s->h - rr ? cy - (s->h - rr) : 0;
                if (qx <= 0 || qy <= 0) continue;
                float d = sqrtf(qx * qx + qy * qy) - rr;   /* > 0 outside the corner */
                float a = d >= 0.5f ? 0.0f : d <= -0.5f ? 1.0f : 0.5f - d;
                row[px * 4 + 3] = (u8)(row[px * 4 + 3] * a);
            }
        }
        SDL_UnlockSurface(s);
        ok = gfx_image_rgba(id, s->pixels, s->w, s->h, x, y, size, size);
    }
    SDL_FreeSurface(s);
    if (!ok) mark_bad(id);
    return ok;
}

static Color user_color(const HomeUser *u)
{
    static const Color pal[] = { { 236, 110, 60, 255 }, { 70, 140, 230, 255 }, { 120, 190, 80, 255 },
                                 { 200, 90, 200, 255 }, { 240, 180, 40, 255 }, { 60, 180, 170, 255 } };
    u32 hsh = (u32)(u->uid[0] ^ u->uid[0] >> 32 ^ u->uid[1] ^ u->uid[1] >> 32);
    return pal[hsh % (sizeof(pal) / sizeof(*pal))];
}

/* ---------- smooth shapes, made once and drawn tinted ---------- */

enum {
    MK_BTN_FACE, MK_BTN_SHADOW, MK_BTN_EDGE, MK_BTN_RING,
    MK_ICON, MK_BADGE_ICON = MK_ICON + HB_COUNT, MK_BADGE_OUT, MK_BADGE_IN,
    MK_TILE_RING, MK_TILE_SHADOW, MK_AV_FACE, MK_AV_RING, MK_AV_CUR, MK_EVERY_BACK, MK_EVERY_FRONT,
    MK_WIFI, MK_BATT = MK_WIFI + 4, MK_BOLT, MK_SLASH, MK_STAR, MK_COUNT
};

#define BTN_PAD   12                 /* room around a button for its ring and shadow */
#define TILE_RAD  27.0f              /* corner of a game tile (0.105 of 256) */
#define RING_PAD  14                 /* room around a tile for its ring */
#define SHADE_PAD 20                 /* room around a tile for its shadow */
#define AV_PAD    10

/* One button picture, designed on a 78-pixel button and scaled by s around the mask's centre. */
static void build_icon(Mask *m, int b, float s)
{
    float cx = m->w / 2.0f, cy = m->h / 2.0f;
#define X(v) (cx + (v) * s)
#define Y(v) (cy + (v) * s)
    switch (b) {
        case HB_APPS:   /* four rounded squares */
            for (int i = 0; i < 4; i++)
                mask_rbox(m, MK_ADD, X(-20.5f + (i % 2) * 23), Y(-20.5f + (i / 2) * 23), 18 * s, 18 * s, 5 * s);
            break;
        case HB_DOWNLOADS: {   /* an arrow into a tray */
            float head[6] = { X(-12.5f), Y(-6), X(12.5f), Y(-6), X(0), Y(8) };
            mask_capsule(m, MK_ADD, X(0), Y(-21), X(0), Y(-2), 7 * s);
            mask_poly(m, MK_ADD, head, 3);
            mask_capsule(m, MK_ADD, X(-19), Y(7), X(-19), Y(18), 6 * s);
            mask_capsule(m, MK_ADD, X(-19), Y(18), X(19), Y(18), 6 * s);
            mask_capsule(m, MK_ADD, X(19), Y(18), X(19), Y(7), 6 * s);
            break;
        }
        case HB_ALBUM: {   /* a framed picture: sun and two hills */
            float h1[6] = { X(-16), Y(13.5f), X(-4), Y(-4), X(7), Y(13.5f) };
            float h2[6] = { X(1), Y(13.5f), X(9.5f), Y(2), X(18), Y(13.5f) };
            mask_rbox_ring(m, MK_ADD, X(-22), Y(-18), 44 * s, 36 * s, 7 * s, 4.5f * s);
            mask_circle(m, MK_ADD, X(9), Y(-7), 4.5f * s);
            mask_poly(m, MK_ADD, h1, 3);
            mask_poly(m, MK_ADD, h2, 3);
            break;
        }
        case HB_EDITOR:   /* a quill: a leaf with a vein, its nib and a written line */
            mask_lens(m, MK_ADD, X(-11), Y(11), X(19), Y(-19), 8.5f * s);
            mask_capsule(m, MK_CUT, X(-6), Y(6), X(14), Y(-14), 2.4f * s);
            mask_capsule(m, MK_ADD, X(-11), Y(11), X(-19), Y(19), 3.6f * s);
            mask_capsule(m, MK_ADD, X(-21), Y(22), X(-5), Y(22), 3 * s);
            break;
        case HB_SHARE:   /* three dots joined */
            mask_capsule(m, MK_ADD, X(-12), Y(0), X(12), Y(-12), 4 * s);
            mask_capsule(m, MK_ADD, X(-12), Y(0), X(12), Y(12), 4 * s);
            mask_circle(m, MK_ADD, X(-12), Y(0), 7.5f * s);
            mask_circle(m, MK_ADD, X(12), Y(-12), 7.5f * s);
            mask_circle(m, MK_ADD, X(12), Y(12), 7.5f * s);
            break;
        case HB_SETTINGS:   /* a gear with eight teeth */
            mask_circle(m, MK_ADD, X(0), Y(0), 15 * s);
            for (int i = 0; i < 8; i++) {
                float a = (float)i * 3.14159265f / 4, ca = cosf(a), sa = sinf(a);
                float r0 = 11, r1 = 20.5f, w0 = 4.8f, w1 = 3.3f;
                float t[8] = { X(ca * r0 - sa * w0), Y(sa * r0 + ca * w0), X(ca * r1 - sa * w1), Y(sa * r1 + ca * w1),
                               X(ca * r1 + sa * w1), Y(sa * r1 - ca * w1), X(ca * r0 + sa * w0), Y(sa * r0 - ca * w0) };
                mask_poly(m, MK_ADD, t, 4);
            }
            mask_circle(m, MK_CUT, X(0), Y(0), 6 * s);
            break;
        case HB_TOOLS: {   /* a wrench: an open ring on a handle */
            float notch[6] = { X(11), Y(-11), X(13), Y(-29), X(29), Y(-13) };
            mask_circle(m, MK_ADD, X(11), Y(-11), 12 * s);
            mask_capsule(m, MK_ADD, X(4), Y(-4), X(-17), Y(17), 5.5f * s);
            mask_circle(m, MK_CUT, X(11), Y(-11), 5 * s);
            mask_poly(m, MK_CUT, notch, 3);
            break;
        }
        case HB_POWER: {   /* a ring open at the top, with a bar */
            float gap[6] = { X(0), Y(3), X(-14), Y(-22), X(14), Y(-22) };
            mask_ring(m, MK_ADD, X(0), Y(3), 15.5f * s, 5 * s);
            mask_poly(m, MK_CUT, gap, 3);
            mask_capsule(m, MK_ADD, X(0), Y(-19), X(0), Y(0), 5.5f * s);
            break;
        }
    }
#undef X
#undef Y
}

static void build_every(Mask *m, bool front)
{
    float c = m->w / 2.0f;
    if (front) {
        mask_circle(m, MK_ADD, c + 8, c - 6, 8.5f);
        mask_circle(m, MK_ADD, c + 8, c + 21, 14);
    } else {
        mask_circle(m, MK_ADD, c - 9, c - 10, 7.5f);
        mask_circle(m, MK_ADD, c - 9, c + 15, 12.5f);
        mask_circle(m, MK_CUT, c + 8, c - 6, 11);   /* a gap round the front figure */
        mask_circle(m, MK_CUT, c + 8, c + 21, 16.5f);
    }
    mask_circle(m, MK_KEEP, c, c, c - 3);
}

static void build(Mask *m, int k)
{
    float c = m->w / 2.0f;
    if (k >= MK_ICON && k < MK_ICON + HB_COUNT) { build_icon(m, k - MK_ICON, 1.0f); return; }
    if (k >= MK_WIFI && k < MK_WIFI + 4) {   /* a dot and three arcs */
        float x = 24, y = 31;
        int a = k - MK_WIFI;
        if (a == 0) { mask_circle(m, MK_ADD, x, y, 3.8f); return; }
        mask_ring(m, MK_ADD, x, y, 3.0f + 7.5f * (float)a, 4.4f);
        mask_half(m, MK_CUT, x, y, 1, 1);
        mask_half(m, MK_CUT, x, y, -1, 1);
        return;
    }
    switch (k) {
        case MK_BTN_FACE: mask_circle(m, MK_ADD, c, c, c - 0.5f); break;
        case MK_BTN_SHADOW: mask_soft_rbox(m, BTN_PAD, BTN_PAD, BTN_D, BTN_D, BTN_D / 2.0f, 6, 0.30f); break;
        case MK_BTN_EDGE: mask_ring(m, MK_ADD, c, c, c - 1.25f, 1.5f); break;
        case MK_BTN_RING: mask_ring(m, MK_ADD, c, c, BTN_D / 2.0f + 6.5f, 5); break;
        case MK_BADGE_ICON: build_icon(m, HB_EDITOR, 0.62f); break;
        case MK_BADGE_OUT: case MK_BADGE_IN: case MK_AV_FACE: mask_circle(m, MK_ADD, c, c, c - 0.5f); break;
        case MK_TILE_RING:
            mask_rbox_ring(m, MK_ADD, RING_PAD - 10, RING_PAD - 10, TILE + 20, TILE + 20, TILE_RAD + 10, 5);
            break;
        case MK_TILE_SHADOW: mask_soft_rbox(m, SHADE_PAD, SHADE_PAD, TILE, TILE, TILE_RAD, 9, 0.24f); break;
        case MK_AV_RING: mask_ring(m, MK_ADD, c, c, AV / 2.0f + 5.25f, 4.5f); break;
        case MK_AV_CUR: mask_ring(m, MK_ADD, c, c, AV / 2.0f + 4.25f, 2.5f); break;
        case MK_EVERY_BACK: build_every(m, false); break;
        case MK_EVERY_FRONT: build_every(m, true); break;
        case MK_BATT:
            mask_rbox_ring(m, MK_ADD, 1, 1, 46, 24, 6, 2.5f);
            mask_rbox(m, MK_ADD, 47.5f, 8.5f, 4, 9, 1.8f);
            break;
        case MK_BOLT: {
            float a[8] = { 28, 1, 16, 14, 24, 14, 25.5f, 11 }, b[8] = { 24, 14, 25.5f, 11, 33, 11, 21, 25 };
            mask_poly(m, MK_ADD, a, 4);
            mask_poly(m, MK_ADD, b, 4);
            break;
        }
        case MK_SLASH: mask_capsule(m, MK_ADD, 8, 5, 40, 33, 3.5f); break;
        case MK_STAR: {   /* five points: a pentagon in the middle and a triangle for each point (mask_poly is for convex shapes) */
            float x[10], y[10], mid[10];
            for (int i = 0; i < 10; i++) {
                float a = -1.5707963f + (float)i * 3.14159265f / 5, r = i % 2 ? 5.8f : 14.0f;
                x[i] = c + r * cosf(a);
                y[i] = c + 1 + r * sinf(a);
            }
            for (int i = 0; i < 5; i++) {
                int o = 2 * i, l = (o + 9) % 10, rr = o + 1;
                float t[6] = { x[o], y[o], x[rr], y[rr], x[l], y[l] };
                mask_poly(m, MK_ADD, t, 3);
                mid[2 * i] = x[rr];
                mid[2 * i + 1] = y[rr];
            }
            mask_poly(m, MK_ADD, mid, 5);
            break;
        }
    }
}

static void mk_size(int k, int *w, int *h)
{
    int sz = 0;
    if (k >= MK_ICON && k < MK_ICON + HB_COUNT) sz = BTN_D;
    else if (k >= MK_WIFI && k < MK_WIFI + 4) { *w = 48; *h = 36; return; }
    else switch (k) {
        case MK_BTN_FACE: case MK_BTN_EDGE: sz = BTN_D; break;
        case MK_BTN_SHADOW: case MK_BTN_RING: sz = BTN_D + 2 * BTN_PAD; break;
        case MK_BADGE_ICON: case MK_BADGE_IN: case MK_STAR: sz = 36; break;
        case MK_BADGE_OUT: sz = 46; break;
        case MK_TILE_RING: sz = TILE + 2 * RING_PAD; break;
        case MK_TILE_SHADOW: sz = TILE + 2 * SHADE_PAD; break;
        case MK_AV_FACE: case MK_EVERY_BACK: case MK_EVERY_FRONT: sz = AV; break;
        case MK_AV_RING: case MK_AV_CUR: sz = AV + 2 * AV_PAD; break;
        case MK_BATT: case MK_BOLT: *w = 54; *h = 26; return;
        case MK_SLASH: *w = 48; *h = 36; return;
    }
    *w = *h = sz;
}

/* Draws shape k tinted c with its top-left at x,y, making it first if needed. False if it can't. */
static bool stamp(int k, int x, int y, Color c)
{
    int id = MASK_ID + k;
    if (k < 0 || k >= MK_COUNT) return false;
    if (gfx_mask_draw(id, x, y, c)) return true;
    if (is_bad(id)) return false;
    int w = 0, h = 0;
    mk_size(k, &w, &h);
    Mask m;
    bool ok = false;
    if (mask_new(&m, w, h)) {
        build(&m, k);
        u8 *a = malloc((size_t)w * (size_t)h);
        if (a) {
            mask_to_alpha(&m, a);
            ok = gfx_mask_store(id, a, w, h) && gfx_mask_draw(id, x, y, c);
            free(a);
        }
        mask_free(&m);
    }
    if (!ok) mark_bad(id);
    return ok;
}

/* Draws shape k centred on cx,cy. */
static bool stamp_c(int k, int cx, int cy, Color c)
{
    int w = 0, h = 0;
    mk_size(k, &w, &h);
    return stamp(k, cx - w / 2, cy - h / 2, c);
}

static const Color WHITE = { 255, 255, 255, 255 };
static const Color SHADOW = { 0, 0, 0, 255 };

/* The button face: white in the light theme, a lighter grey than the background in the dark one. */
static Color face_color(void) { return g_set.dark_theme ? (Color){ 74, 75, 80, 255 } : WHITE; }

static void draw_letter_circle(const char *name, int cx, int cy, int r, Color bg)
{
    if (r != AV / 2 || !stamp_c(MK_AV_FACE, cx, cy, bg)) gfx_circle(cx, cy, r, bg);
    char letter[5] = { 0 };
    size_t n = name[0] ? 1 : 0;
    while (n && n < 4 && name[n] && ((unsigned char)name[n] & 0xC0) == 0x80) n++;
    memcpy(letter, name, n);
    gfx_text(FONT_LARGE, letter, cx, cy - gfx_font_height(FONT_LARGE) / 2, WHITE, ALIGN_CENTER);
}

static void draw_avatar(Home *h, int i, int x, int y)
{
    int cx = x + AV / 2, cy = y + AV / 2;
    if (i == h->nusers) {   /* every user: two figures */
        if (!stamp(MK_AV_FACE, x, y, face_color())) gfx_circle(cx, cy, AV / 2, T.panel);
        stamp(MK_EVERY_BACK, x, y, T.text_dim);
        stamp(MK_EVERY_FRONT, x, y, T.text);
        return;
    }
    HomeUser *u = &h->users[i];
    if (!u->img_tried) { u->img_tried = true; u->img = plat_user_image(u->uid, &u->img_size); }
    if (!draw_rounded(AVATAR_ID + i, u->img, u->img_size, x, y, AV, 0.5f))
        draw_letter_circle(u->name, cx, cy, AV / 2, user_color(u));
}

static void draw_status(Home *h)
{
    u32 now_ms = SDL_GetTicks();
    if (!h->st_valid || now_ms - h->st_time > 1000) { plat_status(&h->st); h->st_time = now_ms; h->st_valid = true; }
    int fh = gfx_font_height(FONT_NORMAL), cy = AV_Y + AV / 2;
    int x = SCREEN_W - 40;
    if (h->st.battery_known) {
        int mx = x - 54, my = cy - 13;
        int pct = h->st.battery < 0 ? 0 : h->st.battery > 100 ? 100 : h->st.battery;
        int fw = 36 * pct / 100;
        if (fw > 0) gfx_rrect(mx + 6, my + 6, fw, 14, 2, pct <= 15 && !h->st.charging ? T.danger : T.ok);
        if (!stamp(MK_BATT, mx, my, T.text)) gfx_rrect_outline(mx + 1, my + 1, 46, 24, 5, 2, T.text, T.bg);
        if (h->st.charging) stamp(MK_BOLT, mx, my, T.text);
        char p[16];
        snprintf(p, sizeof(p), "%d%%", pct);
        x = mx - 10 - gfx_text(FONT_NORMAL, p, mx - 10, cy - fh / 2, T.text, ALIGN_RIGHT);
    }
    /* Connection: a dot and three arcs that light up with the signal, struck through when off-line. */
    int wx = x - 14 - 48, wy = cy - 20;
    for (int a = 0; a < 4; a++) {
        bool on = h->st.wifi >= 0 && h->st.wifi >= a;
        stamp(MK_WIFI + a, wx, wy, on ? T.text : T.line);
    }
    if (h->st.wifi < 0) stamp(MK_SLASH, wx, wy, T.danger);
    x = wx - 16;
    char clock[16] = "";
    time_t t = time(NULL);
    struct tm tmv;
    if (t != (time_t)-1 && localtime_r(&t, &tmv)) {
        if (g_set.clock_24h) strftime(clock, sizeof(clock), "%H:%M", &tmv);
        else {
            int hr = tmv.tm_hour % 12;
            snprintf(clock, sizeof(clock), "%d:%02d %s", hr ? hr : 12, tmv.tm_min, tmv.tm_hour < 12 ? "AM" : "PM");
        }
    }
    gfx_text(FONT_NORMAL, clock, x, cy - fh / 2, T.text, ALIGN_RIGHT);
}

/* ---------- the button pictures ---------- */

static const Color BTN_COLORS[HB_COUNT] = {
    { 236, 110, 60, 255 },   /* Apps: coral */
    { 40, 170, 110, 255 },   /* Downloads: green */
    { 60, 130, 235, 255 },   /* Album: blue */
    { 0, 180, 205, 255 },    /* Editor: teal */
    { 160, 100, 220, 255 },  /* Share: violet */
    { 130, 134, 144, 255 },  /* Settings: grey */
    { 228, 160, 40, 255 },   /* Tools: amber */
    { 225, 70, 70, 255 },    /* Close: red */
};

/* Plain stand-in pictures, only used if a smooth one can't be made. */
static void glyph(int b, int cx, int cy, Color c, Color fill)
{
    switch (b) {
        case HB_APPS:   /* four rounded squares */
            for (int i = 0; i < 4; i++) gfx_rrect(cx - 19 + (i % 2) * 21, cy - 19 + (i / 2) * 21, 17, 17, 5, c);
            break;
        case HB_DOWNLOADS: {   /* arrow into a tray */
            gfx_rect(cx - 4, cy - 20, 8, 18, c);
            gfx_tri(cx - 13, cy - 4, cx + 13, cy - 4, cx, cy + 9, c);
            gfx_rect(cx - 19, cy + 6, 5, 13, c);
            gfx_rect(cx + 14, cy + 6, 5, 13, c);
            gfx_rect(cx - 19, cy + 14, 38, 5, c);
            break;
        }
        case HB_ALBUM:   /* a framed picture */
            gfx_rrect_outline(cx - 21, cy - 17, 42, 34, 5, 4, c, fill);
            gfx_tri(cx - 15, cy + 11, cx - 3, cy - 5, cx + 7, cy + 11, c);
            gfx_tri(cx, cy + 11, cx + 8, cy + 1, cx + 16, cy + 11, c);
            gfx_circle(cx + 9, cy - 7, 4, c);
            break;
        case HB_EDITOR: {   /* a quill */
            int xs[8] = { cx + 18, cx + 10, cx - 2, cx - 11, cx - 14, cx - 6, cx + 6, cx + 15 };
            int ys[8] = { cy - 20, cy - 18, cy - 11, cy - 1, cy + 8, cy + 4, cy - 4, cy - 13 };
            gfx_poly(xs, ys, 8, c);
            thick_line((float)(cx + 12), (float)(cy - 14), (float)(cx - 18), (float)(cy + 18), 3, c);
            gfx_rect(cx - 20, cy + 18, 22, 3, c);
            break;
        }
        case HB_SHARE:   /* three dots joined */
            thick_line((float)(cx - 12), (float)cy, (float)(cx + 12), (float)(cy - 12), 4, c);
            thick_line((float)(cx - 12), (float)cy, (float)(cx + 12), (float)(cy + 12), 4, c);
            gfx_circle(cx - 12, cy, 8, c);
            gfx_circle(cx + 12, cy - 12, 8, c);
            gfx_circle(cx + 12, cy + 12, 8, c);
            break;
        case HB_SETTINGS: {   /* a gear */
            for (int i = 0; i < 8; i++) {
                float a = (float)i * 3.14159265f / 4;
                float ca = cosf(a), sa = sinf(a), r0 = 12, r1 = 21, w = 5;
                int xs[4] = { (int)lroundf(cx + ca * r0 - sa * w), (int)lroundf(cx + ca * r1 - sa * w),
                              (int)lroundf(cx + ca * r1 + sa * w), (int)lroundf(cx + ca * r0 + sa * w) };
                int ys[4] = { (int)lroundf(cy + sa * r0 + ca * w), (int)lroundf(cy + sa * r1 + ca * w),
                              (int)lroundf(cy + sa * r1 - ca * w), (int)lroundf(cy + sa * r0 - ca * w) };
                gfx_poly(xs, ys, 4, c);
            }
            gfx_circle(cx, cy, 15, c);
            gfx_circle(cx, cy, 6, fill);
            break;
        }
        case HB_TOOLS:   /* a wrench */
            thick_line((float)(cx + 4), (float)(cy - 4), (float)(cx - 17), (float)(cy + 17), 5, c);
            gfx_circle(cx + 11, cy - 11, 12, c);
            gfx_circle(cx + 11, cy - 11, 5, fill);
            gfx_tri(cx + 11, cy - 11, cx + 13, cy - 29, cx + 29, cy - 13, fill);
            break;
        case HB_POWER:   /* a ring with a bar */
            gfx_circle(cx, cy + 2, 18, c);
            gfx_circle(cx, cy + 2, 13, fill);
            gfx_rect(cx - 8, cy - 20, 16, 16, fill);
            gfx_rrect(cx - 3, cy - 21, 6, 22, 3, c);
            break;
    }
}

/* ---------- layout ---------- */

static SDL_Rect tile_rect(const Home *h, int i)
{
    return (SDL_Rect){ ROW_X + i * (TILE + TILE_GAP) - (int)lroundf(h->scroll), ROW_Y, TILE, TILE };
}

static SDL_Rect button_rect(int b)
{
    int cx = SCREEN_W / 2 - (HB_COUNT - 1) * BTN_STEP / 2 + b * BTN_STEP;
    return (SDL_Rect){ cx - BTN_D / 2, BTN_CY - BTN_D / 2, BTN_D, BTN_D };
}

static int nav_users(const Home *h) { return h->nusers > 1 ? h->nusers + 1 : h->nusers ? 1 : 1; }

static SDL_Rect avatar_rect(int i) { return (SDL_Rect){ AV_X + i * AV_STEP, AV_Y, AV, AV }; }

static void tile_label(const Home *h, int si, char *out, size_t outsz)
{
    const SaveEntry *e = &h->saves[si];
    if (e->device) snprintf(out, outsz, "%s  (every user)", e->game);
    else if (h->cur_user == h->nusers) snprintf(out, outsz, "%s  (%s)", e->game, e->user);
    else snprintf(out, outsz, "%s", e->game);
}

/* The nudge, in pixels, for the ring in zone z: a quick spring that settles. */
static int bump_px(const Home *h, int z)
{
    if (!h->bump_dir || h->zone != z) return 0;
    float t = (float)h->bump_t;
    return (int)lroundf((float)h->bump_dir * 9.0f * sinf(t * 0.6f) * expf(-t * 0.16f));
}

static void draw(Home *h, const Hint *hints, int nh)
{
    float pulse = (sinf((float)SDL_GetTicks() / 260.0f) + 1) / 2;
    Color ring = mix(T.accent, (Color){ 255, 255, 255, 255 }, pulse * 0.45f);

    /* users */
    int nu = nav_users(h);
    for (int i = 0; i < nu; i++) {
        SDL_Rect r = avatar_rect(i);
        int u = h->nusers ? (i < h->nusers ? i : h->nusers) : h->nusers;
        bool cur = u == h->cur_user, focus = h->zone == HZ_USERS && i == h->user_sel;
        if (cur && !focus) stamp(MK_AV_CUR, r.x - AV_PAD, r.y - AV_PAD, T.text_dim);
        draw_avatar(h, u, r.x, r.y);
    }
    if (h->zone == HZ_USERS) {
        int rx = AV_X + (int)lroundf(h->ring_u * AV_STEP) + bump_px(h, HZ_USERS);
        stamp(MK_AV_RING, rx - AV_PAD, AV_Y - AV_PAD, ring);
    }
    if (h->zone == HZ_USERS) {
        int i = h->user_sel, u = h->nusers ? (i < h->nusers ? i : h->nusers) : h->nusers;
        const char *nm = u < h->nusers ? h->users[u].name : tr("Every user");
        gfx_text_fit(FONT_NORMAL, nm, AV_X + nu * AV_STEP + 10, AV_Y + (AV - gfx_font_height(FONT_NORMAL)) / 2, 330, T.accent, ALIGN_LEFT);
    }
    draw_status(h);

    /* games */
    if (h->nshown == 0) {
        gfx_text_wrap(FONT_NORMAL, h->count ? "No saves for this user yet. Pick another user at the top left."
                                            : "No game saves found on this console.",
                      ROW_X, ROW_Y + TILE / 2 - 20, ROW_VIS, T.text_dim, true);
    } else {
        SDL_RenderSetClipRect(g_ren, &(SDL_Rect){ 0, ROW_Y - 60, SCREEN_W, TILE + 90 });
        for (int i = 0; i < h->nshown; i++) {
            SDL_Rect r = tile_rect(h, i);
            if (r.x + TILE < -20 || r.x > SCREEN_W + 20) continue;
            const SaveEntry *e = &h->saves[h->shown[i]];
            bool sel = i == h->game_sel;
            stamp(MK_TILE_SHADOW, r.x - SHADE_PAD, r.y - SHADE_PAD + 5, SHADOW);
            if (sel && h->zone == HZ_GAMES && is_bad(MASK_ID + MK_TILE_RING)) {   /* plain stand-in */
                gfx_rrect(r.x - 9, r.y - 9, TILE + 18, TILE + 18, 34, ring);
                gfx_rrect(r.x - 4, r.y - 4, TILE + 8, TILE + 8, 30, T.bg);
            }
            size_t isz = 0;
            const u8 *img = e->icon >= 0 ? saves_icon(e->icon, &isz) : NULL;
            if (!img || !draw_rounded(TILE_ID + e->icon, img, isz, r.x, r.y, TILE, 0.105f)) {
                UiItem it = { e->game, NULL, TONE_DIM, UI_ICON_LETTER };
                ui_draw_icon(&it, r.x, r.y, TILE);
            }
            if (h->editor && h->editor[h->shown[i]]) {   /* the editor badge */
                int bx = r.x + TILE - 34, by = r.y + TILE - 34;
                if (!stamp_c(MK_BADGE_OUT, bx, by, T.bg) || !stamp_c(MK_BADGE_IN, bx, by, T.accent) ||
                    !stamp_c(MK_BADGE_ICON, bx, by, WHITE)) {
                    gfx_circle(bx, by, 22, T.bg);
                    gfx_circle(bx, by, 18, T.accent);
                    glyph(HB_EDITOR, bx, by, WHITE, T.accent);
                }
            }
            if (favs_has(e->app_id)) {   /* the favourite star, top left */
                int bx = r.x + 30, by = r.y + 30;
                Color amber = { 228, 160, 40, 255 };
                if (!stamp_c(MK_BADGE_OUT, bx, by, T.bg) || !stamp_c(MK_BADGE_IN, bx, by, amber) || !stamp_c(MK_STAR, bx, by, WHITE)) {
                    gfx_circle(bx, by, 22, T.bg);
                    gfx_circle(bx, by, 18, amber);
                    gfx_tri(bx, by - 13, bx - 11, by + 9, bx + 11, by + 9, WHITE);
                }
            }
            if (sel) {
                char label[0xC8];
                tile_label(h, h->shown[i], label, sizeof(label));
                int lx = r.x + TILE / 2, lw = gfx_text_width(FONT_NORMAL, label);
                if (lw > 700) lw = 700;
                if (lx - lw / 2 < 30) lx = 30 + lw / 2;
                if (lx + lw / 2 > SCREEN_W - 30) lx = SCREEN_W - 30 - lw / 2;
                gfx_text_fit(FONT_NORMAL, label, lx, ROW_Y - 44, 700, h->zone == HZ_GAMES ? T.accent : T.text_dim, ALIGN_CENTER);
            }
        }
        if (h->zone == HZ_GAMES && !is_bad(MASK_ID + MK_TILE_RING)) {   /* the ring glides on top */
            int rx = ROW_X + (int)lroundf(h->ring_g * (TILE + TILE_GAP) - h->scroll) + bump_px(h, HZ_GAMES);
            stamp(MK_TILE_RING, rx - RING_PAD, ROW_Y - RING_PAD, ring);
        }
        SDL_RenderSetClipRect(g_ren, NULL);
    }

    /* buttons */
    for (int b = 0; b < HB_COUNT; b++) {
        SDL_Rect r = button_rect(b);
        int cx = r.x + BTN_D / 2, cy = r.y + BTN_D / 2;
        bool sel = h->zone == HZ_BUTTONS && b == h->btn_sel;
        Color face = face_color();
        stamp(MK_BTN_SHADOW, r.x - BTN_PAD, r.y - BTN_PAD + 3, SHADOW);
        if (sel && is_bad(MASK_ID + MK_BTN_RING)) {   /* plain stand-in */
            gfx_circle(cx, cy, BTN_D / 2 + 8, ring);
            gfx_circle(cx, cy, BTN_D / 2 + 3, T.bg);
        }
        if (!stamp(MK_BTN_FACE, r.x, r.y, face)) gfx_circle(cx, cy, BTN_D / 2, face);
        stamp(MK_BTN_EDGE, r.x, r.y, mix(T.line, face, 0.35f));
        if (!stamp(MK_ICON + b, r.x, r.y, BTN_COLORS[b])) glyph(b, cx, cy, BTN_COLORS[b], face);
        if (sel) gfx_text(FONT_NORMAL, tr(HOME_BUTTON_NAMES[b]), cx, r.y + BTN_D + 14, T.accent, ALIGN_CENTER);
    }
    if (h->zone == HZ_BUTTONS && !is_bad(MASK_ID + MK_BTN_RING)) {
        SDL_Rect r0 = button_rect(0);
        int rx = r0.x + (int)lroundf(h->ring_b * BTN_STEP) + bump_px(h, HZ_BUTTONS);
        stamp(MK_BTN_RING, rx - BTN_PAD, r0.y - BTN_PAD, ring);
    }
    gfx_hline(30, BOTTOM_Y, SCREEN_W - 60, T.line);
    ui_hints_draw(hints, nh);
    if (h->fade > 0) {
        Color f = T.bg;
        f.a = (u8)(h->fade * 255);
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, f);
    }
}

/* Moves the rings toward the selection and lets the nudge die down. */
static void animate(Home *h)
{
    float *pos[3] = { &h->ring_g, &h->ring_b, &h->ring_u };
    int to[3] = { h->game_sel, h->btn_sel, h->user_sel };
    for (int i = 0; i < 3; i++) {
        *pos[i] += ((float)to[i] - *pos[i]) * 0.38f;
        if (fabsf((float)to[i] - *pos[i]) < 0.01f) *pos[i] = (float)to[i];
    }
    if (h->bump_dir && ++h->bump_t > 24) h->bump_dir = 0;
    if (h->fade > 0) h->fade = h->fade > 0.15f ? h->fade - 0.15f : 0;
}

static void snap_rings(Home *h) { h->ring_g = (float)h->game_sel; h->ring_b = (float)h->btn_sel; h->ring_u = (float)h->user_sel; }

int home_run(Home *h, int *out)
{
    static const Hint hint_game[] = { { BTN_Y, "Search" }, { BTN_X, "Start game" }, { BTN_A, "Open" }, { BTN_PLUS, "Close" } };
    static const Hint hint_game_nx[] = { { BTN_Y, "Search" }, { BTN_A, "Open" }, { BTN_PLUS, "Close" } };
    static const Hint hint_btn[] = { { BTN_A, "OK" }, { BTN_PLUS, "Close" } };
    static const Hint hint_user[] = { { BTN_A, "Show saves" }, { BTN_PLUS, "Close" } };
    *out = -1;
    ui_back_sound(false);
    h->fade = 1;
    h->bump_dir = 0;
    snap_rings(h);
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        int zone0 = h->zone, game0 = h->game_sel, btn0 = h->btn_sel, user0 = h->user_sel, cur0 = h->cur_user;
        bool can_start = plat_can_launch() && h->nshown > 0;
        const Hint *hints = h->zone == HZ_GAMES ? (can_start ? hint_game : hint_game_nx) : h->zone == HZ_BUTTONS ? hint_btn : hint_user;
        int nh = h->zone == HZ_GAMES ? (can_start ? 4 : 3) : 2;
        ui_hints_input(hints, nh, &in);
        int result = -1;
        int nu = nav_users(h);
        if (in.down & BTN_PLUS) { result = HOME_EXIT; }
        else if (in.down & BTN_Y && h->nshown) { result = HOME_SEARCH; in.down &= ~(u32)BTN_Y; }

        /* touch */
        if (in.tap) {
            for (int i = 0; i < nu; i++)
                if (ui_in_rect(in.tap_x, in.tap_y, avatar_rect(i))) {
                    home_set_user(h, h->nusers ? (i < h->nusers ? i : h->nusers) : h->nusers);
                    h->user_sel = i;
                    h->zone = h->nshown ? HZ_GAMES : HZ_USERS;
                }
            for (int b = 0; b < HB_COUNT; b++)
                if (ui_in_rect(in.tap_x, in.tap_y, button_rect(b))) {
                    h->zone = HZ_BUTTONS;
                    h->btn_sel = b;
                    *out = b;
                    result = HOME_BUTTON;
                }
            if (in.tap_y >= ROW_Y && in.tap_y < ROW_Y + TILE)
                for (int i = 0; i < h->nshown; i++) {
                    SDL_Rect r = tile_rect(h, i);
                    if (r.x >= SCREEN_W || r.x + TILE <= 0) continue;
                    if (ui_in_rect(in.tap_x, in.tap_y, r)) {
                        h->zone = HZ_GAMES;
                        h->game_sel = i;
                        h->target = home_reveal(h->scroll, i, h->nshown);
                        *out = h->shown[i];
                        result = HOME_GAME;
                    }
                }
        }
        if (in.touching && in.drag_dx && in.start_y >= ROW_Y - 40 && in.start_y < ROW_Y + TILE + 40) {
            float m = home_max_scroll(h->nshown);
            h->scroll -= (float)in.drag_dx;
            if (h->scroll < 0) h->scroll = 0;
            if (h->scroll > m) h->scroll = m;
            h->target = h->scroll;
        }

        /* buttons and sticks */
        if (result < 0) {
            u32 d = in.down;
            if (h->zone == HZ_GAMES) {
                if (d & BTN_LEFT && h->game_sel > 0) h->game_sel--;
                if (d & BTN_RIGHT && h->game_sel < h->nshown - 1) h->game_sel++;
                if (d & (BTN_LEFT | BTN_RIGHT)) h->target = home_reveal(h->target, h->game_sel, h->nshown);
                if (d & BTN_UP) { h->zone = HZ_USERS; h->user_sel = h->cur_user < h->nusers ? h->cur_user : nu - 1; }
                else if (d & BTN_DOWN) h->zone = HZ_BUTTONS;
                else if (d & BTN_A && h->nshown) { *out = h->shown[h->game_sel]; result = HOME_GAME; }
                else if (d & BTN_X && can_start) { *out = h->shown[h->game_sel]; result = HOME_START_GAME; }
            } else if (h->zone == HZ_BUTTONS) {
                if (d & BTN_LEFT && h->btn_sel > 0) h->btn_sel--;
                if (d & BTN_RIGHT && h->btn_sel < HB_COUNT - 1) h->btn_sel++;
                if (d & BTN_UP) h->zone = h->nshown ? HZ_GAMES : HZ_USERS;
                else if (d & BTN_A) { *out = h->btn_sel; result = HOME_BUTTON; }
            } else {
                if (h->user_sel >= nu) h->user_sel = nu - 1;
                if (d & BTN_LEFT && h->user_sel > 0) h->user_sel--;
                if (d & BTN_RIGHT && h->user_sel < nu - 1) h->user_sel++;
                if (d & BTN_DOWN) h->zone = h->nshown ? HZ_GAMES : HZ_BUTTONS;
                else if (d & BTN_A) {
                    int i = h->user_sel;
                    home_set_user(h, h->nusers ? (i < h->nusers ? i : h->nusers) : h->nusers);
                    h->zone = h->nshown ? HZ_GAMES : HZ_USERS;
                }
            }
        }
        if (h->game_sel >= h->nshown) h->game_sel = h->nshown ? h->nshown - 1 : 0;

        /* sounds, and the feel of moving */
        bool moved = h->game_sel != game0 || h->btn_sel != btn0 || h->user_sel != user0 || h->cur_user != cur0;
        if (h->zone != zone0 || h->cur_user != cur0) snap_rings(h);
        if (result == HOME_START_GAME) sound_play(SND_OPEN);
        else if (result == HOME_EXIT) sound_play(SND_BACK);
        else if (result >= 0) sound_play(SND_SELECT);
        else if (moved || h->zone != zone0) sound_play(SND_MOVE);
        else if (in.fresh & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN)) {
            sound_play(SND_EDGE);
            if (in.fresh & (BTN_LEFT | BTN_RIGHT)) { h->bump_dir = in.fresh & BTN_LEFT ? -1 : 1; h->bump_t = 0; }
        }
        animate(h);
        if (!in.touching) h->scroll += (h->target - h->scroll) * 0.35f;
        if (fabsf(h->target - h->scroll) < 0.5f) h->scroll = h->target;

        draw(h, hints, nh);
        ui_end();
        if (result >= 0) { ui_back_sound(true); return result; }
    }
    ui_back_sound(true);
    return HOME_EXIT;
}
