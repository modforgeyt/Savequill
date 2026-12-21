#pragma once
/* Splatoon 2 save.dat codec and named fields.
 * Ported to C from effective-spoon (github.com/3096/effective-spoon, fork khang06/effective-spoon,
 * GPL-3.0) by 3096 and khang06. Layout: 0x10 header (version, dev version, CRC32 of the body),
 * AES-128-CBC body that versions 4, 7 and 8 also shuffle in blocks, and a 0x30 footer
 * (IV, key seed, AES-CMAC of the decoded body). */
#include "fields.h"

#define S2_HEADER 0x10
#define S2_FOOTER 0x30
#define S2_EDIT_VERSION 8 /* the last save version, used since game update 4.3.1 */

enum { S2_OK = 0, S2_BAD_SIZE, S2_BAD_VERSION, S2_BAD_MAC, S2_NO_MEM, S2_BAD_ROUNDTRIP };
const char *splat2_err(int e);

/* Decrypts and checks the signature. *out gets header + body (malloc'd). */
int splat2_decode(const u8 *file, size_t size, u8 **out, size_t *out_size);
/* Fixes the body CRC in plain, then encrypts and signs it. rnd is 32 random bytes:
 * the new IV and key seed. *out gets the whole file (malloc'd). */
int splat2_encode(u8 *plain, size_t plain_size, const u8 rnd[32], u8 **out, size_t *out_size);
/* Encodes, then decodes the result and checks it gives back plain exactly. */
int splat2_encode_checked(u8 *plain, size_t plain_size, const u8 rnd[32], u8 **out, size_t *out_size);
void splat2_fix_crc(u8 *plain, size_t plain_size);

enum { S2_MAIN, S2_CHUNKS, S2_TICKETS, S2_HERO, S2_GROUPS };
/* Named fields need the last save version. */
bool splat2_editable(const u8 *plain, size_t plain_size);
const char *splat2_group_name(int g);
int  splat2_fields(const u8 *plain, size_t size, int g, Field **out);
void splat2_apply(u8 *plain, size_t size, int g, const Field *f, int n);
