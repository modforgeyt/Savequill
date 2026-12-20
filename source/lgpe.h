#pragma once
/* Pokemon: Let's Go, Pikachu! and Let's Go, Eevee! (savedata.bin, 1 MB, 21 blocks each with a CRC-16).
 * Layout from PKHeX (SAV7b, SaveBlockAccessor7b, PlayerBag7b, Misc7b). */
#include "games.h"

extern const GameMod MOD_LGPE;

#define LGPE_SIZE 0x100000u

typedef struct { u16 id; const char *name; } LgpeItem;
extern const LgpeItem LGPE_ITEMS[];
extern const int LGPE_NITEMS;
/* The items each pouch can hold, key items left out. */
extern const u16 LGPE_MED[], LGPE_TM[], LGPE_CANDY[], LGPE_POWER[], LGPE_BALL[], LGPE_BATTLE[], LGPE_GENERAL[];
extern const int LGPE_NMED, LGPE_NTM, LGPE_NCANDY, LGPE_NPOWER, LGPE_NBALL, LGPE_NBATTLE, LGPE_NGENERAL;

/* CRC-16 (reflected 0xA001, starting at 0, no final XOR), as the game checks each block. */
u16  lgpe_crc16(const u8 *p, size_t n);
/* Writes every block's CRC-16 into the block table. */
void lgpe_fix(u8 *b, size_t size);
