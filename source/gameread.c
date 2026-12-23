/* Reads a file from an installed game's ExeFS (see gameread.h). The steps follow nxdumptool
 * (https://github.com/DarkMatterCore/nxdumptool, GPLv3): keys.c for the keys, tik.c for the ticket
 * and its volatile ticket decryption, nca.c and pfs.c for the program file. Unlike nxdumptool it
 * takes the already derived keys from prod.keys (header_key, titlekek_XX, key_area_key_*_XX), so
 * no key sources are built in. Keys are wiped from memory when done and never written or shown. */
#include "gameread.h"
#include "aes.h"
#include "es_tickets.h"
#include "plat.h"
#include "sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCA_HEADER_SIZE 0xC00
#define TIK_SIZE        0x400
#define KEYS_MAX        (256u << 10)   /* a prod.keys bigger than this is refused */
#define ESMEM_MAX       (256u << 20)

static void wipe(void *p, size_t n)
{
    volatile u8 *v = p;
    while (n--) *v++ = 0;
}

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u64 rd64(const u8 *p) { return (u64)rd32(p) | (u64)rd32(p + 4) << 32; }

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool gameread_key(const char *text, size_t textlen, const char *name, u8 *out, size_t len)
{
    size_t nlen = strlen(name), i = 0;
    while (i < textlen) {
        size_t end = i;
        while (end < textlen && text[end] != '\n') end++;
        size_t a = i, b = end;
        while (a < b && (text[a] == ' ' || text[a] == '\t')) a++;
        size_t k = a;
        while (k < b && text[k] != '=' && text[k] != ' ' && text[k] != '\t') k++;
        bool same = k - a == nlen;
        for (size_t j = 0; same && j < nlen; j++) {
            char x = text[a + j], y = name[j];
            if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
            if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
            same = x == y;
        }
        if (same) {
            while (k < b && (text[k] == ' ' || text[k] == '\t')) k++;
            if (k < b && text[k] == '=') {
                k++;
                while (k < b && (text[k] == ' ' || text[k] == '\t')) k++;
                size_t got = 0;
                bool ok = true;
                while (k + 1 < b && got < len) {
                    int h = hexval(text[k]), l = hexval(text[k + 1]);
                    if (h < 0 || l < 0) { ok = false; break; }
                    out[got++] = (u8)(h << 4 | l);
                    k += 2;
                }
                while (k < b && (text[k] == ' ' || text[k] == '\t' || text[k] == '\r')) k++;
                if (ok && got == len && k == b) return true;
                wipe(out, len);
                return false;
            }
        }
        i = end + 1;
    }
    return false;
}

static void gf_mul_alpha(u8 t[16])
{
    u8 carry = t[15] >> 7;
    for (int i = 15; i > 0; i--) t[i] = (u8)(t[i] << 1 | t[i - 1] >> 7);
    t[0] = (u8)(t[0] << 1);
    if (carry) t[0] ^= 0x87;
}

void gameread_xts_decrypt(const u8 key[32], u8 *buf, size_t len, u64 first_sector)
{
    Aes128 k1, k2;
    aes128_init(&k1, key);
    aes128_init(&k2, key + 16);
    for (size_t s = 0; s * 0x200 < len; s++) {
        u8 tw[16] = { 0 }, t[16];
        u64 sec = first_sector + s;
        for (int i = 0; i < 8; i++) tw[15 - i] = (u8)(sec >> (8 * i));
        aes128_encrypt_block(&k2, tw, t);
        u8 *p = buf + s * 0x200;
        for (int b = 0; b < 0x200; b += 16) {
            u8 x[16];
            for (int i = 0; i < 16; i++) x[i] = p[b + i] ^ t[i];
            aes128_decrypt_block(&k1, x, x);
            for (int i = 0; i < 16; i++) p[b + i] = x[i] ^ t[i];
            gf_mul_alpha(t);
        }
    }
    wipe(&k1, sizeof(k1));
    wipe(&k2, sizeof(k2));
}

static void ctr_crypt(const Aes128 *a, u8 ctr[16], u8 *buf, size_t len)
{
    u8 ks[16];
    for (size_t i = 0; i < len; i += 16) {
        aes128_encrypt_block(a, ctr, ks);
        size_t take = len - i < 16 ? len - i : 16;
        for (size_t j = 0; j < take; j++) buf[i + j] ^= ks[j];
        for (int j = 15; j >= 0 && ++ctr[j] == 0; j--) {}
    }
    wipe(ks, sizeof(ks));
}

void gameread_nca_ctr(const u8 key[16], const u8 upper[8], u64 off, u8 *buf, size_t len)
{
    Aes128 a;
    u8 ctr[16];
    aes128_init(&a, key);
    for (int i = 0; i < 8; i++) ctr[i] = upper[7 - i];   /* nxdumptool aes128CtrInitializePartialCtr */
    u64 blk = off >> 4;
    for (int i = 0; i < 8; i++) ctr[15 - i] = (u8)(blk >> (8 * i));
    ctr_crypt(&a, ctr, buf, len);
    wipe(&a, sizeof(a));
}

/* ---------- tickets (nxdumptool tik.c) ---------- */

static size_t sig_block_size(u32 type)
{
    switch (type) {
    case 0x10000: case 0x10003: return 0x240;   /* RSA-4096 */
    case 0x10001: case 0x10004: return 0x140;   /* RSA-2048 */
    case 0x10002: case 0x10005: return 0x80;    /* ECDSA */
    case 0x10006: return 0x40;                  /* HMAC */
    default: return 0;
    }
}

bool gameread_ticket_info(const u8 *tik, u8 rights[16], u8 *type, const u8 **titlekey_block)
{
    size_t sb = sig_block_size(rd32(tik));
    if (!sb || sb + 0x180 > TIK_SIZE) return false;
    const u8 *c = tik + sb;
    if (memcmp(c, "Root-", 5) != 0) return false;   /* tikIsPlaintextTicket */
    if (rights) memcpy(rights, c + 0x160, 16);
    if (type) *type = c[0x141];
    if (titlekey_block) *titlekey_block = c + 0x40;
    return true;
}

static bool try_ctr(const u8 *enc, u8 *dec, const u8 key[16], const u8 ctr0[16])
{
    Aes128 a;
    u8 ctr[16];
    memcpy(ctr, ctr0, 16);
    memcpy(dec, enc, TIK_SIZE);
    aes128_init(&a, key);
    ctr_crypt(&a, ctr, dec, TIK_SIZE);
    wipe(&a, sizeof(a));
    return gameread_ticket_info(dec, NULL, NULL, NULL);
}

static void add_offset(u8 ctr[16], u64 off)   /* ctr += off / 16, big-endian */
{
    u64 add = off >> 4;
    unsigned carry = 0;
    for (int i = 15; i >= 0 && (add || carry); i--) {
        unsigned s = ctr[i] + (unsigned)(add & 0xFF) + carry;
        ctr[i] = (u8)s;
        carry = s >> 8;
        add >>= 8;
    }
}

bool gameread_volatile_ticket(u8 *tik, u64 tik_off, bool personalized, const u8 *esmem, size_t esn, u32 sysver)
{
    u8 dec[TIK_SIZE], zero[16] = { 0 }, ph[32];
    bool ok = false;
    /* 21.0.0+: {sha256(path to ticket.bin), key, ctr} entries (TikEsCtrKeyEntry21x). */
    const char *path = personalized ? "espersonalized://ticket.bin" : "escommon://ticket.bin";
    Sha256 s;
    sha256_init(&s);
    sha256_update(&s, path, strlen(path));
    sha256_final(&s, ph);
    /* Both layouts are tried, the one for this system version first: a wrong key can't pass, since
     * the result must read as a ticket. */
    for (int pass = 0; pass < 2 && !ok; pass++) {
        bool v21 = (pass == 0) == (sysver >= 0x150000);
        if (v21) {
            for (size_t i = 0; i + 0x40 <= esn && !ok; i++) {
                const u8 *e = esmem + i;
                if (e[0] != ph[0] || memcmp(e, ph, 32) != 0) continue;
                const u8 *key = e + 32, *ctr = e + 48;
                if (!memcmp(key, zero, 16) || !memcmp(ctr, zero, 16)) continue;
                ok = try_ctr(tik, dec, key, ctr);
                if (!ok) {   /* in case the counter runs over the whole ticket.bin */
                    u8 c2[16];
                    memcpy(c2, ctr, 16);
                    add_offset(c2, tik_off);
                    ok = try_ctr(tik, dec, key, c2);
                }
            }
        } else if (sysver >= 0x90000 || pass == 1) {
            /* 9.0.0 to 20.x: pairs {u32 idx, key, ctr = 0}, idx2 = idx1 + 1 (TikEsCtrKeyPattern9x). */
            for (size_t i = 0; i + 0x48 <= esn && !ok; i++) {
                const u8 *e = esmem + i;
                if (rd32(e + 0x24) != rd32(e) + 1) continue;
                const u8 *key = e + 4, *ctr = e + 20;
                if (!memcmp(key, zero, 16) || memcmp(ctr, zero, 16) != 0) continue;
                u8 c[16] = { 0 };
                add_offset(c, tik_off);   /* aes128CtrInitializePartialCtr with a zero IV */
                ok = try_ctr(tik, dec, key, c);
            }
        }
    }
    if (ok) memcpy(tik, dec, TIK_SIZE);
    wipe(dec, sizeof(dec));
    return ok;
}

/* ---------- reading ---------- */

typedef struct {
    u8 header_key[32];
    u8 sect_key[16];
    bool have_header;
} Keys;

static char *read_keys_file(size_t *n, char *why, size_t whysz)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/prod.keys", plat_switch_dir());
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(why, whysz, "prod.keys wasn't found in /switch on the SD card."); return NULL; }
    char *t = malloc(KEYS_MAX + 1);
    size_t got = t ? fread(t, 1, KEYS_MAX + 1, f) : 0;
    fclose(f);
    if (!t || got == 0 || got > KEYS_MAX) {
        if (t) { wipe(t, KEYS_MAX + 1); free(t); }
        snprintf(why, whysz, got > KEYS_MAX ? "prod.keys is too big to be a keys file." : "prod.keys couldn't be read.");
        return NULL;
    }
    t[got] = '\0';
    *n = got;
    return t;
}

static void free_keys_file(char *t, size_t n)
{
    if (t) wipe(t, n + 1);
    free(t);
}

static bool nca_read(u64 off, void *buf, size_t n, char *why, size_t whysz, const char *what)
{
    if (plat_nca_read(off, buf, n)) return true;
    snprintf(why, whysz, "Reading the game's program file failed (%s).", what);
    return false;
}

/* The ticket for rights from the ES saves, decrypted if it's volatile, and its encrypted titlekey. */
static bool find_ticket(const u8 rights[16], u8 enc_titlekey[16], char *why, size_t whysz)
{
    char err[200] = "", memerr[200] = "";
    u8 *esmem = NULL;
    size_t esn = 0;
    bool tried_mem = false, found = false, personal = false;
    for (int pers = 0; pers < 2 && !found; pers++) {
        EsTicketFiles tf;
        if (!plat_es_tickets(pers != 0, &tf, err, sizeof(err))) {
            if (!pers) {   /* no common ticket save at all is a real problem; no personalized one isn't */
                snprintf(why, whysz, "Ticket: %s", err);
                return false;
            }
            continue;
        }
        size_t count = tf.tik_n / TIK_SIZE;
        /* ticket_list.bin first; then every ticket, in case the list doesn't say */
        long idx = -1;
        for (size_t i = 0; i * 0x20 + 0x20 <= tf.list_n; i++) {
            const u8 *e = tf.list + i * 0x20;
            static const u8 ff[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
            if (!memcmp(e, ff, 16)) break;
            if (!memcmp(e, rights, 16)) { idx = (long)i; break; }
        }
        /* The ticket the list points to (decrypted if it's volatile, as nxdumptool does); then, in case
         * the list doesn't say, every plaintext ticket. */
        for (size_t i = 0; i < count && !found; i++) {
            bool listed = idx >= 0 && (size_t)idx == i;
            u8 *t = tf.tik + i * TIK_SIZE;
            u8 r[16], type;
            const u8 *tkb;
            if (!gameread_ticket_info(t, r, &type, &tkb)) {
                if (!listed) continue;
                if (!tried_mem) {
                    tried_mem = true;
                    esmem = plat_es_memory(&esn, memerr, sizeof(memerr));
                }
                if (!esmem || !gameread_volatile_ticket(t, (u64)i * TIK_SIZE, pers != 0, esmem, esn, plat_system_version()))
                    continue;
                gameread_ticket_info(t, r, &type, &tkb);
            }
            if (memcmp(r, rights, 16) != 0) continue;
            if (type != 0) { personal = true; continue; }
            memcpy(enc_titlekey, tkb, 16);
            found = true;
        }
        es_tickets_free(&tf);
    }
    if (esmem) { wipe(esmem, esn); free(esmem); }
    if (found) return true;
    if (personal)
        snprintf(why, whysz, "Ticket: the game's ticket is tied to your account (personalized), which this build "
                             "can't read yet. Installing the game's update usually adds a common ticket.");
    else if (tried_mem && !esn)
        snprintf(why, whysz, "Ticket: the ticket is encrypted, and its key couldn't be read from the ticket service. %s", memerr);
    else if (tried_mem)
        snprintf(why, whysz, "Ticket: the ticket is encrypted, and its key wasn't found in the ticket service's memory.");
    else
        snprintf(why, whysz, "Ticket: the game's ticket wasn't found in the system's ticket save.");
    return false;
}

static bool read_from_nca(const char *name, size_t max, u8 **out, size_t *outn, char *why, size_t whysz)
{
    u8 hdr[NCA_HEADER_SIZE];
    Keys k;
    memset(&k, 0, sizeof(k));
    bool ok = false;
    size_t kn = 0;
    char *kt = read_keys_file(&kn, why, whysz);
    u8 *buf = NULL;
    if (!kt) return false;
    if (!gameread_key(kt, kn, "header_key", k.header_key, 32)) {
        snprintf(why, whysz, "prod.keys has no header_key line. Dump it again with Lockpick_RCM.");
        goto done;
    }
    if (!nca_read(0, hdr, sizeof(hdr), why, whysz, "header")) goto done;
    gameread_xts_decrypt(k.header_key, hdr, sizeof(hdr), 0);
    if (memcmp(hdr + 0x200, "NCA3", 4) != 0) {
        snprintf(why, whysz, "header_key in prod.keys doesn't decrypt the game's program file. Is prod.keys from this console?");
        goto done;
    }
    u8 gen = hdr[0x206] > hdr[0x220] ? hdr[0x206] : hdr[0x220];
    u8 rev = gen ? (u8)(gen - 1) : 0;
    u8 rights[16], zero[16] = { 0 };
    memcpy(rights, hdr + 0x230, 16);
    char kname[40];
    if (memcmp(rights, zero, 16) != 0) {
        u8 enc[16], kek[16];
        if (!find_ticket(rights, enc, why, whysz)) goto done;
        snprintf(kname, sizeof(kname), "titlekek_%02x", rev);
        if (!gameread_key(kt, kn, kname, kek, 16)) {
            snprintf(why, whysz, "prod.keys has no %s, so it's older than this game update. Dump it again with the "
                                 "newest Lockpick_RCM.", kname);
            wipe(enc, 16);
            goto done;
        }
        Aes128 a;
        aes128_init(&a, kek);
        aes128_decrypt_block(&a, enc, k.sect_key);
        wipe(&a, sizeof(a));
        wipe(kek, 16);
        wipe(enc, 16);
    } else {
        static const char *kind[3] = { "application", "ocean", "system" };
        u8 idx = hdr[0x207], kaek[16];
        if (idx > 2) { snprintf(why, whysz, "The game's program file has an unknown key type (%u).", idx); goto done; }
        snprintf(kname, sizeof(kname), "key_area_key_%s_%02x", kind[idx], rev);
        if (!gameread_key(kt, kn, kname, kaek, 16)) {
            snprintf(why, whysz, "prod.keys has no %s, so it's older than this game. Dump it again with the newest "
                                 "Lockpick_RCM.", kname);
            goto done;
        }
        Aes128 a;
        aes128_init(&a, kaek);
        aes128_decrypt_block(&a, hdr + 0x300 + 2 * 16, k.sect_key);   /* the CTR key */
        wipe(&a, sizeof(a));
        wipe(kaek, 16);
    }
    /* ExeFS: the PartitionFS section (nxdumptool nca.c / pfs.c) */
    int sec = -1;
    for (int i = 0; i < 4 && sec < 0; i++) {
        const u8 *fh = hdr + 0x400 + i * 0x200;
        u32 start = rd32(hdr + 0x240 + i * 16), end = rd32(hdr + 0x244 + i * 16);
        if (!end || end <= start) continue;
        u8 h[32];
        Sha256 s;
        sha256_init(&s);
        sha256_update(&s, fh, 0x200);
        sha256_final(&s, h);
        if (memcmp(h, hdr + 0x280 + i * 32, 32) != 0) {
            snprintf(why, whysz, "The game's program file header is damaged (section %d).", i);
            goto done;
        }
        if (fh[2] == 1 && fh[3] == 2 && fh[4] == 3) sec = i;   /* PartitionFS, HierarchicalSha256, AES-CTR */
    }
    if (sec < 0) { snprintf(why, whysz, "The game's program file has no ExeFS section."); goto done; }
    const u8 *fh = hdr + 0x400 + sec * 0x200;
    u64 sstart = (u64)rd32(hdr + 0x240 + sec * 16) * 0x200, send = (u64)rd32(hdr + 0x244 + sec * 16) * 0x200;
    u64 ht_off = rd64(fh + 0x30), ht_size = rd64(fh + 0x38), pfs_off = rd64(fh + 0x40), pfs_size = rd64(fh + 0x48);
    const u8 *upper = fh + 0x140;
    if (ht_size == 0 || ht_size > (16u << 20) || ht_off + ht_size > send - sstart || pfs_off + pfs_size > send - sstart ||
        pfs_size < 0x10 || ((sstart + ht_off) & 15) || ((sstart + pfs_off) & 15)) {
        snprintf(why, whysz, "The game's ExeFS section layout isn't valid.");
        goto done;
    }
    /* The hash table must match the master hash: proves the key is right before anything else. */
    buf = malloc((size_t)ht_size);
    if (!buf) { snprintf(why, whysz, "Not enough memory."); goto done; }
    if (!nca_read(sstart + ht_off, buf, (size_t)ht_size, why, whysz, "hash table")) goto done;
    gameread_nca_ctr(k.sect_key, upper, sstart + ht_off, buf, (size_t)ht_size);
    {
        u8 h[32];
        Sha256 s;
        sha256_init(&s);
        sha256_update(&s, buf, (size_t)ht_size);
        sha256_final(&s, h);
        if (memcmp(h, fh + 0x08, 32) != 0) {
            snprintf(why, whysz, "The game's key doesn't decrypt its ExeFS (wrong title key, or prod.keys from another console).");
            goto done;
        }
    }
    free(buf);
    buf = NULL;
    /* PFS0 header */
    u8 ph[16];
    u64 pbase = sstart + pfs_off;
    if (!nca_read(pbase, ph, 16, why, whysz, "ExeFS")) goto done;
    gameread_nca_ctr(k.sect_key, upper, pbase, ph, 16);
    u32 nfiles = rd32(ph + 4), strsz = rd32(ph + 8);
    if (memcmp(ph, "PFS0", 4) != 0 || nfiles == 0 || nfiles > 64 || strsz > 0x10000) {
        snprintf(why, whysz, "The game's ExeFS isn't valid.");
        goto done;
    }
    size_t hsz = 0x10 + (size_t)nfiles * 0x18 + strsz, hread = (hsz + 15) & ~(size_t)15;
    if (hsz > pfs_size) { snprintf(why, whysz, "The game's ExeFS isn't valid."); goto done; }
    buf = malloc(hread + 1);
    if (!buf) { snprintf(why, whysz, "Not enough memory."); goto done; }
    if (!nca_read(pbase, buf, hread, why, whysz, "ExeFS")) goto done;
    gameread_nca_ctr(k.sect_key, upper, pbase, buf, hread);
    u64 foff = 0, fsize = 0;
    bool have = false;
    for (u32 i = 0; i < nfiles && !have; i++) {
        const u8 *e = buf + 0x10 + i * 0x18;
        u32 no = rd32(e + 16);
        if (no >= strsz) continue;
        const char *nm = (const char *)buf + 0x10 + nfiles * 0x18 + no;
        size_t maxlen = strsz - no;
        if (strnlen(nm, maxlen) == strlen(name) && !strncmp(nm, name, maxlen)) {
            foff = rd64(e);
            fsize = rd64(e + 8);
            have = true;
        }
    }
    free(buf);
    buf = NULL;
    if (!have) { snprintf(why, whysz, "%s isn't in the game's ExeFS.", name); goto done; }
    u64 data = hsz + foff;
    if (fsize == 0 || fsize > max || data > pfs_size || fsize > pfs_size - data) {
        snprintf(why, whysz, "%s in the game's ExeFS is empty, damaged or bigger than %u MB.", name, (unsigned)(max >> 20));
        goto done;
    }
    /* read from a 16-byte boundary, since CTR works in blocks */
    u64 abs = pbase + data, a0 = abs & ~(u64)15;
    size_t lead = (size_t)(abs - a0), total = ((size_t)fsize + lead + 15) & ~(size_t)15;
    buf = malloc(total);
    if (!buf) { snprintf(why, whysz, "Not enough memory to read %s (%u MB).", name, (unsigned)(fsize >> 20)); goto done; }
    for (size_t got = 0; got < total;) {
        size_t chunk = total - got > 0x400000 ? 0x400000 : total - got;
        if (!nca_read(a0 + got, buf + got, chunk, why, whysz, name)) goto done;
        gameread_nca_ctr(k.sect_key, upper, a0 + got, buf + got, chunk);
        got += chunk;
    }
    memmove(buf, buf + lead, (size_t)fsize);
    *out = buf;
    *outn = (size_t)fsize;
    buf = NULL;
    ok = true;
done:
    free(buf);
    wipe(&k, sizeof(k));
    wipe(hdr, sizeof(hdr));
    free_keys_file(kt, kn);
    return ok;
}

bool gameread_exefs_file(u64 app_id, const char *name, size_t max, u8 **out, size_t *n, char *why, size_t whysz)
{
    *out = NULL;
    *n = 0;
    why[0] = '\0';
    char what[120] = "", err[200] = "";
    if (!plat_nca_open(app_id, what, sizeof(what), err, sizeof(err))) {
        snprintf(why, whysz, "Game files: %s", err);
        return false;
    }
    char inner[400] = "";
    bool ok = read_from_nca(name, max, out, n, inner, sizeof(inner));
    plat_nca_close();
    if (!ok) snprintf(why, whysz, "%s (%s)", inner, what);
    return ok;
}
