#include "skin.h"
#include "settings.h"
#include <string.h>
#include <time.h>

/* Drawing families: one per game's menu style. */
enum {
    FAM_ODYSSEY, FAM_ZELDA, FAM_SPLAT, FAM_KART, FAM_MIITOPIA, FAM_TOMO, FAM_WONDER, FAM_LUIGI,
    FAM_PAPER, FAM_SMASH, FAM_CELESTE, FAM_UNDERTALE, FAM_BLOONS, FAM_ACNH, FAM_HK, FAM_POKEMON
};

typedef struct {
    const char *game;   /* matched as the start of the editor's title */
    const char *name;
    int fam, nav, sel, radius;
    bool panel_page;    /* content sits on one big panel (light pages on a coloured background) */
    Color bg, bg2, panel, line, text, dim, accent, selfill, band, bandtext, d1, d2;
} Skin;

#define C(r, g, b) { r, g, b, 255 }
#define CA(r, g, b, a) { r, g, b, a }

static const Skin SKINS[] = {
    /* Super Mario Odyssey: dark blue pause screen, red title band, yellow picks, pages left and right */
    { "Super Mario Odyssey", "odyssey", FAM_ODYSSEY, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 14, false,
      C(22, 28, 66), C(10, 12, 34), C(38, 46, 98), C(70, 82, 150), C(255, 255, 255), C(170, 180, 220),
      C(255, 214, 0), C(60, 52, 40), C(226, 30, 38), C(255, 255, 255), C(255, 214, 0), C(226, 30, 38) },
    /* Breath of the Wild: black inventory, thin light lines, glowing corner brackets */
    { "Breath of the Wild", "zelda-botw", FAM_ZELDA, SKIN_NAV_TABS, SKIN_SEL_BRACKETS, 4, false,
      C(16, 16, 14), C(4, 4, 4), CA(40, 40, 36, 235), C(110, 104, 86), C(242, 238, 224), C(166, 158, 136),
      C(250, 236, 150), C(58, 56, 40), C(16, 16, 14), C(242, 238, 224), C(96, 200, 230), C(232, 150, 40) },
    /* Tears of the Kingdom: the same layout with its green and gold */
    { "Tears of the Kingdom", "zelda-totk", FAM_ZELDA, SKIN_NAV_TABS, SKIN_SEL_BRACKETS, 4, false,
      C(14, 20, 14), C(4, 8, 4), CA(34, 44, 32, 235), C(104, 120, 84), C(240, 242, 222), C(160, 170, 140),
      C(214, 234, 110), C(48, 62, 34), C(14, 20, 14), C(240, 242, 222), C(150, 230, 90), C(232, 196, 80) },
    { "Hyrule Warriors", "zelda-hw", FAM_ZELDA, SKIN_NAV_TABS, SKIN_SEL_BRACKETS, 4, false,
      C(24, 18, 12), C(8, 6, 4), CA(48, 38, 26, 235), C(130, 104, 66), C(246, 236, 214), C(176, 156, 120),
      C(244, 204, 96), C(70, 52, 28), C(24, 18, 12), C(246, 236, 214), C(244, 204, 96), C(200, 70, 40) },
    /* Splatoon 2: black with pink and green ink */
    { "Splatoon 2", "splatoon2", FAM_SPLAT, SKIN_NAV_TABS, SKIN_SEL_SLANT, 6, false,
      C(20, 18, 24), C(10, 10, 12), C(40, 36, 46), C(84, 78, 96), C(255, 255, 255), C(180, 176, 190),
      C(190, 250, 40), C(52, 60, 30), C(240, 40, 140), C(255, 255, 255), C(240, 40, 140), C(190, 250, 40) },
    /* Splatoon 3: black with yellow and blue ink */
    { "Splatoon 3", "splatoon3", FAM_SPLAT, SKIN_NAV_TABS, SKIN_SEL_SLANT, 6, false,
      C(18, 18, 24), C(8, 8, 12), C(38, 38, 50), C(82, 82, 104), C(255, 255, 255), C(180, 180, 196),
      C(236, 240, 60), C(56, 56, 28), C(90, 60, 236), C(255, 255, 255), C(90, 60, 236), C(236, 240, 60) },
    /* Mario Kart 8 Deluxe: dark blue with red slanted bands */
    { "Mario Kart 8", "mariokart", FAM_KART, SKIN_NAV_TABS, SKIN_SEL_SLANT, 6, false,
      C(16, 30, 74), C(6, 12, 36), C(30, 50, 110), C(70, 96, 170), C(255, 255, 255), C(176, 190, 228),
      C(255, 196, 0), C(70, 60, 30), C(220, 24, 36), C(255, 255, 255), C(255, 255, 255), C(220, 24, 36) },
    /* Miitopia: sky blue and white rounded panels */
    { "Miitopia", "miitopia", FAM_MIITOPIA, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 22, true,
      C(120, 196, 244), C(206, 236, 255), C(255, 255, 255), C(200, 214, 230), C(40, 60, 96), C(100, 116, 146),
      C(240, 120, 20), C(255, 238, 214), C(44, 120, 210), C(255, 255, 255), C(255, 255, 255), C(255, 214, 90) },
    /* Tomodachi Life: white with orange */
    { "Tomodachi Life", "tomodachi", FAM_TOMO, SKIN_NAV_TABS, SKIN_SEL_PILL, 22, true,
      C(255, 246, 232), C(255, 232, 204), C(255, 255, 255), C(240, 212, 180), C(70, 52, 36), C(140, 116, 92),
      C(240, 110, 20), C(255, 218, 170), C(246, 132, 30), C(255, 255, 255), C(255, 196, 140), C(120, 200, 230) },
    /* Super Mario Bros. Wonder: purple with bright spots */
    { "Super Mario Bros. Wonder", "wonder", FAM_WONDER, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 18, false,
      C(70, 36, 130), C(30, 14, 70), C(96, 58, 168), C(140, 104, 210), C(255, 255, 255), C(206, 190, 236),
      C(255, 220, 40), C(90, 70, 60), C(230, 40, 120), C(255, 255, 255), C(255, 220, 40), C(60, 220, 230) },
    /* Luigi's Mansion 2 HD: dark green with a torch beam */
    { "Luigi's Mansion", "luigi", FAM_LUIGI, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 10, false,
      C(16, 34, 26), C(4, 12, 8), C(30, 56, 42), C(64, 104, 80), C(236, 246, 236), C(150, 180, 160),
      C(250, 232, 120), C(56, 64, 36), C(20, 120, 60), C(255, 255, 255), CA(250, 240, 160, 26), C(90, 220, 140) },
    /* Paper Mario: The Origami King: paper panels on a cork board */
    { "Paper Mario", "papermario", FAM_PAPER, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 4, true,
      C(196, 160, 112), C(176, 138, 92), C(255, 252, 244), C(214, 200, 176), C(52, 40, 30), C(120, 104, 86),
      C(220, 50, 40), C(255, 232, 210), C(220, 50, 40), C(255, 255, 255), C(150, 116, 74), C(250, 210, 60) },
    /* Super Smash Bros. Ultimate: black and red with light rays */
    { "Super Smash Bros", "smash", FAM_SMASH, SKIN_NAV_TABS, SKIN_SEL_SLANT, 4, false,
      C(30, 6, 8), C(6, 2, 2), C(54, 16, 18), C(110, 50, 50), C(255, 255, 255), C(206, 170, 170),
      C(255, 170, 30), C(80, 40, 16), C(200, 20, 24), C(255, 255, 255), CA(255, 120, 60, 22), C(255, 170, 30) },
    /* Celeste: night sky over the mountain, pink picks */
    { "Celeste", "celeste", FAM_CELESTE, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 6, false,
      C(30, 28, 70), C(8, 10, 30), C(46, 44, 96), C(90, 86, 150), C(255, 255, 255), C(186, 184, 220),
      C(255, 110, 170), C(70, 40, 80), C(30, 28, 70), C(255, 255, 255), C(255, 255, 255), C(20, 22, 50) },
    /* Undertale: black boxes with white borders, yellow picks and the red heart */
    { "Undertale", "undertale", FAM_UNDERTALE, SKIN_NAV_MENU, SKIN_SEL_HEART, 0, false,
      C(0, 0, 0), C(0, 0, 0), C(0, 0, 0), C(255, 255, 255), C(255, 255, 255), C(190, 190, 190),
      C(255, 255, 0), C(0, 0, 0), C(0, 0, 0), C(255, 255, 255), C(255, 0, 0), C(255, 255, 255) },
    /* Bloons TD 5: sky, grass and a chunky yellow band */
    { "Bloons TD 5", "bloons", FAM_BLOONS, SKIN_NAV_TABS, SKIN_SEL_OUTLINE, 18, true,
      C(110, 190, 240), C(170, 220, 250), C(255, 255, 255), C(190, 210, 220), C(30, 50, 70), C(96, 112, 128),
      C(230, 70, 30), C(255, 236, 200), C(255, 206, 40), C(40, 40, 30), C(100, 190, 60), C(70, 150, 40) },
    /* Animal Crossing: New Horizons: cream paper, brown text, a phone of apps */
    { "Animal Crossing", "acnh", FAM_ACNH, SKIN_NAV_APPS, SKIN_SEL_PILL, 26, false,
      C(250, 244, 222), C(242, 232, 200), C(255, 252, 240), C(226, 212, 176), C(114, 92, 66), C(160, 140, 112),
      C(30, 170, 150), C(255, 226, 96), C(255, 252, 240), C(114, 92, 66), C(238, 226, 190), C(120, 200, 120) },
    /* Hollow Knight: black, thin white lines, centred titles */
    { "Hollow Knight", "hollowknight", FAM_HK, SKIN_NAV_TABS, SKIN_SEL_BRACKETS, 0, false,
      C(10, 12, 16), C(0, 0, 0), CA(24, 28, 34, 230), C(120, 124, 132), C(240, 240, 240), C(150, 154, 160),
      C(255, 255, 255), C(40, 44, 52), C(10, 12, 16), C(240, 240, 240), CA(140, 160, 190, 20), C(200, 200, 200) },
    /* Pokemon: the bag, white pockets on red */
    { "Pokemon", "pokemon", FAM_POKEMON, SKIN_NAV_TABS, SKIN_SEL_PILL, 16, true,
      C(214, 56, 46), C(150, 30, 30), C(252, 250, 244), C(220, 210, 200), C(40, 40, 44), C(110, 110, 118),
      C(214, 56, 46), C(255, 214, 120), C(40, 40, 44), C(255, 255, 255), C(255, 255, 255), C(240, 120, 50) },
};

#define NSKINS ((int)(sizeof(SKINS) / sizeof(*SKINS)))

static const Skin *s_skin;
static int s_depth;
static Theme s_saved;

static bool is_light(Color c) { return c.r * 3 + c.g * 6 + c.b > 1500; }

void skin_enter(const char *game)
{
    if (s_depth++ > 0) return;   /* nested: keep the outer look */
    s_skin = NULL;
    if (!game || !g_set.game_menus) return;
    for (int i = 0; i < NSKINS; i++)
        if (!strncmp(game, SKINS[i].game, strlen(SKINS[i].game))) { s_skin = &SKINS[i]; break; }
    if (!s_skin) return;
    s_saved = T;
    const Skin *k = s_skin;
    T.bg = k->bg;
    T.panel = k->panel;
    T.line = k->line;
    T.text = k->text;
    T.text_dim = k->dim;
    T.accent = k->accent;
    T.sel_fill = k->selfill;
    bool light = is_light(k->panel_page ? k->panel : k->bg);
    T.danger = light ? (Color){ 200, 30, 30, 255 } : (Color){ 255, 96, 96, 255 };
    T.ok = light ? (Color){ 20, 140, 60, 255 } : (Color){ 110, 230, 140, 255 };
    T.button = light ? (Color){ 70, 60, 50, 255 } : (Color){ 90, 90, 96, 255 };
    T.button_text = (Color){ 255, 255, 255, 255 };
}

void skin_leave(void)
{
    if (s_depth <= 0) return;
    if (--s_depth > 0) return;
    if (s_skin) T = s_saved;
    s_skin = NULL;
}

bool skin_active(void) { return s_skin != NULL; }
int  skin_nav(void) { return s_skin ? s_skin->nav : SKIN_NAV_MENU; }
int  skin_sel(void) { return s_skin ? s_skin->sel : SKIN_SEL_OUTLINE; }
int  skin_radius(int normal) { return s_skin ? s_skin->radius : normal; }
const char *skin_name(void) { return s_skin ? s_skin->name : NULL; }

/* ---------- small drawing helpers ---------- */

static Color alpha(Color c, u8 a) { c.a = a; return c; }

static Color mix(Color a, Color b, int t, int n)
{
    return (Color){ (u8)(a.r + (b.r - a.r) * t / n), (u8)(a.g + (b.g - a.g) * t / n),
                    (u8)(a.b + (b.b - a.b) * t / n), 255 };
}

static void vgradient(int y0, int y1, Color top, Color bottom)
{
    const int steps = 24;
    int h = y1 - y0;
    for (int i = 0; i < steps; i++) {
        int a = y0 + h * i / steps, b = y0 + h * (i + 1) / steps;
        gfx_rect(0, a, SCREEN_W, b - a, mix(top, bottom, i, steps - 1));
    }
}

/* The same "random" spots every frame. */
static u32 lcg(u32 *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }

static void spots(u32 seed, int n, int rmin, int rmax, Color c, int y0, int y1)
{
    for (int i = 0; i < n; i++) {
        int x = (int)(lcg(&seed) % SCREEN_W), y = y0 + (int)(lcg(&seed) % (u32)(y1 - y0));
        int r = rmin + (int)(lcg(&seed) % (u32)(rmax - rmin + 1));
        gfx_circle(x, y, r, c);
    }
}

static void slant_box(int x, int y, int w, int h, int lean, Color c)
{
    int xs[4] = { x + lean, x + w, x + w - lean, x };
    int ys[4] = { y, y, y + h, y + h };
    gfx_poly(xs, ys, 4, c);
}

static void ink_blob(int x, int y, int r, Color c)
{
    gfx_circle(x, y, r, c);
    gfx_circle(x + r * 3 / 4, y + r / 3, r * 2 / 3, c);
    gfx_circle(x - r * 2 / 3, y + r / 2, r / 2, c);
    gfx_circle(x + r / 4, y - r * 3 / 4, r / 2, c);
    gfx_circle(x + r + r / 2, y - r / 2, r / 5, c);
    gfx_circle(x - r - r / 3, y - r / 3, r / 6, c);
}

static void heart(int cx, int cy, int s, Color c)
{
    gfx_circle(cx - s / 2, cy - s / 4, s / 2, c);
    gfx_circle(cx + s / 2, cy - s / 4, s / 2, c);
    gfx_tri(cx - s, cy - s / 8, cx + s, cy - s / 8, cx, cy + s, c);
}

static void diamond(int cx, int cy, int s, Color c)
{
    int xs[4] = { cx, cx + s, cx, cx - s }, ys[4] = { cy - s, cy, cy + s, cy };
    gfx_poly(xs, ys, 4, c);
}

static void border(int x, int y, int w, int h, int t, Color c)
{
    gfx_rect(x, y, w, t, c);
    gfx_rect(x, y + h - t, w, t, c);
    gfx_rect(x, y, t, h, c);
    gfx_rect(x + w - t, y, t, h, c);
}

/* ---------- backdrop ---------- */

void skin_backdrop(void)
{
    const Skin *k = s_skin;
    if (!k) return;
    switch (k->fam) {
    case FAM_ODYSSEY:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        for (int x = -SCREEN_H; x < SCREEN_W; x += 90) {   /* faint diagonal stripes */
            int xs[4] = { x, x + 40, x + 40 + SCREEN_H, x + SCREEN_H }, ys[4] = { 0, 0, SCREEN_H, SCREEN_H };
            gfx_poly(xs, ys, 4, (Color){ 255, 255, 255, 8 });
        }
        break;
    case FAM_ZELDA:
    case FAM_HK:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        if (k->fam == FAM_HK) spots(7, 14, 60, 160, k->d1, TOPBAR_H, BOTTOM_Y);
        break;
    case FAM_SPLAT:
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, k->bg);
        /* ink splats kept to the edges, clear of the page tabs and the button hints */
        ink_blob(20, BOTTOM_Y - 80, 54, alpha(k->d1, 200));
        ink_blob(SCREEN_W + 8, 420, 54, alpha(k->d2, 200));
        ink_blob(SCREEN_W - 24, BOTTOM_Y - 30, 18, alpha(k->d1, 160));
        ink_blob(24, 300, 22, alpha(k->d2, 150));
        break;
    case FAM_KART:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        for (int x = -400; x < SCREEN_W; x += 160) slant_box(x, 0, 60, SCREEN_H, 300, (Color){ 255, 255, 255, 10 });
        break;
    case FAM_MIITOPIA:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        spots(3, 10, 30, 70, (Color){ 255, 255, 255, 90 }, TOPBAR_H, SCREEN_H);
        break;
    case FAM_TOMO:
    case FAM_ACNH:
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, k->bg);
        for (int y = 30; y < SCREEN_H; y += 60)          /* polka dots */
            for (int x = (y / 60) % 2 ? 30 : 60; x < SCREEN_W; x += 60) gfx_circle(x, y, 7, k->d1);
        break;
    case FAM_WONDER:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        spots(11, 40, 2, 5, alpha(k->d1, 160), 0, SCREEN_H);
        spots(19, 12, 3, 6, alpha(k->d2, 160), 0, SCREEN_H);
        break;
    case FAM_LUIGI:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        gfx_tri(0, 0, SCREEN_W, SCREEN_H - 120, SCREEN_W / 2, SCREEN_H, k->d1);   /* the torch beam */
        break;
    case FAM_PAPER:
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, k->bg);
        spots(5, 160, 1, 2, alpha(k->d1, 200), 0, SCREEN_H);                       /* cork */
        break;
    case FAM_SMASH:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        for (int i = 0; i < 12; i++) {                                              /* light rays */
            int cx = SCREEN_W / 2, cy = SCREEN_H / 2;
            int a = i * 110, b = a + 50;
            gfx_tri(cx, cy, a - 300, -40, b - 300, -40, k->d1);
            gfx_tri(cx, cy, SCREEN_W + 300 - a, SCREEN_H + 40, SCREEN_W + 300 - b, SCREEN_H + 40, k->d1);
        }
        break;
    case FAM_CELESTE: {
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        spots(23, 70, 1, 2, alpha(k->d1, 170), 0, SCREEN_H - 120);                  /* stars */
        int xs[7] = { 0, 260, 420, 640, 860, 1080, SCREEN_W }, ys[7] = { SCREEN_H, 500, 580, 400, 560, 480, SCREEN_H };
        gfx_poly(xs, ys, 7, alpha(k->d2, 200));                                    /* the mountain */
        gfx_tri(580, 444, 640, 400, 690, 450, (Color){ 240, 240, 255, 34 });       /* its snowy top, faint */
        break;
    }
    case FAM_UNDERTALE:
        gfx_rect(0, 0, SCREEN_W, SCREEN_H, k->bg);
        break;
    case FAM_BLOONS:
        vgradient(0, BOTTOM_Y, k->bg, k->bg2);
        gfx_rect(0, BOTTOM_Y - 40, SCREEN_W, SCREEN_H - BOTTOM_Y + 40, k->d1);
        for (int x = 0; x < SCREEN_W; x += 26) gfx_tri(x, BOTTOM_Y - 40, x + 13, BOTTOM_Y - 58, x + 26, BOTTOM_Y - 40, k->d1);
        spots(9, 6, 26, 50, (Color){ 255, 255, 255, 140 }, TOPBAR_H, 360);
        break;
    case FAM_POKEMON:
        vgradient(0, SCREEN_H, k->bg, k->bg2);
        gfx_tri(SCREEN_W, TOPBAR_H, SCREEN_W, SCREEN_H, SCREEN_W - 520, SCREEN_H, (Color){ 255, 255, 255, 18 });
        break;
    }
    if (k->panel_page) {   /* light content on one big panel */
        int top = TOPBAR_H + 8, h = BOTTOM_Y - top - 8;
        gfx_rrect(40 + 6, top + 6, SCREEN_W - 80, h, k->radius, (Color){ 0, 0, 0, 50 });   /* shadow */
        gfx_rrect(40, top, SCREEN_W - 80, h, k->radius, k->fam == FAM_PAPER ? k->panel : alpha(k->panel, 245));
    }
}

/* ---------- title bar ---------- */

static int title_text(const char *title, int x, int y, int maxw, Color c, int align)
{
    return gfx_text_fit(FONT_TITLE, title ? title : "", x, y, maxw, c, align);
}

void skin_topbar(const char *title, const char *subtitle)
{
    const Skin *k = s_skin;
    if (!k) return;
    int th = gfx_font_height(FONT_TITLE), nh = gfx_font_height(FONT_NORMAL);
    int ty = (TOPBAR_H - th) / 2, sy = (TOPBAR_H - nh) / 2;
    Color sub = k->dim;
    switch (k->fam) {
    case FAM_ODYSSEY:
    case FAM_TOMO:
    case FAM_BLOONS:
    case FAM_WONDER:
    case FAM_MIITOPIA:
    case FAM_LUIGI:
        gfx_rect(0, 0, SCREEN_W, TOPBAR_H, k->band);
        if (k->fam == FAM_ODYSSEY) gfx_rect(0, TOPBAR_H - 6, SCREEN_W, 6, k->d1);
        if (k->fam == FAM_TOMO || k->fam == FAM_BLOONS || k->fam == FAM_MIITOPIA)
            gfx_rect(0, TOPBAR_H - 4, SCREEN_W, 4, (Color){ 0, 0, 0, 40 });
        title_text(title, 72, ty, subtitle ? 700 : 1100, k->bandtext, ALIGN_LEFT);
        sub = alpha(k->bandtext, 210);
        break;
    case FAM_SPLAT:
    case FAM_KART:
    case FAM_SMASH: {
        int w = gfx_text_width(FONT_TITLE, title ? title : "") + 110;
        if (w > 760) w = 760;
        slant_box(-40, 10, w + 40, TOPBAR_H - 20, 34, k->band);
        title_text(title, 50, ty, w - 90, k->bandtext, ALIGN_LEFT);
        gfx_hline(30, TOPBAR_H, SCREEN_W - 60, k->line);
        break;
    }
    case FAM_ZELDA:
    case FAM_HK: {
        /* centred title between thin lines, with small diamonds */
        int w = gfx_text_width(FONT_TITLE, title ? title : "");
        if (w > 700) w = 700;
        int cx = SCREEN_W / 2, my = TOPBAR_H / 2;
        title_text(title, cx, ty, 700, k->text, ALIGN_CENTER);
        gfx_hline(60, my, cx - w / 2 - 100, k->line);
        gfx_hline(cx + w / 2 + 40, my, SCREEN_W - 60 - (cx + w / 2 + 40), k->line);
        diamond(cx - w / 2 - 26, my, 6, k->accent);
        diamond(cx + w / 2 + 26, my, 6, k->accent);
        gfx_hline(30, TOPBAR_H, SCREEN_W - 60, k->line);
        gfx_hline(30, TOPBAR_H + 3, SCREEN_W - 60, alpha(k->line, 90));
        if (subtitle) gfx_text_fit(FONT_SMALL, subtitle, SCREEN_W - 40, 6, 380, sub, ALIGN_RIGHT);
        subtitle = NULL;
        break;
    }
    case FAM_ACNH: {
        /* the title in a speech bubble */
        int w = gfx_text_width(FONT_TITLE, title ? title : "") + 70;
        if (w > 760) w = 760;
        gfx_rrect(40, 10, w, TOPBAR_H - 22, (TOPBAR_H - 22) / 2, k->band);
        gfx_tri(90, TOPBAR_H - 14, 120, TOPBAR_H - 14, 96, TOPBAR_H - 2, k->band);
        title_text(title, 75, ty - 4, w - 70, k->bandtext, ALIGN_LEFT);
        break;
    }
    case FAM_PAPER: {
        /* a red paper strip with a folded corner */
        int w = gfx_text_width(FONT_TITLE, title ? title : "") + 90;
        if (w > 760) w = 760;
        gfx_rect(26, 16, w, TOPBAR_H - 26, (Color){ 0, 0, 0, 50 });
        gfx_rect(20, 10, w, TOPBAR_H - 26, k->band);
        gfx_tri(20 + w - 22, 10, 20 + w, 10, 20 + w, 32, k->bg);
        gfx_tri(20 + w - 22, 10, 20 + w - 22, 32, 20 + w, 32, (Color){ 160, 30, 24, 255 });
        title_text(title, 50, ty - 4, w - 70, k->bandtext, ALIGN_LEFT);
        sub = k->text;
        break;
    }
    case FAM_CELESTE:
        title_text(title, 72, ty, subtitle ? 700 : 1100, k->text, ALIGN_LEFT);
        gfx_rect(72, TOPBAR_H - 12, 120, 4, k->accent);
        break;
    case FAM_UNDERTALE:
        title_text(title, 72, ty, subtitle ? 700 : 1100, k->text, ALIGN_LEFT);
        gfx_rect(30, TOPBAR_H - 2, SCREEN_W - 60, 4, k->text);
        break;
    case FAM_POKEMON:
        gfx_rect(0, 0, SCREEN_W, TOPBAR_H, k->band);
        gfx_rect(0, TOPBAR_H - 6, SCREEN_W, 6, k->d2);
        title_text(title, 72, ty, subtitle ? 700 : 1100, k->bandtext, ALIGN_LEFT);
        sub = alpha(k->bandtext, 210);
        break;
    }
    if (subtitle) gfx_text_fit(FONT_NORMAL, subtitle, SCREEN_W - 72, sy, 420, sub, ALIGN_RIGHT);
}

/* ---------- panels, hints bar, selection, tiles ---------- */

void skin_panel(int x, int y, int w, int h)
{
    const Skin *k = s_skin;
    if (!k) { gfx_rrect(x, y, w, h, 14, T.panel); return; }
    switch (k->fam) {
    case FAM_UNDERTALE:
        gfx_rect(x, y, w, h, k->panel);
        border(x, y, w, h, 6, k->line);
        break;
    case FAM_ZELDA:
    case FAM_HK:
        gfx_rect(x, y, w, h, alpha(k->bg2, 245));
        border(x, y, w, h, 1, k->line);
        border(x + 5, y + 5, w - 10, h - 10, 1, alpha(k->line, 110));
        break;
    case FAM_PAPER:
        gfx_rect(x + 8, y + 8, w, h, (Color){ 0, 0, 0, 60 });
        gfx_rect(x, y, w, h, k->panel);
        break;
    case FAM_SPLAT:
    case FAM_KART:
    case FAM_SMASH:
        gfx_rrect(x, y, w, h, k->radius, k->panel);
        gfx_rect(x, y, w, 6, k->band);
        break;
    default:
        gfx_rrect(x, y, w, h, k->radius > 14 ? k->radius : 14, k->panel);
        break;
    }
}

void skin_hints_bar(int left)
{
    const Skin *k = s_skin;
    if (!k) return;
    if (k->panel_page || k->fam == FAM_ACNH) {
        /* a rounded bar behind the button hints, from the first hint to the right edge */
        int x = left - 14;
        if (x < 20) x = 20;
        if (x > SCREEN_W - 200) x = SCREEN_W - 200;
        gfx_rrect(x, BOTTOM_Y + 8, SCREEN_W - 20 - x, SCREEN_H - BOTTOM_Y - 16,
                  (SCREEN_H - BOTTOM_Y - 16) / 2, alpha(k->panel, 240));
    } else if (k->fam == FAM_ZELDA || k->fam == FAM_HK) {
        gfx_hline(30, BOTTOM_Y, SCREEN_W - 60, k->line);
        gfx_hline(30, BOTTOM_Y - 3, SCREEN_W - 60, alpha(k->line, 90));
    } else if (k->fam == FAM_UNDERTALE) {
        gfx_rect(30, BOTTOM_Y - 2, SCREEN_W - 60, 4, k->text);
    } else {
        gfx_hline(30, BOTTOM_Y, SCREEN_W - 60, k->line);
    }
}

static void brackets(int x, int y, int w, int h, int len, int t, Color c)
{
    gfx_rect(x, y, len, t, c);              gfx_rect(x, y, t, len, c);
    gfx_rect(x + w - len, y, len, t, c);    gfx_rect(x + w - t, y, t, len, c);
    gfx_rect(x, y + h - t, len, t, c);      gfx_rect(x, y + h - len, t, len, c);
    gfx_rect(x + w - len, y + h - t, len, t, c); gfx_rect(x + w - t, y + h - len, t, len, c);
}

void skin_select(int x, int y, int w, int h, int r)
{
    const Skin *k = s_skin;
    int sel = k ? k->sel : SKIN_SEL_OUTLINE;
    switch (sel) {
    case SKIN_SEL_BRACKETS:
        gfx_rect(x, y, w, h, alpha(k->selfill, 230));
        border(x, y, w, h, 1, alpha(k->accent, 150));
        brackets(x - 3, y - 3, w + 6, h + 6, h < 60 ? h / 3 : 20, 4, k->accent);
        break;
    case SKIN_SEL_HEART:
        /* Undertale: nothing behind; the heart and yellow text show the pick */
        if (h > 80) border(x, y, w, h, 4, k->accent);
        break;
    case SKIN_SEL_PILL: {
        int rr = r > h / 2 ? h / 2 : r;
        gfx_rrect_outline(x, y, w, h, rr, 3, k->accent, k->selfill);
        break;
    }
    case SKIN_SEL_SLANT: {
        int lean = h < 90 ? 18 : 10;
        slant_box(x - 4, y - 4, w + 8, h + 8, lean, k->accent);
        slant_box(x + 2, y + 2, w - 4, h - 4, lean, k->selfill);
        break;
    }
    default:
        gfx_rrect_outline(x, y, w, h, r, 4, T.accent, T.sel_fill);
        break;
    }
}

void skin_cursor(int x, int cy)
{
    if (s_skin && s_skin->sel == SKIN_SEL_HEART) heart(x + 14, cy, 12, s_skin->d1);
}

void skin_tile(int x, int y, int w, int h, int r, bool round)
{
    const Skin *k = s_skin;
    if (!k) { gfx_rrect(x, y, w, h, r, T.panel); return; }
    switch (k->fam) {
    case FAM_ZELDA:
    case FAM_HK:
        if (round) { gfx_circle(x + w / 2, y + h / 2, w / 2 - 2, k->line); gfx_circle(x + w / 2, y + h / 2, w / 2 - 4, k->panel); }
        else { gfx_rect(x, y, w, h, k->panel); border(x, y, w, h, 1, alpha(k->line, 160)); }
        break;
    case FAM_UNDERTALE:
        gfx_rect(x, y, w, h, k->panel);
        border(x, y, w, h, 3, k->line);
        break;
    case FAM_ACNH:
        gfx_circle(x + w / 2, y + h / 2, (w < h ? w : h) / 2 - 2, k->d1);   /* the pocket's round spaces */
        break;
    default:
        gfx_rrect(x, y, w, h, round ? w / 2 : r, k->panel_page ? k->bg2 : k->panel);
        break;
    }
}

/* ---------- page tabs ---------- */

/* Tab strip geometry: L badge, tabs, R badge. */
#define TAB_Y   (TOPBAR_H + 8)
#define TAB_H   (SKIN_TABS_H - 14)
#define TAB_X0  100
#define TAB_X1  (SCREEN_W - 100)

static bool arrows_style(void)
{
    int f = s_skin ? s_skin->fam : -1;
    return f == FAM_ODYSSEY || f == FAM_ZELDA || f == FAM_HK || f == FAM_CELESTE || f == FAM_LUIGI;
}

void skin_tabs_draw(const char *const *names, int n, int cur)
{
    const Skin *k = s_skin;
    if (!k || n <= 0 || cur < 0 || cur >= n) return;
    int cy = TAB_Y + TAB_H / 2;
    if (n > 1) {
        gfx_button_badge(BTN_L, 40, cy, 34);
        gfx_button_badge(BTN_R, SCREEN_W - 74, cy, 34);
    }
    int fh = gfx_font_height(FONT_NORMAL), lh = gfx_font_height(FONT_LARGE);
    if (arrows_style()) {
        /* the page name in the middle, its neighbours to the sides, dots for where you are */
        int cx = SCREEN_W / 2;
        int cw = gfx_text_width(FONT_LARGE, names[cur]);
        if (cw > 520 || cw < 0) cw = 520;
        /* each neighbour gets the room between its button and the middle name, and is shortened to fit */
        int side = cx - cw / 2 - 28 - (TAB_X0 + 20);
        if (side > 300) side = 300;
        if (n > 1 && side >= 60) {
            const char *p = names[(cur + n - 1) % n], *q = names[(cur + 1) % n];
            if (n == 2) { p = cur == 1 ? names[0] : NULL; q = cur == 0 ? names[1] : NULL; }  /* no name twice */
            if (p) gfx_text_fit(FONT_NORMAL, p, TAB_X0 + 20, cy - fh / 2, side, k->dim, ALIGN_LEFT);
            if (q) gfx_text_fit(FONT_NORMAL, q, TAB_X1 - 20, cy - fh / 2, side, k->dim, ALIGN_RIGHT);
        }
        gfx_text_fit(FONT_LARGE, names[cur], cx, cy - lh / 2 - 4, 520, k->accent, ALIGN_CENTER);
        if (n > 1 && n <= 16) {
            int dx = cx - (n - 1) * 9;
            for (int i = 0; i < n; i++) gfx_circle(dx + i * 18, TAB_Y + TAB_H + 2, i == cur ? 4 : 3, i == cur ? k->accent : k->dim);
        }
        if (k->fam == FAM_ODYSSEY && n > 1) {
            /* big arrows at the screen's sides, like the game's left and right pages */
            int my = (TOPBAR_H + BOTTOM_Y) / 2 + 20;
            gfx_tri(10, my, 30, my - 26, 30, my + 26, k->accent);
            gfx_tri(SCREEN_W - 10, my, SCREEN_W - 30, my - 26, SCREEN_W - 30, my + 26, k->accent);
        }
        return;
    }
    int w = (TAB_X1 - TAB_X0) / n;
    for (int i = 0; i < n; i++) {
        int x = TAB_X0 + i * w;
        bool on = i == cur;
        Color tc = on ? (k->panel_page || k->fam == FAM_ACNH ? k->text : k->bandtext) : k->dim;
        switch (k->fam) {
        case FAM_SPLAT:
        case FAM_KART:
        case FAM_SMASH:
            slant_box(x + 4, TAB_Y, w - 8, TAB_H, 14, on ? k->band : alpha(k->panel, 220));
            break;
        case FAM_POKEMON:
            gfx_rrect(x + 4, TAB_Y, w - 8, TAB_H + 14, 14, on ? k->panel : alpha(k->band, 120));
            tc = on ? k->text : (Color){ 255, 255, 255, 220 };
            break;
        case FAM_UNDERTALE:
            if (on) border(x + 4, TAB_Y, w - 8, TAB_H, 3, k->accent);
            tc = on ? k->accent : k->text;
            break;
        default:
            gfx_rrect(x + 4, TAB_Y, w - 8, TAB_H, TAB_H / 2, on ? k->accent : alpha(k->panel, 200));
            tc = on ? (is_light(k->accent) ? (Color){ 30, 30, 30, 255 } : (Color){ 255, 255, 255, 255 }) : k->dim;
            if (!on && k->panel_page) tc = k->text;
            break;
        }
        gfx_text_fit(FONT_NORMAL, names[i], x + w / 2, cy - fh / 2, w - 30, tc, ALIGN_CENTER);
    }
}

int skin_tabs_hit(const char *const *names, int n, int cur, int x, int y)
{
    (void)names;
    if (!s_skin || n <= 0) return SKIN_TAB_NONE;
    if (s_skin->fam == FAM_ODYSSEY && n > 1 && y > TOPBAR_H + SKIN_TABS_H && y < BOTTOM_Y) {
        if (x < 40) return SKIN_TAB_PREV;
        if (x >= SCREEN_W - 40) return SKIN_TAB_NEXT;
    }
    if (y < TAB_Y - 6 || y >= TAB_Y + TAB_H + 10) return SKIN_TAB_NONE;
    if (x < TAB_X0) return SKIN_TAB_PREV;
    if (x >= TAB_X1) return SKIN_TAB_NEXT;
    if (arrows_style()) {
        if (x < SCREEN_W / 2 - 260) return SKIN_TAB_PREV;
        if (x >= SCREEN_W / 2 + 260) return SKIN_TAB_NEXT;
        return cur;
    }
    int w = (TAB_X1 - TAB_X0) / n;
    if (w <= 0) return SKIN_TAB_NONE;
    int i = (x - TAB_X0) / w;
    return i >= 0 && i < n ? i : SKIN_TAB_NONE;
}

/* ---------- a phone of apps (Animal Crossing) ---------- */

#define PH_W     560
#define PH_X     ((SCREEN_W - PH_W) / 2)
#define PH_Y     (TOPBAR_H + 4)
#define PH_H     (BOTTOM_Y - PH_Y - 6)
#define APP_COLS 3
#define APP_S    112
#define APP_GX   ((PH_W - 60 - APP_COLS * APP_S) / (APP_COLS - 1))
#define APP_GY   58
#define APP_X0   (PH_X + 30)
#define APP_Y0   (PH_Y + 118)

static const Color APP_COLORS[] = {
    { 246, 176, 60, 255 }, { 90, 190, 230, 255 }, { 120, 200, 110, 255 }, { 240, 120, 130, 255 },
    { 170, 130, 220, 255 }, { 60, 190, 170, 255 },
};

static SDL_Rect app_rect(int i)
{
    return (SDL_Rect){ APP_X0 + (i % APP_COLS) * (APP_S + APP_GX), APP_Y0 + (i / APP_COLS) * (APP_S + APP_GY), APP_S, APP_S };
}

int skin_apps(const char *title, const char *subtitle, const UiItem *items, int count, int start)
{
    static const Hint hints[] = { { BTN_A, "Open" }, { BTN_B, "Back" } };
    int sel = start >= 0 && start < count ? start : 0;
    while (!g_quit) {
        Input in;
        if (!ui_begin(&in)) break;
        ui_hints_input(hints, 2, &in);
        int result = -1;
        if (count > 0) {
            if ((in.down & BTN_RIGHT) && sel + 1 < count && sel % APP_COLS + 1 < APP_COLS) sel++;
            if ((in.down & BTN_LEFT) && sel % APP_COLS > 0) sel--;
            if ((in.down & BTN_DOWN) && sel + APP_COLS < count) sel += APP_COLS;
            if ((in.down & BTN_UP) && sel - APP_COLS >= 0) sel -= APP_COLS;
            if (in.down & BTN_A) result = sel;
            if (in.tap)
                for (int i = 0; i < count; i++) {
                    SDL_Rect r = app_rect(i);
                    r.h += 50;
                    if (ui_in_rect(in.tap_x, in.tap_y, r)) { sel = i; result = i; break; }
                }
        }
        if (in.down & BTN_B) result = UI_BACK;
        if (in.down & BTN_PLUS) { result = UI_EXIT; g_quit = true; }
        bool done = result != -1 || (in.down & BTN_B);

        ui_topbar(title, subtitle);
        /* the phone */
        gfx_rrect(PH_X + 8, PH_Y + 10, PH_W, PH_H, 56, (Color){ 0, 0, 0, 40 });
        gfx_rrect(PH_X, PH_Y, PH_W, PH_H, 56, (Color){ 255, 250, 236, 255 });
        gfx_rrect(PH_X + 14, PH_Y + 14, PH_W - 28, PH_H - 28, 44, (Color){ 252, 236, 190, 255 });
        gfx_rrect(PH_X + PH_W / 2 - 50, PH_Y + 24, 100, 10, 5, (Color){ 226, 208, 160, 255 });
        {   /* the phone's clock, like the top of the game's phone */
            char clock[16] = "";
            time_t now = time(NULL);
            struct tm tmv;
            if (now != (time_t)-1 && localtime_r(&now, &tmv)) strftime(clock, sizeof(clock), "%H:%M", &tmv);
            gfx_text(FONT_TITLE, clock, PH_X + PH_W / 2, PH_Y + 46, (Color){ 120, 98, 60, 255 }, ALIGN_CENTER);
        }
        int fh = gfx_font_height(FONT_SMALL);
        for (int i = 0; i < count; i++) {
            SDL_Rect r = app_rect(i);
            if (r.y + r.h + 40 > PH_Y + PH_H) break;
            Color c = APP_COLORS[i % (int)(sizeof(APP_COLORS) / sizeof(*APP_COLORS))];
            if (i == sel) gfx_rrect(r.x - 7, r.y - 7, r.w + 14, r.h + 14, 34, T.sel_fill);
            gfx_rrect(r.x, r.y, r.w, r.h, 30, c);
            UiItem it = items[i];
            if (it.icon < 0) it.icon = UI_ICON_LETTER;
            if (it.icon == UI_ICON_LETTER) {
                const char *l = it.label ? it.label : "";
                char letter[5] = { 0 };
                size_t n = l[0] ? 1 : 0;
                while (n && n < 4 && l[n] && ((unsigned char)l[n] & 0xC0) == 0x80) n++;
                memcpy(letter, l, n);
                gfx_text(FONT_TITLE, letter, r.x + r.w / 2, r.y + (r.h - gfx_font_height(FONT_TITLE)) / 2,
                         (Color){ 255, 255, 255, 255 }, ALIGN_CENTER);
            } else {
                ui_draw_icon(&it, r.x + 16, r.y + 16, r.w - 32);
            }
            gfx_text_fit(FONT_SMALL, it.label ? it.label : "", r.x + r.w / 2, r.y + r.h + 8, r.w + APP_GX - 8,
                         i == sel ? T.accent : T.text, ALIGN_CENTER);
            if (it.value)
                gfx_text_fit(FONT_SMALL, it.value, r.x + r.w / 2, r.y + r.h + 10 + fh, r.w + APP_GX - 8, T.text_dim, ALIGN_CENTER);
        }
        ui_hints_draw(hints, 2);
        ui_end();
        if (done) return result;
    }
    return UI_EXIT;
}
