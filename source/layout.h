#pragma once
/* Which item pages are shown as a grid, and what kind, so each editor looks like the game's own
 * menu. Pages that the game itself shows as a list (numbers, stats, money, on/off settings,
 * missions) stay lists. */

/* UI_SHAPE_* for this page of this game, or -1 for a list. game is the editor's title
 * ("Tears of the Kingdom"), page the page's title ("Materials"). */
int layout_shape(const char *game, const char *page);
