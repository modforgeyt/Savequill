#pragma once
/* Pokemon Sword/Shield, Scarlet/Violet and Legends: Arceus "main" saves (SwishCrypto). */
#include "games.h"
extern const GameMod MOD_PKMN;
/* Writes the hash at the end of a main save (the last 32 bytes) for the data before it. */
void pkmn_fix_hash(u8 *b, size_t size);
