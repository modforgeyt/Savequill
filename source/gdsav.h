#pragma once
/* Nintendo "gamedata" .sav files, used by Tears of the Kingdom (progress.sav) and
 * Tomodachi Life: Living the Dream (Player.sav and others). Layout, as documented by
 * alexislours/ltd-save-editor (AGPL-3.0) and marcrobledo/savegame-editors (MIT):
 *   0x00 magic 04 03 02 01, 0x04 version, 0x08 offset where the entry table ends.
 *   From 0x20: pairs of u32 (hash, slot). hash 0 sets the type of the entries after it.
 *   Bool, Int, Float, Enum and UInt keep their value in the slot; other types keep an offset
 *   to their data. Arrays start with a u32 count. Hashes are murmur3_x86_32 of the field's
 *   path with seed 0. There's no checksum. This code is written from that description. */
#include "common.h"

enum {
    GD_BOOL = 0, GD_INT = 2, GD_INT_ARRAY = 3, GD_FLOAT = 4, GD_ENUM = 6, GD_ENUM_ARRAY = 7,
    GD_STRING64_ARRAY = 17, GD_UINT = 20, GD_TYPES = 33
};

typedef struct { int type; size_t slot; } GdEntry; /* slot: file offset of the 4-byte slot */

/* Checks the header. */
bool gd_check(const u8 *b, size_t size);
u32  gd_hash(const char *path);
/* MurmurHash3_x86_32 of n bytes with a seed. gd_hash is this over the string with seed 0. */
u32  murmur3_32(const void *data, size_t n, u32 seed);
/* Finds a field by hash. Returns false if it isn't there. */
bool gd_find(const u8 *b, size_t size, u32 hash, GdEntry *out);
u32  gd_u32(const u8 *b, size_t off);
void gd_set_u32(u8 *b, size_t off, u32 v);
/* For an array entry: the file offset of element 0 and the element count, checked to fit. */
bool gd_array(const u8 *b, size_t size, const GdEntry *e, size_t elem_size, size_t *first, u32 *count);
