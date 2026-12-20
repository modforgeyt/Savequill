#pragma once
/* Editors for games that save plain JSON text: Cuphead, Enter the Gungeon, Slay the Spire and Moonlighter. */
#include "games.h"

extern const GameMod MOD_CUPHEAD, MOD_ETG, MOD_STS, MOD_MOONLIGHTER;
extern const char *const ETG_FLAGS[];
extern const int ETG_NFLAGS;

/* Cuphead's slot files are always this size: the JSON text, then zero bytes. */
#define CUP_FILE_SIZE 65536u
