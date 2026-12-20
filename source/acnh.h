#pragma once
/* Animal Crossing: New Horizons player files (VillagerN/personal.dat with personalHeader.dat). */
#include "games.h"

#define ACNH_HDR 0x300   /* personalHeader.dat */

typedef struct { u16 id; const char *name; } AcnhRecipe;
extern const AcnhRecipe ACNH_RECIPES[];
extern const int ACNH_RECIPE_COUNT;

/* The editor reads personalHeader.dat followed by personal.dat as one buffer, and build writes
 * personal.dat alone (the header doesn't change). */
extern const GameMod MOD_ACNH;

/* Decrypts or encrypts (the same thing) data with the key and counter kept in the header. */
void acnh_crypt(const u8 hdr[ACNH_HDR], u8 *data, size_t n);
u32  acnh_murmur3(const u8 *p, size_t n);
