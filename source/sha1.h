#pragma once
/* SHA-1, only used to check downloads against the hashes GitHub lists for them (git blob ids). */
#include "common.h"

typedef struct {
    u32 h[5];
    u64 len;     /* bytes hashed so far */
    u8 buf[64];
    size_t used;
} Sha1;

void sha1_init(Sha1 *s);
void sha1_update(Sha1 *s, const void *data, size_t n);
void sha1_final(Sha1 *s, u8 out[20]);
/* Lower-case hex of a 20-byte hash into out (41 bytes). */
void sha1_hex(const u8 d[20], char out[41]);
