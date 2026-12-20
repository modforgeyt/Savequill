#pragma once
#include "gfx.h"
#include "plat.h"

#define TOPBAR_H   88
#define BOTTOM_Y   648
#define SIDEBAR_W  410
#define ROW_H      76
#define CONTENT_X  440
#define CONTENT_W  (SCREEN_W - CONTENT_X - 40)

#define UI_BACK (-1)
#define UI_EXIT (-2)
#define UI_ICON_LETTER (-2)
#define UI_GRID_X (-3)   /* ui_grid: X was pressed */

extern bool g_quit;

typedef struct {
    u32 down, held;        /* BTN_* newly pressed (with auto-repeat on the D-pad) / held */
    u32 fresh;             /* BTN_* pressed this frame, not counting auto-repeat */
    bool tap;              /* a short touch ended this frame */
    int tap_x, tap_y;
    bool touching;         /* finger on screen */
    int start_x, start_y;  /* where the current touch began */
    int drag_dy;           /* vertical drag movement this frame */
    int drag_dx;           /* sideways drag movement this frame */
} Input;

typedef struct { u32 btn; const char *label; } Hint;

enum { TONE_DIM, TONE_ACCENT, TONE_DANGER, TONE_OK };

typedef struct {
    const char *label;
    const char *value;  /* right-hand text, may be NULL */
    int tone;           /* colour of value */
    int icon;           /* saves_icon() index, -1 for none, UI_ICON_LETTER for a letter tile */
} UiItem;

typedef struct {
    int sel;
    float scroll;
} UiList;

typedef struct {
    int sel;
    float scroll;
    bool reveal;    /* scroll the selected tile into view on the next update */
    int shape;      /* UI_SHAPE_* */
} UiGrid;

/* Grid looks. GAMES: big tiles with the name under (game icons). CARDS: smaller tiles with the name
 * under (shop or collection pages). SLOTS: square inventory slots with the amount in the corner and
 * the selected item's name in a strip below (Zelda-style). CHARMS: round slots, the same strip. */
enum { UI_SHAPE_GAMES, UI_SHAPE_CARDS, UI_SHAPE_SLOTS, UI_SHAPE_CHARMS, UI_SHAPE_COUNT };

typedef void (*PanelFn)(void *ctx, SDL_Rect area);

bool ui_init(SDL_Renderer *ren, SDL_Texture *frame, SDL_Texture *backdrop);
/* Starts a frame: reads input and clears the screen. Returns false when the app must close. */
bool ui_begin(Input *in);
/* Starts a modal frame: the last normal screen is drawn dimmed behind. */
bool ui_begin_modal(Input *in);
void ui_end(void);

void ui_topbar(const char *title, const char *subtitle);
void ui_hints_input(const Hint *h, int n, Input *in); /* turns taps on hints into presses */
void ui_hints_draw(const Hint *h, int n);

/* List widget. Returns the activated row (A or tap), or -1. */
int  ui_list_update(UiList *l, int count, SDL_Rect area, Input *in, bool focused);
void ui_list_draw(const UiList *l, const UiItem *items, int count, SDL_Rect area, bool focused);
bool ui_in_rect(int x, int y, SDL_Rect r);

/* Full-screen list page. panel (may be NULL) draws the left side. Returns row, UI_BACK or UI_EXIT. */
int  ui_menu(const char *title, const char *subtitle, const UiItem *items, int count, int start,
             PanelFn panel, void *ctx);

/* Dialog with up to 3 buttons. Returns the button index, or -1 for B / close. */
/* A game icon (or a letter tile) at x, y, size by size pixels. */
void ui_draw_icon(const UiItem *it, int x, int y, int size);
/* A grid of icon tiles in area (from ui_grid_area), like ui_list_update / ui_list_draw. */
SDL_Rect ui_grid_area(int shape);
/* Moves grids down by px (room for page tabs under the title bar); 0 to undo. */
void ui_set_top_extra(int px);
int  ui_top_extra(void);
int  ui_grid_cols(int shape);
int  ui_grid_update(UiGrid *g, int count, SDL_Rect area, Input *in);
void ui_grid_draw(const UiGrid *g, const UiItem *items, int count, SDL_Rect area, const char *empty);
/* Full-screen grid of icon tiles (label under the icon, value under that). Returns the picked index,
 * UI_BACK, UI_EXIT, or UI_GRID_X when x_label is set and X is pressed. empty is shown when count is 0. */
int  ui_grid(const char *title, const char *subtitle, const UiItem *items, int count, int start,
             const char *x_label, const char *empty);
int  ui_dialog(const char *title, const char *body, const char *const *buttons, int nbuttons, int def);
void ui_message(const char *title, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
bool ui_confirm(const char *title, const char *yes, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
/* Shows a "working" box for one frame, before a long blocking step. */
void ui_busy(const char *msg);
/* One frame of a progress box with a bar (frac 0..1, or < 0 if unknown) and B to cancel.
 * Returns false when the user cancels or the app is closing. */
bool ui_progress(const char *msg, double frac);
bool ui_keyboard(const char *guide, const char *initial, char *out, size_t outsz);
/* Whether pressing B plays the back sound (the home screen turns it off: B does nothing there). */
void ui_back_sound(bool on);
