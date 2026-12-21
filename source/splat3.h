#pragma once
/* Splatoon 3 save.dat: decrypt, read and change a few values, then encrypt again.
 * The 32-value key table comes from the player's own copy of the game (its "main" file);
 * none of it is in this app. See splat3.c for the format and its sources. */
#include "common.h"
#include "games.h"
#include "s3items.h"

#define S3_TABLE_N 32

enum { S3_OK, S3_SHORT, S3_BAD_CHECK, S3_BAD_MAGIC, S3_BAD_DATA, S3_NOMEM };
const char *splat3_err(int e);

/* save.dat -> plaintext (malloc'd). Checks the checksum, which also proves the key table is
 * this game's, then the inner header and that the whole plaintext parses. */
int splat3_decode(const u32 table[S3_TABLE_N], const u8 *file, size_t n, u8 **plain, size_t *pn);
/* plaintext -> save.dat (malloc'd), with the given seed. */
int splat3_encode(const u32 table[S3_TABLE_N], u32 seed, const u8 *plain, size_t pn, u8 **out, size_t *outn);
/* splat3_encode, then decodes the result again and compares it with plain. */
int splat3_encode_checked(const u32 table[S3_TABLE_N], u32 seed, const u8 *plain, size_t pn, u8 **out, size_t *outn);

/* True if plain is "MS" 00 04, a version and MessagePack values that end exactly at pn. */
bool splat3_parse(const u8 *plain, size_t pn);
/* The game version in the plaintext header, as 0xMMmmpp. */
u32 splat3_version(const u8 *plain);

/* Finds the key table in the game's main file (an NSO, as dumped from the ExeFS). Only a
 * candidate: it's right only if it then decodes a save. Returns false with err set. */
bool splat3_table_from_main(const u8 *nso, size_t n, u32 table[S3_TABLE_N], char *err, size_t errsz);

/* The editor works on this, passed to MOD_SPLAT3 as (u8 *)&work, sizeof(work), because a
 * changed number can change the plaintext's size. plain is malloc'd and replaced on edits. */
typedef struct {
    u8 *plain;
    size_t pn;
    const S3Items *items; /* the game's item lists, for "Unlock items"; NULL if not set up */
    s64 now;              /* written as when new items were got (Unix time) */
} S3Work;
extern const GameMod MOD_SPLAT3;

/* Reads or sets an integer by its key names, e.g. {"Sdodr", "Inventory", "JemNumInner"}.
 * Only works when exactly one value in the save has that path. */
bool splat3_get(const u8 *plain, size_t pn, const char *const *path, int np, s64 *value);
bool splat3_set(S3Work *w, const char *const *path, int np, s64 value);

/* The ability enum text in the game's main file, for gear records. out gets a copy. */
bool splat3_abilities_from_main(const u8 *nso, size_t n, char *out, size_t outsz, char *err, size_t errsz);
/* The same two, from an image of main as it is in a running game's memory: off and size give the
 * code, read-only data and data segments within img, in that order. */
bool splat3_table_from_image(const u8 *img, size_t n, const u32 off[3], const u32 size[3], u32 table[S3_TABLE_N],
                             char *err, size_t errsz);
bool splat3_abilities_from_image(const u8 *img, size_t n, const u32 off[3], const u32 size[3], char *out, size_t outsz,
                                 char *err, size_t errsz);

/* Unlocking, the way Kalamar's unlock_all does it (checked in game by its authors): each new id
 * goes into the player's ownership map with a record made from an owned item's record, and,
 * for weapons, gear and emotes, into root 0's Customize map too (got now, "new" mark seen). */
enum { S3U_WEAPONS, S3U_GEAR, S3U_BANNERS, S3U_TITLES, S3U_EMOTES };
/* How many of the game's items of this kind the save doesn't have; -1 if its maps aren't found,
 * -2 for gear when a gear list is empty (new records are copied from an owned one). */
int splat3_unlock_missing(const S3Work *w, int what, const S3Items *it);
/* Adds them. Returns how many were added, or -1 with the save unchanged. */
int splat3_unlock(S3Work *w, int what, const S3Items *it, s64 now);
