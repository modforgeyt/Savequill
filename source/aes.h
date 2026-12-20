#pragma once
/* Small portable AES (FIPS-197): AES-128 with CBC (SP 800-38A) and CMAC (RFC 4493) for
 * Splatoon 2 saves, AES-256 with CTR (SP 800-38A) for Splatoon 3 saves, and AES-256 ECB blocks for Hollow Knight. Not constant-time, which doesn't
 * matter here: the keys come from the save file itself. */
#include "common.h"

typedef struct { u8 rk[176]; } Aes128;

void aes128_init(Aes128 *a, const u8 key[16]);
void aes128_encrypt_block(const Aes128 *a, const u8 in[16], u8 out[16]);
void aes128_decrypt_block(const Aes128 *a, const u8 in[16], u8 out[16]);
/* len must be a multiple of 16. in and out may be the same buffer. iv is updated. */
void aes128_cbc_encrypt(const Aes128 *a, u8 iv[16], const u8 *in, u8 *out, size_t len);
void aes128_cbc_decrypt(const Aes128 *a, u8 iv[16], const u8 *in, u8 *out, size_t len);
void aes128_cmac(const u8 key[16], const u8 *msg, size_t len, u8 mac[16]);

typedef struct { u8 rk[240]; } Aes256;

void aes256_init(Aes256 *a, const u8 key[32]);
void aes256_encrypt_block(const Aes256 *a, const u8 in[16], u8 out[16]);
void aes256_decrypt_block(const Aes256 *a, const u8 in[16], u8 out[16]);
/* CTR mode with a 128-bit big-endian counter. Encrypts and decrypts. in and out may be the same. */
void aes256_ctr(const u8 key[32], const u8 counter[16], const u8 *in, u8 *out, size_t len);
