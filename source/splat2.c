// Splatoon 2 save codec. Ported from effective-spoon (GPL-3.0) by 3096 and khang06:
// github.com/3096/effective-spoon, github.com/khang06/effective-spoon (commit 5505ff3).
#include "splat2.h"
#include "aes.h"
#include "hexedit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sizes per save version. -1: version not supported. */
static const long ENC_SIZE[] = { 0x483B0, 0x483E0, 0x86840, 0x88D90, 0x88D90, 0x88D90, -1, 0x88D90, 0x88D90 };
static const long BODY_SIZE[] = { 0x483A0, 0x483A0, 0x86800, 0x88D50, 0x88D50, 0x88D50, -1, 0x88D50, 0x88D50 };
#define NVERS 9

static const u32 CRYPT_TAB1[64] = {
    0x476BC5E7, 0x76DF4A26, 0x2BD714E2, 0x632623A5,
    0xD36838ED, 0x7583042F, 0x32B3A6CE, 0x301180A2,
    0x63479874, 0xB0EEF148, 0x4144F37F, 0x717EDD13,
    0xA7C02D5F, 0xDF535C64, 0x1816AA04, 0xC3E911A8,
    0x07E6D14A, 0xFAE665ED, 0xE0A4AA9E, 0xB271F407,
    0xE57CCA4F, 0xD2CBFF86, 0x33AC5C1A, 0x10867E0A,
    0x42E43493, 0x8CCBC746, 0x1E82ECBC, 0xFDE23A9C,
    0x52A93E3D, 0x617A7898, 0x0753255C, 0xDFF1DEC9,
    0x310E0F37, 0x1C4BA740, 0x8E02AB06, 0xDDBE8580,
    0xC714785E, 0x0B24EB7B, 0xE6951F2F, 0x728EBF81,
    0xA10ABBBF, 0x47F5244F, 0xF96AD9DA, 0x8B8472CD,
    0xEE47B55B, 0xA1E97980, 0xF30B7FDA, 0xFD230EE1,
    0x7BF84A0E, 0x705A2AFC, 0x6685E6A1, 0x98AAB220,
    0x2B307047, 0x551804EB, 0x183A95BB, 0x4531F3E8,
    0xFDCB1756, 0xF0387032, 0x1F27AC7D, 0x5AD014E2,
    0x6508E3B3, 0xF13D7C92, 0xD7DA45D4, 0xA01D9485,
};

static const u32 CRYPT_TAB3[64] = {
    0xDFD0A132, 0x1537D7E5, 0xC8B0F6D5, 0x6C31FED3,
    0xB7A1221A, 0x9B9DC40C, 0x44315579, 0xF239E05A,
    0x87E4D9AF, 0x59EF5961, 0xF5AF2DC9, 0xD1521C02,
    0x68405262, 0x9864C589, 0x98F5F8BE, 0x0C90FE24,
    0x9B3FC02A, 0x31E4FD02, 0xEC747B2D, 0x5FC1C04E,
    0x80D6B732, 0x32BA6CB7, 0x961A5683, 0x33025098,
    0xD5676789, 0xAB622A5A, 0xF651F93A, 0x130D6D68,
    0xEFFEDA48, 0x24E2C2D3, 0xEA89C5DD, 0xF04AFA58,
    0x767D3A19, 0xBF67B888, 0x54218F00, 0x6F461AFF,
    0x9A216E37, 0x5861AAD0, 0x3B44CEAE, 0xCD6C9A42,
    0x0610ECD2, 0x2A894F76, 0x23D72BE9, 0x63FA2D93,
    0x2ADC8A10, 0xFB0E9F6A, 0x3BE0CE91, 0x80BB93A1,
    0xDB8D8FF3, 0x72E21DC7, 0x93B0C670, 0x2907C541,
    0x3DBF1C6D, 0x62D8924F, 0x3205E36F, 0x041C44D5,
    0xDACB2490, 0x01D905A9, 0x6C8C579B, 0xE3C54DC2,
    0xF4583808, 0x76459488, 0x1E5F7C61, 0x2876F360,
};

static const u32 CRYPT_TAB4[64] = {
    0x0B11FBD2, 0x6D17658A, 0x12975EE9, 0xAAAA885D,
    0x2EE139B1, 0xF80C32D2, 0x50C45B2C, 0xAED2D909,
    0x89D951D3, 0x10DA7898, 0x62B55C94, 0x5A97DB5A,
    0x19834E12, 0xDA5EEB02, 0x12C75D21, 0xF66E1928,
    0xF59E2A29, 0xD8B5C963, 0xF0B3A901, 0x76924966,
    0x7259EAFF, 0x04D1CB06, 0x6947913C, 0x8D7A3C0B,
    0x30C93149, 0xBACA45AD, 0xEF51EDB9, 0xB3970E3C,
    0xCAAD227E, 0x22A2F1AB, 0x42FEEC63, 0x4913ECEE,
    0xEA0E8960, 0xDF141223, 0x6A3C6056, 0xBC9E8563,
    0x22455E19, 0x5DBFD578, 0xD4083049, 0x9CF50236,
    0x94483227, 0x37FF21C3, 0xA2E0D50D, 0x963097D5,
    0x433C563E, 0x8D0396A3, 0x29EF72B3, 0x3B73C664,
    0x9A5FEA92, 0x0B78C1F4, 0x595050C2, 0xFCB5FD6A,
    0x99DB9314, 0x546196BA, 0x8F6C0AB4, 0xDC61E89E,
    0x99678335, 0xC1EB02E5, 0x2E3D89C6, 0xFDCBB187,
    0x5810FB20, 0xC17526ED, 0x03C4F4BC, 0xA3233ACA,
};

static const u32 CRYPT_TAB7[64] = {
    0x266715A6, 0x89D12790, 0x6A2FB118, 0x781CE44A,
    0x66C804CA, 0x66254224, 0x71959889, 0xEE341C45,
    0xC8FCBB1D, 0x8484F444, 0x5908658D, 0x17908CDD,
    0x3A99F961, 0x991C0CA2, 0x83223601, 0x1047B4DC,
    0xE5E01544, 0x9CE06C46, 0x0EE0D3E5, 0x232C67B1,
    0xC6831CA5, 0x599EDA6F, 0x51E95542, 0x11B8A121,
    0xCF00F187, 0x60E207AA, 0x7BBA0DB1, 0xAFDF1A4E,
    0x679B4AFB, 0x1734CEF5, 0xBC489E27, 0xEB12EE8A,
    0x5663AD81, 0xE79182DE, 0x1FD081AD, 0x63CA5A63,
    0x288EFC3E, 0x43620C83, 0xD82430AB, 0xE90C708E,
    0xB63C0E9D, 0xE5690ACD, 0x1C31DFA3, 0x963354AB,
    0xC02DE816, 0x6DBFADBC, 0xFFE1AB6F, 0xF37B2E34,
    0x5CB90515, 0xCCFB9173, 0x3EB3E150, 0x1493623C,
    0x80965C16, 0x90F6357E, 0x31EEFF51, 0xBEE3F9D2,
    0x8CA774F4, 0xADDBFDDB, 0xEB898B46, 0x4A05D28C,
    0xFDB20FEC, 0x8FF500A4, 0x288179A7, 0x4C745F89,
};

static const u32 *crypt_tab(u32 v)
{
    switch (v) {
        case 1: case 2: return CRYPT_TAB1;
        case 3: return CRYPT_TAB3;
        case 4: case 5: return CRYPT_TAB4;
        case 7: case 8: return CRYPT_TAB7;
        default: return NULL;
    }
}

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

const char *splat2_err(int e)
{
    switch (e) {
        case S2_OK: return "OK";
        case S2_BAD_SIZE: return "The file isn't the size a Splatoon 2 save.dat should be.";
        case S2_BAD_VERSION: return "This save version can't be decrypted.";
        case S2_BAD_MAC: return "The save's signature doesn't match after decrypting, so it may be damaged or from an unknown version.";
        case S2_NO_MEM: return "Out of memory.";
        case S2_BAD_ROUNDTRIP: return "The re-encrypted save didn't read back the same, so it wasn't written.";
        default: return "Unknown error.";
    }
}

/* ---------- sead random number generator (xorshift128) ---------- */

typedef struct { u32 s[4]; } Rng;

static void rng_seed(Rng *r, u32 seed)
{
    for (u32 i = 0; i < 4; i++) {
        r->s[i] = 0x6C078965u * (seed ^ (seed >> 30)) + i + 1;
        seed = r->s[i];
    }
}

static u32 rng_u32(Rng *r)
{
    u32 a = r->s[0] ^ (r->s[0] << 11), b = r->s[3];
    u32 c = a ^ (a >> 8) ^ b ^ (b >> 19);
    r->s[0] = r->s[1];
    r->s[1] = r->s[2];
    r->s[2] = r->s[3];
    r->s[3] = c;
    return c;
}

static u64 rng_u64(Rng *r)
{
    u32 a = r->s[1], b = r->s[0] ^ (r->s[0] << 11), c = r->s[3];
    r->s[0] = r->s[2];
    r->s[1] = c;
    u32 d = b ^ (b >> 8) ^ c;
    u32 e = d ^ (c >> 19);
    u32 f = a ^ (a << 11) ^ ((a ^ (a << 11)) >> 8) ^ e ^ (d >> 19);
    r->s[2] = e;
    r->s[3] = f;
    return (u64)f | ((u64)e << 32);
}

/* The table index comes from the first draw, the shift from the second. */
static void get_key(const u32 *tab, Rng *r, u8 key[16])
{
    for (int i = 0; i < 4; i++) {
        u32 k = 0;
        for (int j = 0; j < 4; j++) {
            u32 idx = rng_u32(r) >> 26;
            u32 sh = (rng_u32(r) >> 27) & 0x18;
            k = (k << 8) | ((tab[idx] >> sh) & 0xFF);
        }
        wr32(key + 4 * i, k);
    }
}

static void crypt(const u32 *tab, Rng *r, const u8 iv_in[16], const u8 *src, u8 *dst, size_t size, bool enc)
{
    u8 key[16], iv[16];
    Aes128 a;
    get_key(tab, r, key);
    memcpy(iv, iv_in, 16);
    aes128_init(&a, key);
    if (enc) aes128_cbc_encrypt(&a, iv, src, dst, size);
    else aes128_cbc_decrypt(&a, iv, src, dst, size);
}

/* ---------- block shuffle (versions 4, 7, 8) ---------- */

#define MAX_BLOCKS 64
typedef struct { size_t size, from, to; } Block; /* from: unshuffled offset, to: shuffled offset */

static int get_blocks(u32 v, size_t total, u32 seed, Block *out)
{
    Rng r;
    rng_seed(&r, seed);
    size_t min = total / 0x10, max = min * 2, cur = 0;
    size_t sizes[MAX_BLOCKS], offs[MAX_BLOCKS], idx[MAX_BLOCKS];
    int n = 0;
    if (min < 0x10) return -1;
    while (total - cur > min) {
        if (n >= MAX_BLOCKS - 1) return -1;
        if (max > total - cur) max = total - cur;
        u64 rnd = rng_u32(&r);
        size_t bs;
        if (v == 8) bs = (size_t)(((((u64)((max - min) & 0xFFFFFFF0) + 1) * rnd) >> 32) + (min & 0xFFFFFFF0)) & 0xFFFFFFF0;
        else bs = (size_t)((((u64)(max - min) + 1) * rnd) >> 32) + min;
        if (bs == 0) return -1;
        idx[n] = (size_t)n;
        sizes[n] = bs;
        offs[n] = cur;
        n++;
        cur += bs;
    }
    if (total > cur) {
        idx[n] = (size_t)n;
        sizes[n] = total - cur;
        offs[n] = cur;
        n++;
    }
    for (u64 rem = (u64)n; rem > 1; rem--) {
        size_t to = (size_t)(rem - 1);
        size_t from = (size_t)((rem * (u64)rng_u32(&r)) >> 32);
        size_t t = idx[from];
        idx[from] = idx[to];
        idx[to] = t;
    }
    size_t so = 0;
    for (int i = 0; i < n; i++) {
        out[i] = (Block){ sizes[idx[i]], offs[idx[i]], so };
        so += sizes[idx[i]];
    }
    return n;
}

static u32 rev32(u32 x)
{
    x = ((x << 1) & 0xAAAAAAAAu) | ((x >> 1) & 0x55555555u);
    x = ((x << 2) & 0xCCCCCCCCu) | ((x >> 2) & 0x33333333u);
    x = ((x << 4) & 0xF0F0F0F0u) | ((x >> 4) & 0x0F0F0F0Fu);
    x = ((x << 8) & 0xFF00FF00u) | ((x >> 8) & 0x00FF00FFu);
    return (x << 16) | (x >> 16);
}

/* decoded: the buffer holds the decrypted body (otherwise the encrypted one). */
static int shuffle(u32 v, u8 *body, size_t size, u32 crc, const u8 footer_iv[16], bool unshuffle, bool decoded)
{
    u32 seed = v == 8 ? (decoded ? ~rev32(crc) : rev32(crc)) : crc;
    Block b[MAX_BLOCKS];
    int n = get_blocks(v, size, seed, b);
    if (n <= 0) return S2_BAD_SIZE;
    for (int i = 0; i < n; i++)
        if (b[i].from + b[i].size > size || b[i].to + b[i].size > size || (v == 8 && b[i].size % 16)) return S2_BAD_SIZE;
    u8 *tmp = malloc(size);
    if (!tmp) return S2_NO_MEM;
    memcpy(tmp, body, size);
    const u32 *tab = crypt_tab(v);
    for (int i = 0; i < n; i++) {
        size_t src = unshuffle ? b[i].to : b[i].from, dst = unshuffle ? b[i].from : b[i].to;
        if (v == 8) {
            Rng r;
            rng_seed(&r, (u32)b[i].size);
            u8 iv[16];
            memcpy(iv, footer_iv, 16);
            u64 lo = rng_u64(&r), hi = rng_u64(&r);
            for (int j = 0; j < 8; j++) {
                iv[j] = (u8)(lo >> (8 * j));
                iv[8 + j] = (u8)(hi >> (8 * j));
            }
            crypt(tab, &r, iv, tmp + src, body + dst, b[i].size, !unshuffle);
        } else {
            memcpy(body + dst, tmp + src, b[i].size);
        }
    }
    free(tmp);
    return S2_OK;
}

static bool shuffles_encoded(u32 v) { return v == 4 || v == 7 || v == 8; }
static bool shuffles_decoded(u32 v) { return v == 7 || v == 8; }

/* ---------- decode / encode ---------- */

int splat2_decode(const u8 *file, size_t size, u8 **out, size_t *out_size)
{
    *out = NULL;
    *out_size = 0;
    if (!file || size < S2_HEADER + S2_FOOTER) return S2_BAD_SIZE;
    u32 v = rd32(file);
    if (v >= NVERS || !crypt_tab(v)) return S2_BAD_VERSION;
    if ((long)size != ENC_SIZE[v]) return S2_BAD_SIZE;
    size_t bsz = (size_t)BODY_SIZE[v];
    const u8 *foot = file + size - S2_FOOTER;
    u8 *enc = malloc(bsz), *plain = malloc(S2_HEADER + bsz);
    if (!enc || !plain) { free(enc); free(plain); return S2_NO_MEM; }
    memcpy(enc, file + S2_HEADER, bsz);
    memcpy(plain, file, S2_HEADER);
    u32 crc = rd32(file + 8);
    int err = S2_OK;
    if (shuffles_encoded(v)) err = shuffle(v, enc, bsz, crc, foot, true, false);
    Rng kr;
    for (int i = 0; i < 4; i++) kr.s[i] = rd32(foot + 16 + 4 * i);
    if (!err) {
        crypt(crypt_tab(v), &kr, foot, enc, plain + S2_HEADER, bsz, false);
        if (shuffles_decoded(v)) err = shuffle(v, plain + S2_HEADER, bsz, crc, foot, true, true);
    }
    if (!err) {
        u8 mk[16], mac[16];
        get_key(crypt_tab(v), &kr, mk);
        aes128_cmac(mk, plain + S2_HEADER, bsz, mac);
        if (memcmp(mac, foot + 32, 16)) err = S2_BAD_MAC;
    }
    free(enc);
    if (err) { free(plain); return err; }
    *out = plain;
    *out_size = S2_HEADER + bsz;
    return S2_OK;
}

void splat2_fix_crc(u8 *plain, size_t plain_size)
{
    if (plain_size > S2_HEADER) wr32(plain + 8, crc32_calc(plain + S2_HEADER, plain_size - S2_HEADER));
}

int splat2_encode(u8 *plain, size_t plain_size, const u8 rnd[32], u8 **out, size_t *out_size)
{
    *out = NULL;
    *out_size = 0;
    if (!plain || plain_size < S2_HEADER) return S2_BAD_SIZE;
    u32 v = rd32(plain);
    if (v >= NVERS || !crypt_tab(v)) return S2_BAD_VERSION;
    size_t bsz = (size_t)BODY_SIZE[v], fsz = (size_t)ENC_SIZE[v];
    if (plain_size != S2_HEADER + bsz) return S2_BAD_SIZE;
    splat2_fix_crc(plain, plain_size);
    u32 crc = rd32(plain + 8);
    u8 *file = malloc(fsz), *body = malloc(bsz);
    if (!file || !body) { free(file); free(body); return S2_NO_MEM; }
    memcpy(file, plain, S2_HEADER);
    u8 *foot = file + fsz - S2_FOOTER;
    memcpy(foot, rnd, 32);
    memset(foot + 32, 0, 16);
    memcpy(body, plain + S2_HEADER, bsz);
    Rng kr;
    for (int i = 0; i < 4; i++) kr.s[i] = rd32(foot + 16 + 4 * i);
    int err = S2_OK;
    if (shuffles_decoded(v)) err = shuffle(v, body, bsz, crc, foot, false, true);
    if (!err) {
        crypt(crypt_tab(v), &kr, foot, body, file + S2_HEADER, bsz, true);
        if (shuffles_encoded(v)) err = shuffle(v, file + S2_HEADER, bsz, crc, foot, false, false);
    }
    if (!err) {
        u8 mk[16];
        get_key(crypt_tab(v), &kr, mk);
        aes128_cmac(mk, plain + S2_HEADER, bsz, foot + 32);
    }
    free(body);
    if (err) { free(file); return err; }
    *out = file;
    *out_size = fsz;
    return S2_OK;
}

int splat2_encode_checked(u8 *plain, size_t plain_size, const u8 rnd[32], u8 **out, size_t *out_size)
{
    int err = splat2_encode(plain, plain_size, rnd, out, out_size);
    if (err) return err;
    u8 *back = NULL;
    size_t bsz = 0;
    err = splat2_decode(*out, *out_size, &back, &bsz);
    if (!err && (bsz != plain_size || memcmp(back, plain, plain_size))) err = S2_BAD_ROUNDTRIP;
    free(back);
    if (err) {
        free(*out);
        *out = NULL;
        *out_size = 0;
        return err == S2_NO_MEM ? err : S2_BAD_ROUNDTRIP;
    }
    return S2_OK;
}

/* ---------- named fields ---------- */
/* Offsets in the decoded file (header included), from effective-spoon's SaveDataCmn and
 * SaveDataVss structs and wiki.oatmealdome.me/Save. Ranks, rank points and gear are left out:
 * ranks change who you're matched with online, and wrong gear or weapon IDs can reset the save. */
#define OFF_MONEY  0x25788
#define OFF_SNAILS 0x2578C
#define OFF_CHUNKS 0x25048 /* 0x40 entries of { s32 ability id, u32 amount }; empty: { -1, 0 } */
#define NCHUNKS    0x40
#define OFF_TICKETS 0x25248 /* 0x40 entries of { s32 type, s32 ability id or -1, u32 amount }; empty: { -1, -1, 0 } */
#define NTICKETS   0x40
#define OFF_LEVEL  0x2B220 /* stored as level - 1 */
/* Hero Mode (SaveDataMsn at 0x3AD58): Power Eggs and Sardinium, from wiki.oatmealdome.me/Save. */
#define OFF_HERO_EGGS 0x3CBC4
#define OFF_HERO_SARD 0x3CBC8
#define MAX_HERO_EGGS 9999
#define MAX_HERO_SARD 99

#define MAX_MONEY  9999999
#define MAX_SNAILS 999
#define MAX_LEVEL  99
#define MAX_CHUNK  999
#define MAX_TICKET 99

/* The 14 abilities that can be sub abilities (the only ones with chunks and drinks), in the game's
 * internal order: the save's ids 0 to 13. Splatoon 3 keeps this order. Main Power Up took 13's place
 * (Cold-Blooded) in game update 4.3.0, before save version 8. */
#define NABIL 14
static const char *const ABIL[NABIL] = {
    "Ink Saver (Main)", "Ink Saver (Sub)", "Ink Recovery Up", "Run Speed Up", "Swim Speed Up",
    "Special Charge Up", "Special Saver", "Special Power Up", "Quick Respawn", "Quick Super Jump",
    "Sub Power Up", "Ink Resistance Up", "Bomb Defense Up DX", "Main Power Up",
};
/* Food tickets by type (wiki.oatmealdome.me/Save); 4 is a drink, which also names an ability. */
#define TICKET_DRINK 4
static const struct { s32 type; const char *name; } FOOD[] = {
    { 0, "Food ticket: +50% Exp" }, { 1, "Food ticket: +100% Exp" }, { 5, "Food ticket: +150% Exp" },
    { 2, "Food ticket: +50% Cash" }, { 3, "Food ticket: +100% Cash" }, { 6, "Food ticket: +150% Cash" },
};
#define NFOOD ((int)(sizeof(FOOD) / sizeof(FOOD[0])))

bool splat2_editable(const u8 *plain, size_t plain_size)
{
    return plain && plain_size == S2_HEADER + (size_t)BODY_SIZE[S2_EDIT_VERSION] && rd32(plain) == S2_EDIT_VERSION;
}

const char *splat2_group_name(int g)
{
    return g == S2_MAIN ? "Money, snails and level" : g == S2_CHUNKS ? "Ability chunks" : g == S2_TICKETS ? "Food and drink tickets" :
           g == S2_HERO ? "Hero Mode" : "?";
}

static void set_int(Field *f, const char *label, const char *id, s64 value, s64 min, s64 max)
{
    snprintf(f->label, sizeof(f->label), "%s", label);
    snprintf(f->id, sizeof(f->id), "%s", id);
    f->kind = FIELD_INT;
    f->value = value;
    f->min = min;
    f->max = max;
    f->bulk = true;
}

static s32 rds32(const u8 *p) { return (s32)rd32(p); }

/* Slot index of the chunk entry for ability id, or -1. */
static int chunk_slot(const u8 *plain, s32 id)
{
    for (int i = 0; i < NCHUNKS; i++) {
        const u8 *e = plain + OFF_CHUNKS + 8 * i;
        if (rds32(e) == id && rd32(e + 4) > 0) return i;
    }
    return -1;
}

static bool chunk_empty(const u8 *plain, int i) { return rds32(plain + OFF_CHUNKS + 8 * i) == -1 && rd32(plain + OFF_CHUNKS + 8 * i + 4) == 0; }

static int ticket_slot(const u8 *plain, s32 type, s32 abil)
{
    for (int i = 0; i < NTICKETS; i++) {
        const u8 *e = plain + OFF_TICKETS + 12 * i;
        if (rds32(e) == type && rds32(e + 4) == abil && rd32(e + 8) > 0) return i;
    }
    return -1;
}

static bool ticket_empty(const u8 *plain, int i)
{
    const u8 *e = plain + OFF_TICKETS + 12 * i;
    return rds32(e) == -1 && rds32(e + 4) == -1 && rd32(e + 8) == 0;
}

/* The first empty slot that only empty slots follow, so the list stays without gaps. -1 if none. */
static int first_free(const u8 *plain, int n, bool (*empty)(const u8 *, int))
{
    int i = n;
    while (i > 0 && empty(plain, i - 1)) i--;
    return i < n ? i : -1;
}

int splat2_fields(const u8 *plain, size_t size, int g, Field **out)
{
    *out = NULL;
    if (!splat2_editable(plain, size)) return 0;
    Field *f = calloc(NCHUNKS + NTICKETS + NABIL + NFOOD, sizeof(*f));
    if (!f) return -1;
    int n = 0;
    char id[32], label[96];
    if (g == S2_MAIN) {
        snprintf(id, sizeof(id), "0x%X", (unsigned)OFF_MONEY);
        set_int(&f[n++], "Money", id, rd32(plain + OFF_MONEY), 0, MAX_MONEY);
        snprintf(id, sizeof(id), "0x%X", (unsigned)OFF_SNAILS);
        set_int(&f[n++], "Super Sea Snails", id, rd32(plain + OFF_SNAILS), 0, MAX_SNAILS);
        u32 lv = rd32(plain + OFF_LEVEL);
        snprintf(id, sizeof(id), "0x%X", (unsigned)OFF_LEVEL);
        if (lv < MAX_LEVEL) set_int(&f[n++], "Level", id, (s64)lv + 1, 1, MAX_LEVEL);
    } else if (g == S2_CHUNKS) {
        /* Every ability. One you have can't go below 1 (its slot stays); one you don't have can be added. */
        for (int a = 0; a < NABIL; a++) {
            int sl = chunk_slot(plain, a);
            u32 amt = sl >= 0 ? rd32(plain + OFF_CHUNKS + 8 * sl + 4) : 0;
            if (amt > MAX_CHUNK) continue;   /* not a value the game makes: leave it alone */
            snprintf(id, sizeof(id), "chunk:%d", a);
            set_int(&f[n++], ABIL[a], id, amt, sl >= 0 ? 1 : 0, MAX_CHUNK);
        }
        /* Any other id in the list (not expected): shown by number, amount only. */
        for (int i = 0; i < NCHUNKS; i++) {
            const u8 *e = plain + OFF_CHUNKS + 8 * i;
            s32 cid = rds32(e);
            u32 amt = rd32(e + 4);
            if ((cid >= 0 && cid < NABIL) || amt == 0 || amt > MAX_CHUNK) continue;
            snprintf(label, sizeof(label), "Chunk type %d", (int)cid);
            snprintf(id, sizeof(id), "slot:%d", i);
            set_int(&f[n++], label, id, amt, 1, MAX_CHUNK);
        }
    } else if (g == S2_HERO) {
        u32 eggs = rd32(plain + OFF_HERO_EGGS), sard = rd32(plain + OFF_HERO_SARD);
        snprintf(id, sizeof(id), "0x%X", (unsigned)OFF_HERO_EGGS);
        if (eggs <= MAX_HERO_EGGS) set_int(&f[n++], "Power Eggs (Hero Mode)", id, eggs, 0, MAX_HERO_EGGS);
        snprintf(id, sizeof(id), "0x%X", (unsigned)OFF_HERO_SARD);
        if (sard <= MAX_HERO_SARD) set_int(&f[n++], "Sardinium", id, sard, 0, MAX_HERO_SARD);
    } else if (g == S2_TICKETS) {
        for (int k = 0; k < NFOOD; k++) {
            int sl = ticket_slot(plain, FOOD[k].type, -1);
            u32 amt = sl >= 0 ? rd32(plain + OFF_TICKETS + 12 * sl + 8) : 0;
            if (amt > MAX_TICKET) continue;
            snprintf(id, sizeof(id), "ticket:%d:-1", (int)FOOD[k].type);
            set_int(&f[n++], FOOD[k].name, id, amt, sl >= 0 ? 1 : 0, MAX_TICKET);
        }
        for (int a = 0; a < NABIL; a++) {
            int sl = ticket_slot(plain, TICKET_DRINK, a);
            u32 amt = sl >= 0 ? rd32(plain + OFF_TICKETS + 12 * sl + 8) : 0;
            if (amt > MAX_TICKET) continue;
            snprintf(label, sizeof(label), "Drink ticket: %s", ABIL[a]);
            snprintf(id, sizeof(id), "ticket:%d:%d", TICKET_DRINK, a);
            set_int(&f[n++], label, id, amt, sl >= 0 ? 1 : 0, MAX_TICKET);
        }
    }
    if (!n) { free(f); return 0; }
    *out = f;
    return n;
}

void splat2_apply(u8 *plain, size_t size, int g, const Field *f, int n)
{
    if (!splat2_editable(plain, size)) return;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].value < f[i].min || f[i].value > f[i].max) continue;
        const char *id = f[i].id;
        if (g == S2_MAIN) {
            u32 off = (u32)strtoul(id, NULL, 16);
            if (off != OFF_MONEY && off != OFF_SNAILS && off != OFF_LEVEL) continue;
            if (off == OFF_MONEY && f[i].value > MAX_MONEY) continue;
            if (off == OFF_SNAILS && f[i].value > MAX_SNAILS) continue;
            if (off == OFF_LEVEL && (f[i].value < 1 || f[i].value > MAX_LEVEL)) continue;
            wr32(plain + off, off == OFF_LEVEL ? (u32)(f[i].value - 1) : (u32)f[i].value);
        } else if (g == S2_HERO) {
            u32 off = (u32)strtoul(id, NULL, 16);
            if (off == OFF_HERO_EGGS && f[i].value >= 0 && f[i].value <= MAX_HERO_EGGS) wr32(plain + off, (u32)f[i].value);
            if (off == OFF_HERO_SARD && f[i].value >= 0 && f[i].value <= MAX_HERO_SARD) wr32(plain + off, (u32)f[i].value);
        } else if (g == S2_CHUNKS) {
            int a = -1, slot = -1;
            char tail;
            u32 v = (u32)f[i].value;
            if (v > MAX_CHUNK) continue;
            if (sscanf(id, "chunk:%d%c", &a, &tail) == 1 && a >= 0 && a < NABIL) {
                int sl = chunk_slot(plain, a);
                if (sl >= 0) {
                    if (v >= 1) wr32(plain + OFF_CHUNKS + 8 * sl + 4, v);   /* a slot you have is never emptied */
                } else if (v >= 1 && (sl = first_free(plain, NCHUNKS, chunk_empty)) >= 0) {
                    wr32(plain + OFF_CHUNKS + 8 * sl, (u32)a);
                    wr32(plain + OFF_CHUNKS + 8 * sl + 4, v);
                }
            } else if (sscanf(id, "slot:%d%c", &slot, &tail) == 1 && slot >= 0 && slot < NCHUNKS && v >= 1) {
                const u8 *e = plain + OFF_CHUNKS + 8 * slot;
                if (rd32(e + 4) > 0 && !(rds32(e) >= 0 && rds32(e) < NABIL)) wr32(plain + OFF_CHUNKS + 8 * slot + 4, v);
            }
        } else if (g == S2_TICKETS) {
            int type = 0, a = 0;
            char tail;
            u32 v = (u32)f[i].value;
            if (v > MAX_TICKET || sscanf(id, "ticket:%d:%d%c", &type, &a, &tail) != 2) continue;
            bool ok = type == TICKET_DRINK ? a >= 0 && a < NABIL : a == -1;
            for (int k = 0; ok && type != TICKET_DRINK && k < NFOOD; k++) if (FOOD[k].type == type) goto known;
            if (type != TICKET_DRINK) ok = false;
        known:
            if (!ok) continue;
            int sl = ticket_slot(plain, type, a);
            if (sl >= 0) {
                if (v >= 1) wr32(plain + OFF_TICKETS + 12 * sl + 8, v);
            } else if (v >= 1 && (sl = first_free(plain, NTICKETS, ticket_empty)) >= 0) {
                wr32(plain + OFF_TICKETS + 12 * sl, (u32)type);
                wr32(plain + OFF_TICKETS + 12 * sl + 4, (u32)a);
                wr32(plain + OFF_TICKETS + 12 * sl + 8, v);
            }
        }
    }
}
