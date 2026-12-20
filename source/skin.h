#pragma once
/* Per-game looks for the editors: colours, background, title bar, how the selection is shown, and how
 * you move between pages (left and right tabs like the game's pause menu, a phone of apps, or a
 * plain menu). Everything is drawn by the app; no game art or fonts are used. Off when the
 * "Game menus" setting is Simple. */
#include "gfx.h"
#include "ui.h"

enum { SKIN_NAV_MENU, SKIN_NAV_TABS, SKIN_NAV_APPS };
enum { SKIN_SEL_OUTLINE, SKIN_SEL_BRACKETS, SKIN_SEL_HEART, SKIN_SEL_PILL, SKIN_SEL_SLANT };

/* Tab hit results (skin_tabs_hit) */
#define SKIN_TAB_NONE (-1)
#define SKIN_TAB_PREV (-2)
#define SKIN_TAB_NEXT (-3)
/* The most apps the phone screen shows at once (3 across, 2 down). */
#define SKIN_APPS_MAX 6
#define SKIN_TABS_H   64      /* height of the tab strip under the title bar */

/* Starts the look for the editor called game (a GameMod title, or "Pokemon..." etc.). Nested calls
 * are counted; each must be matched by skin_leave. Does nothing for unknown games or when the
 * setting is off, but must still be matched. */
void skin_enter(const char *game);
void skin_leave(void);
bool skin_active(void);
int  skin_nav(void);       /* SKIN_NAV_* (SKIN_NAV_MENU when not active) */
int  skin_sel(void);       /* SKIN_SEL_* */
int  skin_radius(int normal);  /* corner radius for rows and tiles */
/* The skin's family name for tests and screenshots ("odyssey", "zelda", ...), or NULL. */
const char *skin_name(void);

/* Drawing hooks used by ui.c */
void skin_backdrop(void);
void skin_topbar(const char *title, const char *subtitle);
void skin_panel(int x, int y, int w, int h);           /* dialog and box background */
void skin_hints_bar(int left); /* behind the button hints; left: x of the first hint */
/* Draws the selection for a row or tile at x, y, w, h. */
void skin_select(int x, int y, int w, int h, int r);
/* Undertale's heart beside the picked row (centre y cy, left edge x). */
void skin_cursor(int x, int cy);
/* A plain (unselected) tile. */
void skin_tile(int x, int y, int w, int h, int r, bool round);

/* Page tabs under the title bar: names[0..n), cur is shown as picked. */
void skin_tabs_draw(const char *const *names, int n, int cur);
/* SKIN_TAB_PREV / NEXT / NONE, or the tab index under x, y. */
int  skin_tabs_hit(const char *const *names, int n, int cur, int x, int y);

/* A phone-style screen of app tiles (Animal Crossing's NookPhone). Returns the picked index or
 * UI_BACK / UI_EXIT, like ui_menu. */
int  skin_apps(const char *title, const char *subtitle, const UiItem *items, int count, int start);
