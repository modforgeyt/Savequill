#pragma once
#include "common.h"
#include <SDL.h>

#define SCREEN_W 1280
#define SCREEN_H 720

typedef struct { u8 r, g, b, a; } Color;

typedef struct {
    Color bg, panel, line, text, text_dim, accent, sel_fill, danger, ok, button, button_text, overlay;
} Theme;

enum { FONT_SMALL, FONT_NORMAL, FONT_LARGE, FONT_TITLE, FONT_COUNT };
enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };

extern Theme T;
extern SDL_Renderer *g_ren;

bool gfx_init(SDL_Renderer *ren, const void *font, size_t font_size);
/* Optional: the Switch's button-icon font. Without it, buttons are drawn as letters in circles. */
bool gfx_init_icons(const void *font, size_t font_size);
void gfx_exit(void);
void gfx_set_theme(bool dark);
void gfx_frame_tick(void); /* ages the text cache */

int  gfx_font_height(int font);
int  gfx_text_width(int font, const char *s);
/* Draws text with its top at y. Returns its width. */
int  gfx_text(int font, const char *s, int x, int y, Color c, int align);
/* Like gfx_text, but cuts the text with "..." to fit max_w. */
int  gfx_text_fit(int font, const char *s, int x, int y, int max_w, Color c, int align);
/* Word-wrapped text. Returns the height used. Pass draw=false to only measure. */
int  gfx_text_wrap(int font, const char *s, int x, int y, int max_w, Color c, bool draw);
/* Like gfx_text_wrap (always draws), but uses at most max_lines lines; leftover text ends in "...". */
int  gfx_text_wrap_lines(int font, const char *s, int x, int y, int max_w, Color c, int max_lines);

void gfx_rect(int x, int y, int w, int h, Color c);
void gfx_rrect(int x, int y, int w, int h, int r, Color c);
void gfx_rrect_outline(int x, int y, int w, int h, int r, int thick, Color outer, Color inner);
void gfx_circle(int x, int y, int r, Color c);
/* Filled triangle, and a filled polygon of up to 16 points. */
void gfx_tri(int x1, int y1, int x2, int y2, int x3, int y3, Color c);
void gfx_poly(const int *xs, const int *ys, int n, Color c);
void gfx_hline(int x, int y, int w, Color c);
/* A round controller-button badge (A, B, X, Y, L, R, ZL, ZR, +, -). Returns its width. */
int  gfx_button_badge(u32 btn, int x, int cy, int size);
/* Draws an image texture made from JPEG/PNG bytes, cached by id. Returns false if it can't. */
bool gfx_image(int id, const u8 *data, size_t size, int x, int y, int w, int h);
/* Drops cached pictures with id >= min_id (their numbers are about to mean other pictures). */
void gfx_forget_images_from(int min_id);
/* Draws picture id if it is already made (fitted into the box), else returns false. */
bool gfx_image_cached(int id, int x, int y, int w, int h);
/* Makes picture id from RGBA pixels (once) and draws it fitted into the box. */
bool gfx_image_rgba(int id, const u8 *rgba, int iw, int ih, int x, int y, int w, int h);
/* Masks: white pictures drawn tinted with c at their own size, top-left at x,y. gfx_mask_store makes
 * one from 0..255 coverage (once); gfx_mask_draw returns false while it isn't made yet. */
bool gfx_mask_store(int id, const u8 *alpha, int w, int h);
bool gfx_mask_draw(int id, int x, int y, Color c);
