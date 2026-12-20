#pragma once
/* Favourite games: shown first on the home screen and in the saves list. Kept by title ID (for
 * every user) in <app folder>/favourites.txt, one per line. */
#include "saves.h"

#define FAV_FILE "favourites.txt"
#define FAV_MAX  64

void favs_load(void);
bool favs_has(u64 app_id);
/* Adds or removes one. Returns 0, or -1 if it couldn't be saved (nothing changes then). */
int  favs_toggle(u64 app_id);
/* Puts the indexes of favourite games first, keeping the order within each part. */
void favs_order(const SaveEntry *s, int *idx, int n);
