#pragma once
/* SHA-256 (FIPS 180-4), for the hash at the end of Pokemon Switch saves. */
#include "common.h"

typedef struct {
    u32 h[8];
    u64 len;     /* bytes hashed so far */
    u8 buf[64];
    size_t used;
} Sha256;

void sha256_init(Sha256 *s);
void sha256_update(Sha256 *s, const void *data, size_t n);
void sha256_final(Sha256 *s, u8 out[32]);
