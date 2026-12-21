#pragma once
#include "games.h"
#include "hexedit.h"

/* Named editors for coins, items and stats. path is the save file inside the mounted save. */
void collect_smo(EditCtx *ctx, const char *path, const char *name);
void collect_mk8(EditCtx *ctx, const char *path);
/* Games with the shared group screen (games.h). name is shown under the title. */
void collect_game(EditCtx *ctx, const char *path, const char *name, const GameMod *m);
/* Splatoon 2 save.dat: decrypts and checks the signature first, signs again when saving. */
void collect_splat2(EditCtx *ctx, const char *path, const char *ban_warning);
/* Splatoon 3 save.dat: needs the key table, read once from the game's own main file on the SD
 * card and kept in <app folder>/splatoon3/key_table.bin. Checks the checksum before editing. */
void collect_splat3(EditCtx *ctx, const char *path, const char *ban_warning);
/* When Splatoon 3 is running (the app was opened over it from the Album), reads the save's key from
 * the game's memory and keeps it for the next time the save is opened, then tells the player to close
 * the game. False (and nothing shown) when Splatoon 3 isn't running. */
bool collect_splat3_running(void);
/* Bloons TD 5: a DGDATA profile (Profile.save on PC and Android). Opens only if its checksum and
 * contents check out, and fixes the checksum when saving. */
void collect_btd5(EditCtx *ctx, const char *path, const char *name);
