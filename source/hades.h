#pragma once
/* Hades (ProfileN.sav): the resources in the House of Hades. */
#include "games.h"
extern const GameMod MOD_HADES;
/* Adler-32, as the profile's checksum (of everything after the first 8 bytes). */
u32 hades_adler32(const u8 *p, size_t n);
