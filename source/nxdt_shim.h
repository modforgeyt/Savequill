#pragma once
/* The few nxdumptool helpers that its save file reader (nxdt_save.c) uses, mapped onto Savequill's
 * own: types, size checks, SHA-256 and logging (which Savequill leaves out). */
#include "common.h"
#include "sha256.h"
#include "aes.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NXDT_ASSERT(name, size) _Static_assert(sizeof(name) == (size), "Bad size for " #name)
#ifndef NX_INLINE
#define NX_INLINE static inline
#endif
#ifndef SHA256_HASH_SIZE
#define SHA256_HASH_SIZE 0x20
#endif
#define LOG_MSG_ERROR(...) ((void)0)
#define LOG_MSG_DEBUG(...) ((void)0)
#define LOG_MSG_WARNING(...) ((void)0)
#define LOG_MSG_INFO(...) ((void)0)


#ifndef __SWITCH__
/* The PC build has no libnx: the same calls, on Savequill's own SHA-256 and AES. */
static inline void sha256CalculateHash(void *out, const void *data, size_t n)
{
    Sha256 s;
    sha256_init(&s);
    sha256_update(&s, data, n);
    sha256_final(&s, (u8 *)out);
}

static inline void hmacSha256CalculateMac(void *dst, const void *key, size_t key_size, const void *src, size_t src_size)
{
    u8 k[64] = { 0 }, pad[64];
    if (key_size > 64) sha256CalculateHash(k, key, key_size);
    else memcpy(k, key, key_size);
    Sha256 s;
    u8 inner[32];
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, src, src_size);
    sha256_final(&s, inner);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, inner, 32);
    sha256_final(&s, (u8 *)dst);
}

static inline void cmacAes128CalculateMac(void *dst, const void *key, const void *src, size_t size)
{
    aes128_cmac((const u8 *)key, (const u8 *)src, size, (u8 *)dst);
}
#endif
