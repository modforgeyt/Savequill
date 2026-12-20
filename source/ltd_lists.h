#pragma once
/* Item lists for Tomodachi Life: Living the Dream (see ltd_lists.c, AGPL-3.0). */
#include "common.h"

/* An item kept at an index of an array in Player.sav, with how many colour slots it uses. */
typedef struct { const char *name; u16 index; u8 colors; } LtdIndexed;
/* An item with its own entries, named Player.<group>.<key>.State and so on. mystery: hash of a
 * switch the game turns on when the item is first seen, or 0. */
typedef struct { const char *key, *name; u32 mystery; } LtdKeyed;

extern const LtdIndexed LTD_FOODS[], LTD_CLOTHES[], LTD_SETS[];
extern const int LTD_FOODS_COUNT, LTD_CLOTHES_COUNT, LTD_SETS_COUNT;
extern const LtdKeyed LTD_TREASURES[], LTD_ROOMS[];
extern const int LTD_TREASURES_COUNT, LTD_ROOMS_COUNT;
