#include "gfx.h"
#include "plat.h"
#include <SDL_ttf.h>
#include <SDL_image.h>
#include <SDL2_gfxPrimitives.h>
#include <stdlib.h>
#include <string.h>

Theme T;
SDL_Renderer *g_ren;

/* The system font in four sizes, then the Switch's button-icon font (NintendoExt) if it loaded. */
#define FONT_ICON  FONT_COUNT
#define FONT_SLOTS (FONT_COUNT + 1)
#define ICON_PX    28
static TTF_Font *s_fonts[FONT_SLOTS];
static const int s_font_px[FONT_COUNT] = { 20, 24, 30, 34 };

/* ---------- theme ---------- */

static Color rgb(u8 r, u8 g, u8 b) { return (Color){ r, g, b, 255 }; }

void gfx_set_theme(bool dark)
{
    if (dark) {
        T.bg = rgb(45, 45, 48);     T.panel = rgb(52, 53, 57);   T.line = rgb(90, 90, 96);
        T.text = rgb(255, 255, 255); T.text_dim = rgb(170, 172, 178);
        T.accent = rgb(0, 200, 230); T.sel_fill = rgb(34, 58, 66);
        T.danger = rgb(255, 92, 92); T.ok = rgb(90, 220, 130);
        T.button = rgb(80, 82, 88);  T.button_text = rgb(255, 255, 255);
    } else {
        T.bg = rgb(235, 235, 235);   T.panel = rgb(245, 245, 245); T.line = rgb(205, 205, 205);
        T.text = rgb(40, 40, 40);     T.text_dim = rgb(110, 110, 116);
        T.accent = rgb(0, 150, 200);  T.sel_fill = rgb(224, 244, 250);
        T.danger = rgb(214, 40, 40);  T.ok = rgb(20, 150, 70);
        T.button = rgb(70, 70, 76);   T.button_text = rgb(255, 255, 255);
    }
    T.overlay = (Color){ 0, 0, 0, 160 };
}

/* ---------- text cache ---------- */

#define CACHE_SIZE 768

typedef struct {
    u32 hash;
    int font;
    Color c;
    char *s;
    SDL_Texture *tex;
    int w, h;
    u32 used;
} CacheEntry;

static CacheEntry s_cache[CACHE_SIZE];
static u32 s_frame;

static u32 hash_text(int font, const char *s, Color c)
{
    u32 h = 2166136261u;
    for (; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    h = (h ^ (u32)font) * 16777619u;
    h = (h ^ ((u32)c.r << 24 | (u32)c.g << 16 | (u32)c.b << 8 | (u32)c.a)) * 16777619u;
    return h;
}

static CacheEntry *text_entry(int font, const char *s, Color c)
{
    if (!s || !*s || font < 0 || font >= FONT_SLOTS || !s_fonts[font]) return NULL;
    u32 h = hash_text(font, s, c);
    int victim = 0;
    for (int i = 0; i < CACHE_SIZE; i++) {
        CacheEntry *e = &s_cache[i];
        if (e->tex && e->hash == h && e->font == font && !memcmp(&e->c, &c, sizeof(c)) && !strcmp(e->s, s)) {
            e->used = s_frame;
            return e;
        }
        if (!s_cache[victim].tex) continue;               /* keep the empty slot we found */
        if (!e->tex || e->used < s_cache[victim].used) victim = i;
    }

    CacheEntry *e = &s_cache[victim];
    if (e->tex) {
        SDL_DestroyTexture(e->tex);
        free(e->s);
        memset(e, 0, sizeof(*e));
    }
    SDL_Surface *surf = TTF_RenderUTF8_Blended(s_fonts[font], s, (SDL_Color){ c.r, c.g, c.b, c.a });
    if (!surf) return NULL;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(g_ren, surf);
    int w = surf->w, hgt = surf->h;
    SDL_FreeSurface(surf);
    char *copy = strdup(s);
    if (!tex || !copy) {
        if (tex) SDL_DestroyTexture(tex);
        free(copy);
        return NULL;
    }
    *e = (CacheEntry){ h, font, c, copy, tex, w, hgt, s_frame };
    return e;
}

void gfx_frame_tick(void) { s_frame++; }

/* ---------- images ---------- */

#define IMG_CACHE 64
static struct { int id; SDL_Texture *tex; } s_imgs[IMG_CACHE];
#define BAD_MAX 256
static int s_bad[BAD_MAX], s_bad_n;
static int s_img_next;

static bool img_bad(int id)
{
    for (int i = 0; i < s_bad_n; i++)
        if (s_bad[i] == id) return true;   /* didn't decode before: don't try every frame */
    return false;
}

static void img_mark_bad(int id)
{
    if (s_bad_n < BAD_MAX) s_bad[s_bad_n++] = id;
}

static SDL_Texture *img_cached(int id)
{
    for (int i = 0; i < IMG_CACHE; i++)
        if (s_imgs[i].tex && s_imgs[i].id == id) return s_imgs[i].tex;
    return NULL;
}

static void img_store(int id, SDL_Texture *tex)
{
    SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);   /* smooth when drawn bigger or smaller */
    int slot = s_img_next++ % IMG_CACHE;
    if (s_imgs[slot].tex) SDL_DestroyTexture(s_imgs[slot].tex);
    s_imgs[slot].id = id;
    s_imgs[slot].tex = tex;
}

/* Draws tex inside the box, keeping its shape (centred). */
static void img_draw(SDL_Texture *tex, int x, int y, int w, int h)
{
    int tw = w, th = h;
    if (SDL_QueryTexture(tex, NULL, NULL, &tw, &th) != 0 || tw <= 0 || th <= 0) { tw = w; th = h; }
    int dw = w, dh = h;
    if ((long long)tw * h > (long long)th * w) dh = (int)((long long)th * w / tw);
    else dw = (int)((long long)tw * h / th);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    SDL_Rect dst = { x + (w - dw) / 2, y + (h - dh) / 2, dw, dh };
    SDL_RenderCopy(g_ren, tex, NULL, &dst);
}

bool gfx_image(int id, const u8 *data, size_t size, int x, int y, int w, int h)
{
    if (id < 0 || !data || size == 0 || size > 0x80000 || img_bad(id)) return false;
    SDL_Texture *tex = img_cached(id);
    if (!tex) {
        SDL_RWops *rw = SDL_RWFromConstMem(data, (int)size);
        SDL_Surface *surf = rw ? IMG_Load_RW(rw, 1) : NULL;
        if (surf) {
            tex = SDL_CreateTextureFromSurface(g_ren, surf);
            SDL_FreeSurface(surf);
        }
        if (!tex) { img_mark_bad(id); return false; }
        img_store(id, tex);
    }
    img_draw(tex, x, y, w, h);
    return true;
}

bool gfx_image_cached(int id, int x, int y, int w, int h)
{
    SDL_Texture *tex = id >= 0 ? img_cached(id) : NULL;
    if (tex) img_draw(tex, x, y, w, h);
    return tex != NULL;
}

bool gfx_image_rgba(int id, const u8 *rgba, int iw, int ih, int x, int y, int w, int h)
{
    if (id < 0 || img_bad(id)) return false;
    SDL_Texture *tex = img_cached(id);
    if (!tex) {
        if (!rgba || iw < 1 || ih < 1 || iw > 4096 || ih > 4096) return false;
        SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom((void *)rgba, iw, ih, 32, iw * 4, SDL_PIXELFORMAT_RGBA32);
        if (surf) {
            tex = SDL_CreateTextureFromSurface(g_ren, surf);   /* copies the pixels */
            SDL_FreeSurface(surf);
        }
        if (!tex) { img_mark_bad(id); return false; }
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        img_store(id, tex);
    }
    img_draw(tex, x, y, w, h);
    return true;
}

bool gfx_mask_draw(int id, int x, int y, Color c)
{
    SDL_Texture *tex = id >= 0 ? img_cached(id) : NULL;
    if (!tex) return false;
    int tw = 0, th = 0;
    if (SDL_QueryTexture(tex, NULL, NULL, &tw, &th) != 0 || tw <= 0 || th <= 0) return false;
    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);
    SDL_Rect dst = { x, y, tw, th };
    SDL_RenderCopy(g_ren, tex, NULL, &dst);
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, 255);
    return true;
}

bool gfx_mask_store(int id, const u8 *alpha, int w, int h)
{
    if (id < 0 || !alpha || w < 1 || h < 1 || w > 1024 || h > 1024 || img_bad(id)) return false;
    if (img_cached(id)) return true;
    size_t n = (size_t)w * (size_t)h;
    u8 *rgba = malloc(n * 4);
    if (!rgba) return false;
    for (size_t i = 0; i < n; i++) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255; rgba[i * 4 + 3] = alpha[i]; }
    SDL_Texture *tex = NULL;
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(rgba, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
    if (surf) {
        tex = SDL_CreateTextureFromSurface(g_ren, surf);   /* copies the pixels */
        SDL_FreeSurface(surf);
    }
    free(rgba);
    if (!tex) { img_mark_bad(id); return false; }
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    img_store(id, tex);
    return true;
}

void gfx_forget_images_from(int min_id)
{
    for (int i = 0; i < IMG_CACHE; i++)
        if (s_imgs[i].tex && s_imgs[i].id >= min_id) {
            SDL_DestroyTexture(s_imgs[i].tex);
            s_imgs[i].tex = NULL;
        }
    int k = 0;
    for (int i = 0; i < s_bad_n; i++)
        if (s_bad[i] < min_id) s_bad[k++] = s_bad[i];
    s_bad_n = k;
}

/* ---------- init ---------- */

bool gfx_init(SDL_Renderer *ren, const void *font, size_t font_size)
{
    g_ren = ren;
    gfx_set_theme(true);
    if (TTF_Init() != 0) return false;
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG);
    if (!font || font_size == 0 || font_size > 0x7FFFFFFF) return false;
    for (int i = 0; i < FONT_COUNT; i++) {
        SDL_RWops *rw = SDL_RWFromConstMem(font, (int)font_size);
        s_fonts[i] = rw ? TTF_OpenFontRW(rw, 1, s_font_px[i]) : NULL;
        if (!s_fonts[i]) return false;
    }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    return true;
}

bool gfx_init_icons(const void *font, size_t font_size)
{
    if (!font || font_size == 0 || font_size > 0x7FFFFFFF || s_fonts[FONT_ICON]) return false;
    SDL_RWops *rw = SDL_RWFromConstMem(font, (int)font_size);
    s_fonts[FONT_ICON] = rw ? TTF_OpenFontRW(rw, 1, ICON_PX) : NULL;
    return s_fonts[FONT_ICON] != NULL;
}

void gfx_exit(void)
{
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (s_cache[i].tex) SDL_DestroyTexture(s_cache[i].tex);
        free(s_cache[i].s);
    }
    memset(s_cache, 0, sizeof(s_cache));
    for (int i = 0; i < IMG_CACHE; i++)
        if (s_imgs[i].tex) SDL_DestroyTexture(s_imgs[i].tex);
    memset(s_imgs, 0, sizeof(s_imgs));
    for (int i = 0; i < FONT_SLOTS; i++) {
        if (s_fonts[i]) TTF_CloseFont(s_fonts[i]);
        s_fonts[i] = NULL;
    }
    IMG_Quit();
    TTF_Quit();
}

/* ---------- drawing ---------- */

int gfx_font_height(int font)
{
    return (font >= 0 && font < FONT_COUNT && s_fonts[font]) ? TTF_FontHeight(s_fonts[font]) : 0;
}

int gfx_text_width(int font, const char *s)
{
    int w = 0;
    if (s && *s && font >= 0 && font < FONT_COUNT && s_fonts[font]) TTF_SizeUTF8(s_fonts[font], s, &w, NULL);
    return w;
}

int gfx_text(int font, const char *s, int x, int y, Color c, int align)
{
    CacheEntry *e = text_entry(font, s, c);
    if (!e) return 0;
    if (align == ALIGN_CENTER) x -= e->w / 2;
    else if (align == ALIGN_RIGHT) x -= e->w;
    SDL_Rect dst = { x, y, e->w, e->h };
    SDL_RenderCopy(g_ren, e->tex, NULL, &dst);
    return e->w;
}

int gfx_text_fit(int font, const char *s, int x, int y, int max_w, Color c, int align)
{
    if (!s) return 0;
    if (max_w <= 0 || gfx_text_width(font, s) <= max_w) return gfx_text(font, s, x, y, c, align);

    char buf[512];
    size_t len = strlen(s);
    if (len > sizeof(buf) - 4) len = sizeof(buf) - 4;
    /* Shorten until "text..." fits, cutting only at UTF-8 character starts. */
    while (len > 0) {
        len--;
        while (len > 0 && ((u8)s[len] & 0xC0) == 0x80) len--;
        memcpy(buf, s, len);
        memcpy(buf + len, "...", 4);
        if (gfx_text_width(font, buf) <= max_w) break;
    }
    if (len == 0) snprintf(buf, sizeof(buf), "...");
    return gfx_text(font, buf, x, y, c, align);
}

/* A word wider than the box (like a long path): returns how many bytes of it fit,
 * cut at a character boundary, after a '/' when there is one. Always at least one character. */
static size_t split_word(int font, const char *w, size_t len, int max_w)
{
    char buf[512];
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    size_t lo = 0, hi = len; /* lo bytes fit */
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        while (mid > lo && ((unsigned char)w[mid] & 0xC0) == 0x80) mid--; /* character start */
        if (mid == lo) {
            /* step forward one whole character */
            mid = lo + 1;
            while (mid < len && ((unsigned char)w[mid] & 0xC0) == 0x80) mid++;
            if (mid > hi) break;
        }
        memcpy(buf, w, mid);
        buf[mid] = '\0';
        if (gfx_text_width(font, buf) <= max_w) lo = mid;
        else hi = mid - 1;
    }
    if (lo == 0) {
        lo = 1;
        while (lo < len && ((unsigned char)w[lo] & 0xC0) == 0x80) lo++;
        return lo;
    }
    for (size_t i = lo; i > lo / 2; i--)
        if (w[i - 1] == '/') return i;
    return lo;
}

/* max_lines < 0: no limit. Otherwise at most max_lines lines are used, and when text is
 * left over the last line shows as much of it as fits, ending in "...". */
static int wrap_impl(int font, const char *s, int x, int y, int max_w, Color c, bool draw, int max_lines)
{
    if (!s || max_lines == 0) return 0;
    int line_h = gfx_font_height(font) + 4;
    int used = 0, lines = 0;
    char line[512];
    const char *p = s;

    while (*p) {
        /* Take one paragraph line (up to '\n'). */
        const char *nl = strchr(p, '\n');
        size_t plen = nl ? (size_t)(nl - p) : strlen(p);
        size_t pos = 0;
        if (plen == 0) {
            if (max_lines > 0 && lines >= max_lines) return used;
            used += line_h;
            lines++;
        }
        while (pos < plen) {
            if (max_lines > 0 && lines == max_lines - 1) {
                /* Last allowed line: the rest of the text on one line, cut with "...". */
                char rest[512];
                size_t n = 0;
                for (const char *q = p + pos; *q && n < sizeof(rest) - 1; q++) rest[n++] = *q == '\n' ? ' ' : *q;
                rest[n] = '\0';
                if (draw) gfx_text_fit(font, rest, x, y + used, max_w, c, ALIGN_LEFT);
                return used + line_h;
            }
            size_t best = 0;
            /* Grow the line word by word while it fits. */
            for (size_t i = pos; i <= plen; i++) {
                if (i != plen && p[i] != ' ') continue;
                size_t n = i - pos;
                if (n >= sizeof(line)) break;
                memcpy(line, p + pos, n);
                line[n] = '\0';
                if (gfx_text_width(font, line) > max_w) {
                    if (best == 0) best = split_word(font, p + pos, n, max_w);
                    break;
                }
                best = n;
            }
            if (best == 0) best = (plen - pos < sizeof(line) - 1) ? plen - pos : sizeof(line) - 1;
            memcpy(line, p + pos, best);
            line[best] = '\0';
            if (draw) gfx_text(font, line, x, y + used, c, ALIGN_LEFT);
            used += line_h;
            lines++;
            pos += best;
            while (pos < plen && p[pos] == ' ') pos++;
        }
        p += plen;
        if (*p == '\n') p++;
    }
    return used;
}

int gfx_text_wrap(int font, const char *s, int x, int y, int max_w, Color c, bool draw)
{
    return wrap_impl(font, s, x, y, max_w, c, draw, -1);
}

int gfx_text_wrap_lines(int font, const char *s, int x, int y, int max_w, Color c, int max_lines)
{
    return wrap_impl(font, s, x, y, max_w, c, true, max_lines);
}

void gfx_rect(int x, int y, int w, int h, Color c)
{
    /* SDL2_gfx changes the blend mode, so set it every time. */
    SDL_SetRenderDrawBlendMode(g_ren, c.a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
    SDL_Rect r = { x, y, w, h };
    SDL_RenderFillRect(g_ren, &r);
}

void gfx_rrect(int x, int y, int w, int h, int r, Color c)
{
    if (w <= 0 || h <= 0) return;
    /* SDL2_gfx leaves gaps when the radius is half the size or more. */
    if (r * 2 >= w) r = w / 2 - 1;
    if (r * 2 >= h) r = h / 2 - 1;
    if (r < 1) { gfx_rect(x, y, w, h, c); return; }
    roundedBoxRGBA(g_ren, (Sint16)x, (Sint16)y, (Sint16)(x + w - 1), (Sint16)(y + h - 1), (Sint16)r, c.r, c.g, c.b, c.a);
}

void gfx_rrect_outline(int x, int y, int w, int h, int r, int thick, Color outer, Color inner)
{
    gfx_rrect(x, y, w, h, r, outer);
    gfx_rrect(x + thick, y + thick, w - 2 * thick, h - 2 * thick, r > thick ? r - thick : 0, inner);
}

void gfx_circle(int x, int y, int r, Color c)
{
    filledCircleRGBA(g_ren, (Sint16)x, (Sint16)y, (Sint16)r, c.r, c.g, c.b, c.a);
    aacircleRGBA(g_ren, (Sint16)x, (Sint16)y, (Sint16)r, c.r, c.g, c.b, c.a);
}

void gfx_tri(int x1, int y1, int x2, int y2, int x3, int y3, Color c)
{
    filledTrigonRGBA(g_ren, (Sint16)x1, (Sint16)y1, (Sint16)x2, (Sint16)y2, (Sint16)x3, (Sint16)y3, c.r, c.g, c.b, c.a);
}

void gfx_poly(const int *xs, const int *ys, int n, Color c)
{
    if (!xs || !ys || n < 3 || n > 16) return;
    Sint16 vx[16], vy[16];
    for (int i = 0; i < n; i++) { vx[i] = (Sint16)xs[i]; vy[i] = (Sint16)ys[i]; }
    filledPolygonRGBA(g_ren, vx, vy, n, c.r, c.g, c.b, c.a);
}

void gfx_hline(int x, int y, int w, Color c) { gfx_rect(x, y, w, 1, c); }

/* The Switch's own button icons from its NintendoExt font, as Nintendo's menus show them
 * (code points as used by switchbrew's nx-hbmenu). */
static const char *button_icon(u32 btn, u16 *cp)
{
    switch (btn) {
        case BTN_A: *cp = 0xE0E0; return "\xEE\x83\xA0";
        case BTN_B: *cp = 0xE0E1; return "\xEE\x83\xA1";
        case BTN_X: *cp = 0xE0E2; return "\xEE\x83\xA2";
        case BTN_Y: *cp = 0xE0E3; return "\xEE\x83\xA3";
        case BTN_PLUS: *cp = 0xE0EF; return "\xEE\x83\xAF";
        case BTN_MINUS: *cp = 0xE0F0; return "\xEE\x83\xB0";
    }
    return NULL;
}

int gfx_button_badge(u32 btn, int x, int cy, int size)
{
    u16 cp = 0;
    const char *icon = s_fonts[FONT_ICON] ? button_icon(btn, &cp) : NULL;
    if (icon && TTF_GlyphIsProvided(s_fonts[FONT_ICON], cp)) {
        CacheEntry *e = text_entry(FONT_ICON, icon, T.text);
        if (e) {
            SDL_Rect dst = { x + (size - e->w) / 2, cy - e->h / 2, e->w, e->h };
            SDL_RenderCopy(g_ren, e->tex, NULL, &dst);
            return size > e->w ? size : e->w;
        }
    }
    const char *label = "?";
    switch (btn) {
        case BTN_A: label = "A"; break;       case BTN_B: label = "B"; break;
        case BTN_X: label = "X"; break;       case BTN_Y: label = "Y"; break;
        case BTN_L: label = "L"; break;       case BTN_R: label = "R"; break;
        case BTN_ZL: label = "ZL"; break;     case BTN_ZR: label = "ZR"; break;
        case BTN_PLUS: label = "+"; break;    case BTN_MINUS: label = "-"; break;
    }
    Color fill = T.button;
    int fh = gfx_font_height(FONT_SMALL);
    int tw = gfx_text_width(FONT_SMALL, label);
    int w = size;
    if (tw + 12 > w) w = tw + 16; /* pill shape for two-letter buttons */
    if (w == size) gfx_circle(x + size / 2, cy, size / 2, fill);
    else gfx_rrect(x, cy - size / 2, w, size, size / 2, fill);
    gfx_text(FONT_SMALL, label, x + w / 2, cy - fh / 2, T.button_text, ALIGN_CENTER);
    return w;
}
