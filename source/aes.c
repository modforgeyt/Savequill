#include "aes.h"
#include <string.h>

static const u8 SBOX[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16,
};

static u8 INV[256];
static bool inv_ready;

static void make_inv(void)
{
    if (inv_ready) return;
    for (int i = 0; i < 256; i++) INV[SBOX[i]] = (u8)i;
    inv_ready = true;
}

static u8 xt(u8 x) { return (u8)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }

static u8 mul(u8 a, u8 b)
{
    u8 r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = xt(a);
        b >>= 1;
    }
    return r;
}

void aes128_init(Aes128 *a, const u8 key[16])
{
    make_inv();
    memcpy(a->rk, key, 16);
    u8 rcon = 1;
    for (int i = 16; i < 176; i += 4) {
        u8 t[4] = { a->rk[i - 4], a->rk[i - 3], a->rk[i - 2], a->rk[i - 1] };
        if (i % 16 == 0) {
            u8 x = t[0];
            t[0] = (u8)(SBOX[t[1]] ^ rcon);
            t[1] = SBOX[t[2]];
            t[2] = SBOX[t[3]];
            t[3] = SBOX[x];
            rcon = xt(rcon);
        }
        for (int j = 0; j < 4; j++) a->rk[i + j] = (u8)(a->rk[i - 16 + j] ^ t[j]);
    }
}

/* State is column-major: s[4*c + r]. */
static void add_key(u8 s[16], const u8 *k) { for (int i = 0; i < 16; i++) s[i] ^= k[i]; }

static void shift_rows(u8 s[16], bool inv)
{
    u8 t[16];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            int from = inv ? (c - r + 4) % 4 : (c + r) % 4;
            t[4 * c + r] = s[4 * from + r];
        }
    memcpy(s, t, 16);
}

static void mix_columns(u8 s[16], bool inv)
{
    for (int c = 0; c < 4; c++) {
        u8 *p = s + 4 * c, a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
        if (!inv) {
            p[0] = (u8)(xt(a0) ^ xt(a1) ^ a1 ^ a2 ^ a3);
            p[1] = (u8)(a0 ^ xt(a1) ^ xt(a2) ^ a2 ^ a3);
            p[2] = (u8)(a0 ^ a1 ^ xt(a2) ^ xt(a3) ^ a3);
            p[3] = (u8)(xt(a0) ^ a0 ^ a1 ^ a2 ^ xt(a3));
        } else {
            p[0] = (u8)(mul(a0, 14) ^ mul(a1, 11) ^ mul(a2, 13) ^ mul(a3, 9));
            p[1] = (u8)(mul(a0, 9) ^ mul(a1, 14) ^ mul(a2, 11) ^ mul(a3, 13));
            p[2] = (u8)(mul(a0, 13) ^ mul(a1, 9) ^ mul(a2, 14) ^ mul(a3, 11));
            p[3] = (u8)(mul(a0, 11) ^ mul(a1, 13) ^ mul(a2, 9) ^ mul(a3, 14));
        }
    }
}

void aes128_encrypt_block(const Aes128 *a, const u8 in[16], u8 out[16])
{
    u8 s[16];
    memcpy(s, in, 16);
    add_key(s, a->rk);
    for (int r = 1; r <= 10; r++) {
        for (int i = 0; i < 16; i++) s[i] = SBOX[s[i]];
        shift_rows(s, false);
        if (r != 10) mix_columns(s, false);
        add_key(s, a->rk + 16 * r);
    }
    memcpy(out, s, 16);
}

void aes128_decrypt_block(const Aes128 *a, const u8 in[16], u8 out[16])
{
    u8 s[16];
    memcpy(s, in, 16);
    add_key(s, a->rk + 160);
    for (int r = 9; r >= 0; r--) {
        shift_rows(s, true);
        for (int i = 0; i < 16; i++) s[i] = INV[s[i]];
        add_key(s, a->rk + 16 * r);
        if (r != 0) mix_columns(s, true);
    }
    memcpy(out, s, 16);
}

void aes128_cbc_encrypt(const Aes128 *a, u8 iv[16], const u8 *in, u8 *out, size_t len)
{
    for (size_t off = 0; off + 16 <= len; off += 16) {
        u8 b[16];
        for (int i = 0; i < 16; i++) b[i] = (u8)(in[off + i] ^ iv[i]);
        aes128_encrypt_block(a, b, out + off);
        memcpy(iv, out + off, 16);
    }
}

void aes128_cbc_decrypt(const Aes128 *a, u8 iv[16], const u8 *in, u8 *out, size_t len)
{
    for (size_t off = 0; off + 16 <= len; off += 16) {
        u8 c[16], p[16];
        memcpy(c, in + off, 16);
        aes128_decrypt_block(a, c, p);
        for (int i = 0; i < 16; i++) out[off + i] = (u8)(p[i] ^ iv[i]);
        memcpy(iv, c, 16);
    }
}

static void dbl(u8 b[16])
{
    u8 carry = (u8)(b[0] >> 7);
    for (int i = 0; i < 15; i++) b[i] = (u8)((b[i] << 1) | (b[i + 1] >> 7));
    b[15] = (u8)((b[15] << 1) ^ (carry ? 0x87 : 0));
}

void aes128_cmac(const u8 key[16], const u8 *msg, size_t len, u8 mac[16])
{
    Aes128 a;
    aes128_init(&a, key);
    u8 k1[16] = { 0 }, k2[16], x[16] = { 0 };
    aes128_encrypt_block(&a, k1, k1);
    dbl(k1);
    memcpy(k2, k1, 16);
    dbl(k2);
    size_t n = len ? (len + 15) / 16 : 1;
    bool complete = len && len % 16 == 0;
    for (size_t i = 0; i + 1 < n; i++) {
        for (int j = 0; j < 16; j++) x[j] ^= msg[16 * i + j];
        aes128_encrypt_block(&a, x, x);
    }
    u8 last[16] = { 0 };
    size_t rest = len - 16 * (n - 1);
    if (rest) memcpy(last, msg + 16 * (n - 1), rest);
    if (!complete) last[rest] = 0x80;
    for (int j = 0; j < 16; j++) x[j] ^= (u8)(last[j] ^ (complete ? k1[j] : k2[j]));
    aes128_encrypt_block(&a, x, mac);
}

/* ---------- AES-256 (encryption only; CTR needs nothing else) ---------- */

void aes256_init(Aes256 *a, const u8 key[32])
{
    make_inv();
    memcpy(a->rk, key, 32);
    u8 rcon = 1;
    for (int i = 32; i < 240; i += 4) {
        u8 t[4] = { a->rk[i - 4], a->rk[i - 3], a->rk[i - 2], a->rk[i - 1] };
        if (i % 32 == 0) {
            u8 x = t[0];
            t[0] = (u8)(SBOX[t[1]] ^ rcon);
            t[1] = SBOX[t[2]];
            t[2] = SBOX[t[3]];
            t[3] = SBOX[x];
            rcon = xt(rcon);
        } else if (i % 32 == 16) {
            for (int j = 0; j < 4; j++) t[j] = SBOX[t[j]];
        }
        for (int j = 0; j < 4; j++) a->rk[i + j] = (u8)(a->rk[i - 32 + j] ^ t[j]);
    }
}

void aes256_encrypt_block(const Aes256 *a, const u8 in[16], u8 out[16])
{
    u8 s[16];
    memcpy(s, in, 16);
    add_key(s, a->rk);
    for (int r = 1; r <= 14; r++) {
        for (int i = 0; i < 16; i++) s[i] = SBOX[s[i]];
        shift_rows(s, false);
        if (r != 14) mix_columns(s, false);
        add_key(s, a->rk + 16 * r);
    }
    memcpy(out, s, 16);
}

void aes256_decrypt_block(const Aes256 *a, const u8 in[16], u8 out[16])
{
    u8 s[16];
    memcpy(s, in, 16);
    add_key(s, a->rk + 224);
    for (int r = 13; r >= 0; r--) {
        shift_rows(s, true);
        for (int i = 0; i < 16; i++) s[i] = INV[s[i]];
        add_key(s, a->rk + 16 * r);
        if (r != 0) mix_columns(s, true);
    }
    memcpy(out, s, 16);
}

void aes256_ctr(const u8 key[32], const u8 counter[16], const u8 *in, u8 *out, size_t len)
{
    Aes256 a;
    aes256_init(&a, key);
    u8 c[16], ks[16];
    memcpy(c, counter, 16);
    for (size_t off = 0; off < len; off += 16) {
        aes256_encrypt_block(&a, c, ks);
        size_t n = len - off < 16 ? len - off : 16;
        for (size_t i = 0; i < n; i++) out[off + i] = (u8)(in[off + i] ^ ks[i]);
        for (int i = 15; i >= 0 && ++c[i] == 0; i--) { }
    }
}
