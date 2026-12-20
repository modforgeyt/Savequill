// Hollow Knight userN.dat. Two kinds turn up on the Switch, and both are read and written back
// in the kind they came in:
//  - plain JSON text ({"playerData": {...}, "sceneData": {...}}), as older versions wrote it;
//  - the PC kind (version 1.4.3.2 writes it on the Switch too): a 22-byte .NET BinaryFormatter
//    string header, the text length as a 7-bit number, the text, and one 0x0B byte. The text is
//    base64 of the JSON encrypted with AES-256-ECB and PKCS#7 padding, under the game's fixed
//    key, published by save editors such as bloodorca/hollow. Checked against real saves.
// There is no checksum. Field names are the game's own PlayerData names; charm numbers follow the
// HK modding API's charm list (hk-modding.github.io/api/articles/charms.html).
//
// The work buffer is one byte saying which kind ('P' plain, 'B' plain with a UTF-8 BOM, 'E'
// encrypted), how many spaces ended the JSON (u32), the JSON without them, and PAD spaces after it
// so a value can grow (jsontext keeps the length). An unedited save is written back byte for byte.
#include "games.h"
#include "jsontext.h"
#include "aes.h"
#include "hk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAD 8192
#define WH 5 /* work header: kind and trailing-space count */
#define HK_MAX (64u * 1024u * 1024u)

static const char HK_KEY_TEXT[] = "UKu52ePUBwetZ9wNX88o54dnfKRu0T1l"; /* 32 bytes and the end of text */
#define HK_KEY ((const u8 *)HK_KEY_TEXT)
_Static_assert(sizeof(HK_KEY_TEXT) == 33, "the key is 32 bytes");
static const u8 HK_HDR[22] = { 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x06, 0x01, 0x00, 0x00, 0x00 };

/* ---------- base64 ---------- */

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64v(u8 c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

/* Strict: length a multiple of 4, '=' only at the end. out needs n / 4 * 3 bytes. */
static bool b64_decode(const u8 *in, size_t n, u8 *out, size_t *outn)
{
    if (n == 0 || n % 4) return false;
    size_t o = 0;
    for (size_t i = 0; i < n; i += 4) {
        int v[4];
        int pad = 0;
        for (int j = 0; j < 4; j++) {
            if (in[i + j] == '=') {
                if (i + 4 != n || j < 2) return false;
                v[j] = 0;
                pad++;
            } else {
                if (pad) return false;
                v[j] = b64v(in[i + j]);
                if (v[j] < 0) return false;
            }
        }
        u32 x = (u32)v[0] << 18 | (u32)v[1] << 12 | (u32)v[2] << 6 | (u32)v[3];
        if ((pad == 1 && (x & 0xFF)) || (pad == 2 && (x & 0xFFFF))) return false; /* not as an encoder writes it */
        out[o++] = (u8)(x >> 16);
        if (pad < 2) out[o++] = (u8)(x >> 8);
        if (pad < 1) out[o++] = (u8)x;
    }
    *outn = o;
    return true;
}

static size_t b64_encode(const u8 *in, size_t n, u8 *out)
{
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        u32 x = (u32)in[i] << 16 | (i + 1 < n ? (u32)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = (u8)B64[x >> 18 & 63];
        out[o++] = (u8)B64[x >> 12 & 63];
        out[o++] = i + 1 < n ? (u8)B64[x >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? (u8)B64[x & 63] : '=';
    }
    return o;
}

/* ---------- the two file kinds ---------- */

/* The JSON inside the file, malloc'd with room for PAD more bytes. */
static bool hk_unwrap(const u8 *b, size_t size, u8 **json, size_t *jn, u8 *mode, char *err, size_t errsz)
{
    *json = NULL;
    if (size > HK_MAX) { snprintf(err, errsz, "This file is too big to be a Hollow Knight save."); return false; }
    if (size >= sizeof(HK_HDR) + 2 && !memcmp(b, HK_HDR, sizeof(HK_HDR))) {
        size_t p = sizeof(HK_HDR), n = 0;
        int shift = 0;
        for (;;) {
            if (p >= size || shift > 28) goto bad;
            u8 c = b[p++];
            n |= (size_t)(c & 0x7F) << shift;
            shift += 7;
            if (!(c & 0x80)) {
                if (c == 0 && shift > 7) goto bad; /* a longer way of writing the length than .NET uses */
                break;
            }
        }
        if (n > size || p + n + 1 != size || b[size - 1] != 0x0B) goto bad;
        u8 *raw = malloc(n / 4 * 3 + 16 + PAD);
        size_t rn = 0;
        if (!raw) { snprintf(err, errsz, "Out of memory."); return false; }
        if (!b64_decode(b + p, n, raw, &rn) || rn == 0 || rn % 16) { free(raw); goto bad; }
        Aes256 a;
        aes256_init(&a, HK_KEY);
        for (size_t i = 0; i < rn; i += 16) aes256_decrypt_block(&a, raw + i, raw + i);
        u8 padn = raw[rn - 1];
        if (padn < 1 || padn > 16) { free(raw); goto bad; }
        for (size_t i = rn - padn; i < rn; i++) if (raw[i] != padn) { free(raw); goto bad; }
        *json = raw;
        *jn = rn - padn;
        *mode = 'E';
        return true;
    }
    size_t skip = size >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF ? 3 : 0;
    u8 *j = malloc(size - skip + PAD);
    if (!j) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(j, b + skip, size - skip);
    *json = j;
    *jn = size - skip;
    *mode = skip ? 'B' : 'P';
    return true;
bad:
    snprintf(err, errsz, "This file has the PC save layout, but it couldn't be decrypted. It may be damaged.");
    return false;
}

static bool hk_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    u8 *j;
    size_t jn;
    u8 mode;
    if (!hk_unwrap(b, size, &j, &jn, &mode, err, errsz)) return false;
    JtTok t;
    size_t s = jt_ws(j, jn, 0);
    if (s >= jn || j[s] != '{' || !jt_find(j, jn, "playerData/geo", &t) || !jt_find(j, jn, "playerData/maxHealthBase", &t)) {
        free(j);
        snprintf(err, errsz, "This isn't a Hollow Knight userN.dat (no playerData in it).");
        return false;
    }
    size_t sp = 0;
    while (sp < jn && j[jn - 1 - sp] == ' ') sp++;
    jn -= sp;
    u8 *w = malloc(WH + jn + PAD);
    if (!w) { free(j); snprintf(err, errsz, "Out of memory."); return false; }
    w[0] = mode;
    put32(w + 1, (u32)sp);
    memcpy(w + WH, j, jn);
    memset(w + WH + jn, ' ', PAD);
    free(j);
    *out = w;
    *outn = WH + jn + PAD;
    return true;
}

static bool hk_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    u8 *w;
    size_t wn;
    if (!hk_load(b, size, &w, &wn, err, errsz)) return false;
    free(w);
    return true;
}

static bool hk_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (wn < WH || (w[0] != 'P' && w[0] != 'B' && w[0] != 'E') || le32(w + 1) > HK_MAX) {
        snprintf(err, errsz, "Internal error: bad work copy.");
        return false;
    }
    size_t sp = le32(w + 1), jn = wn - WH;
    const u8 *j = w + WH;
    while (jn > 0 && j[jn - 1] == ' ') jn--; /* drop the room left for edits */
    size_t tn = jn + sp; /* the JSON with its own trailing spaces */
    if (w[0] != 'E') {
        size_t skip = w[0] == 'B' ? 3 : 0;
        u8 *o = malloc(tn + skip + 1);
        if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
        memcpy(o, "\xEF\xBB\xBF", skip);
        memcpy(o + skip, j, jn);
        memset(o + skip + jn, ' ', sp);
        *out = o;
        *outn = tn + skip;
        return true;
    }
    size_t rn = (tn / 16 + 1) * 16;
    size_t bn = (rn + 2) / 3 * 4;
    u8 *raw = malloc(rn), *o = malloc(sizeof(HK_HDR) + 5 + bn + 1);
    if (!raw || !o) { free(raw); free(o); snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(raw, j, jn);
    memset(raw + jn, ' ', sp);
    memset(raw + tn, (int)(rn - tn), rn - tn);
    Aes256 a;
    aes256_init(&a, HK_KEY);
    for (size_t i = 0; i < rn; i += 16) aes256_encrypt_block(&a, raw + i, raw + i);
    size_t p = sizeof(HK_HDR);
    memcpy(o, HK_HDR, p);
    for (size_t n = bn;; n >>= 7) {
        o[p++] = (u8)((n & 0x7F) | (n >= 0x80 ? 0x80 : 0));
        if (n < 0x80) break;
    }
    p += b64_encode(raw, rn, o + p);
    o[p++] = 0x0B;
    free(raw);
    *out = o;
    *outn = p;
    return true;
}

/* ---------- values ---------- */

static bool get_int(const u8 *w, size_t wn, const char *key, s64 *v)
{
    char path[64];
    JtTok t;
    snprintf(path, sizeof(path), "playerData/%s", key);
    return wn > WH && jt_find(w + WH, wn - WH, path, &t) && jt_int(w + WH, &t, v);
}

static bool get_bool(const u8 *w, size_t wn, const char *key, bool *v)
{
    char path[64];
    JtTok t;
    snprintf(path, sizeof(path), "playerData/%s", key);
    if (wn <= WH || !jt_find(w + WH, wn - WH, path, &t)) return false;
    const u8 *s = w + WH + t.off;
    if (t.len == 4 && !memcmp(s, "true", 4)) { *v = true; return true; }
    if (t.len == 5 && !memcmp(s, "false", 5)) { *v = false; return true; }
    return false;
}

typedef struct { const char *key, *name; s64 min, max; bool bulk; } Num;

static const Num STATS[] = {
    { "geo", "Geo", 0, 999999, true },
    { "maxHealthBase", "Masks", 5, 9, true },
    { "MPReserveMax", "Soul vessels", 0, 3, true },   /* stored as 0, 33, 66 or 99 */
    { "charmSlots", "Charm notches", 3, 11, true },
    { "nailSmithUpgrades", "Nail upgrades", 0, 4, true },
    { "dreamOrbs", "Essence", 0, 99999, false },
    { "ore", "Pale Ore", 0, 6, false },
    { "simpleKeys", "Simple Keys", 0, 4, false },
    { "rancidEggs", "Rancid Eggs", 0, 99, false },
    { "trinket1", "Wanderer's Journals", 0, 14, false },
    { "trinket2", "Hallownest Seals", 0, 17, false },
    { "trinket3", "King's Idols", 0, 8, false },
    { "trinket4", "Arcane Eggs", 0, 4, false },
};
#define NSTATS ((int)(sizeof(STATS) / sizeof(*STATS)))

static const char *const FIREBALL[] = { "None", "Vengeful Spirit", "Shade Soul" };
static const char *const QUAKE[] = { "None", "Desolate Dive", "Descending Dark" };
static const char *const SCREAM[] = { "None", "Howling Wraiths", "Abyss Shriek" };
static const struct { const char *key, *name; const char *const *choices; } SPELLS[] = {
    { "fireballLevel", "Fireball spell", FIREBALL },
    { "quakeLevel", "Dive spell", QUAKE },
    { "screamLevel", "Scream spell", SCREAM },
};

/* Abilities: canDash and canWallJump follow hasDash and hasWalljump in finished saves; canShadowDash
 * and canSuperDash are false even there, so they are left alone. */
static const struct { const char *key, *name, *also; } ABIL[] = {
    { "hasDash", "Mothwing Cloak", "canDash" },
    { "hasShadowDash", "Shade Cloak", NULL },
    { "hasWalljump", "Mantis Claw", "canWallJump" },
    { "hasDoubleJump", "Monarch Wings", NULL },
    { "hasSuperDash", "Crystal Heart", NULL },
    { "hasAcidArmour", "Isma's Tear", NULL },
    { "hasDreamNail", "Dream Nail", NULL },
    { "dreamNailUpgraded", "Awoken Dream Nail", NULL },
    { "hasDreamGate", "Dreamgate", NULL },
    { "hasAllNailArts", "All 3 nail arts", NULL },
    { "hasLantern", "Lumafly Lantern", NULL },
    { "hasKingsBrand", "King's Brand", NULL },
    { "hasTramPass", "Tram Pass", NULL },
    { "hasMap", "Map", NULL },
    { "hasQuill", "Quill", NULL },
};
#define NABIL ((int)(sizeof(ABIL) / sizeof(*ABIL)))

static const char *const CHARMS[40] = {
    "Gathering Swarm", "Wayward Compass", "Grubsong", "Stalwart Shell", "Baldur Shell", "Fury of the Fallen",
    "Quick Focus", "Lifeblood Heart", "Lifeblood Core", "Defender's Crest", "Flukenest", "Thorns of Agony",
    "Mark of Pride", "Steady Body", "Heavy Blow", "Sharp Shadow", "Spore Shroom", "Longnail", "Shaman Stone",
    "Soul Catcher", "Soul Eater", "Glowing Womb", "Fragile Heart", "Fragile Greed", "Fragile Strength",
    "Nailmaster's Glory", "Joni's Blessing", "Shape of Unn", "Hiveblood", "Dream Wielder", "Dashmaster",
    "Quick Slash", "Spell Twister", "Deep Focus", "Grubberfly's Elegy", "Kingsoul", "Sprintmaster",
    "Dreamshield", "Weaversong", "Grimmchild",
};

enum { G_STATS, G_ABIL, G_CHARMS, NGROUPS };
static const char *const HK_GROUPS[NGROUPS] = { "Knight", "Spells and abilities", "Charms" };

static int hk_fields(const u8 *w, size_t wn, int g, Field **out)
{
    *out = NULL;
    if (g < 0 || g >= NGROUPS) return 0;
    Field *f = fields_alloc(48);
    if (!f) return -1;
    int c = 0;
    s64 v;
    bool on;
    switch (g) {
    case G_STATS:
        for (int i = 0; i < NSTATS; i++) {
            if (!get_int(w, wn, STATS[i].key, &v)) continue;
            if (!strcmp(STATS[i].key, "MPReserveMax")) {
                if (v < 0 || v % 33) continue; /* not a value this editor understands */
                v /= 33;
            }
            field_int(&f[c++], STATS[i].name, STATS[i].key, v, v < STATS[i].min ? v : STATS[i].min,
                      v > STATS[i].max ? v : STATS[i].max, STATS[i].bulk);
        }
        break;
    case G_ABIL:
        for (int i = 0; i < 3; i++) {
            if (!get_int(w, wn, SPELLS[i].key, &v) || v < 0 || v > 2) continue;
            field_int(&f[c], SPELLS[i].name, SPELLS[i].key, v, 0, 2, true);
            f[c++].choices = SPELLS[i].choices;
        }
        for (int i = 0; i < NABIL; i++) {
            if (!get_bool(w, wn, ABIL[i].key, &on)) continue;
            field_int(&f[c], ABIL[i].name, ABIL[i].key, on, 0, 1, true);
            f[c++].kind = FIELD_BOOL;
        }
        break;
    case G_CHARMS:
        for (int i = 0; i < 40; i++) {
            char key[32];
            snprintf(key, sizeof(key), "gotCharm_%d", i + 1);
            if (!get_bool(w, wn, key, &on)) continue;
            field_int(&f[c], CHARMS[i], key, on, 0, 1, true);
            f[c++].kind = FIELD_BOOL;
        }
        break;
    }
    if (c == 0) { free(f); return 0; }
    *out = f;
    return c;
}

static const Field *find_id(const Field *f, int n, const char *id)
{
    for (int i = 0; i < n; i++) if (!strcmp(f[i].id, id)) return &f[i];
    return NULL;
}

static bool set_text(JtEdit *e, const char *key, const char *text)
{
    char path[64];
    snprintf(path, sizeof(path), "playerData/%s", key);
    return jt_edit_set(e, path, text);
}

static bool set_num(JtEdit *e, const char *key, s64 v)
{
    char text[32];
    snprintf(text, sizeof(text), "%lld", (long long)v);
    return set_text(e, key, text);
}

static bool set_bool(JtEdit *e, const char *key, bool v) { return set_text(e, key, v ? "true" : "false"); }

/* The value a bool has in the edit so far. */
static bool now_bool(const JtEdit *e, const char *key)
{
    char path[64];
    JtTok t;
    snprintf(path, sizeof(path), "playerData/%s", key);
    return jt_find(e->buf, e->len, path, &t) && t.len == 4 && !memcmp(e->buf + t.off, "true", 4);
}

static bool now_int(const JtEdit *e, const char *key, s64 *v)
{
    char path[64];
    JtTok t;
    snprintf(path, sizeof(path), "playerData/%s", key);
    return jt_find(e->buf, e->len, path, &t) && jt_int(e->buf, &t, v);
}

static void hk_apply(u8 *w, size_t wn, int g, const Field *f, int n)
{
    if (g < 0 || g >= NGROUPS || wn <= WH) return;
    Field *now = NULL;
    int c = hk_fields(w, wn, g, &now);
    if (c <= 0) { free(now); return; }
    JtEdit e;
    if (!jt_edit_begin(&e, w + WH, wn - WH, (size_t)n * 64 + 256)) { free(now); return; }
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
        const Field *x = f[i].changed ? find_id(now, c, f[i].id) : NULL;
        if (!x || x->kind != f[i].kind || f[i].value < x->min || f[i].value > x->max) continue;
        const char *id = f[i].id;
        s64 v = f[i].value;
        if (g == G_STATS) {
            if (!strcmp(id, "maxHealthBase")) {
                ok = set_num(&e, "maxHealthBase", v) && set_num(&e, "maxHealth", v) && set_num(&e, "health", v);
            } else if (!strcmp(id, "MPReserveMax")) {
                ok = set_num(&e, "MPReserveMax", v * 33);
            } else if (!strcmp(id, "nailSmithUpgrades")) {
                ok = set_num(&e, "nailSmithUpgrades", v) && set_num(&e, "nailDamage", 5 + 4 * v);
            } else {
                ok = set_num(&e, id, v);
            }
        } else if (x->kind == FIELD_INT) { /* spells */
            ok = set_num(&e, id, v);
        } else if (g == G_ABIL) {
            ok = set_bool(&e, id, v != 0);
            for (int k = 0; ok && k < NABIL; k++)
                if (!strcmp(ABIL[k].key, id) && ABIL[k].also) ok = set_bool(&e, ABIL[k].also, v != 0);
            if (ok && !strcmp(id, "hasAllNailArts"))
                ok = set_bool(&e, "hasCyclone", v) && set_bool(&e, "hasDashSlash", v) &&
                     set_bool(&e, "hasUpwardSlash", v) && set_bool(&e, "hasNailArt", v);
        } else { /* charms */
            char eq[32];
            snprintf(eq, sizeof(eq), "equippedCharm_%s", id + strlen("gotCharm_"));
            if (!v && now_bool(&e, eq)) continue; /* equipped: unequip it in the game first (shows as not changed) */
            ok = set_bool(&e, id, v != 0);
            s64 st;
            if (ok && v && !strcmp(id, "gotCharm_36") && now_int(&e, "royalCharmState", &st) && st < 3)
                ok = set_num(&e, "royalCharmState", 3); /* Kingsoul */
            if (ok && v && !strcmp(id, "gotCharm_40") && now_int(&e, "grimmChildLevel", &st) && st < 1)
                ok = set_num(&e, "grimmChildLevel", 1);
        }
    }
    /* Keep what depends on what in step. */
    if (ok && g == G_ABIL) {
        if (now_bool(&e, "hasShadowDash") && !now_bool(&e, "hasDash"))
            ok = set_bool(&e, "hasDash", true) && set_bool(&e, "canDash", true);
        if (ok && (now_bool(&e, "dreamNailUpgraded") || now_bool(&e, "hasDreamGate")) && !now_bool(&e, "hasDreamNail"))
            ok = set_bool(&e, "hasDreamNail", true);
        s64 a = 0, b = 0, d = 0;
        if (ok && now_int(&e, "fireballLevel", &a) && now_int(&e, "quakeLevel", &b) && now_int(&e, "screamLevel", &d))
            ok = set_bool(&e, "hasSpell", a + b + d > 0);
    }
    if (ok && g == G_CHARMS) {
        int owned = 0;
        for (int i = 1; i <= 40; i++) {
            char key[32];
            snprintf(key, sizeof(key), "gotCharm_%d", i);
            owned += now_bool(&e, key);
        }
        s64 old;
        if (now_int(&e, "charmsOwned", &old)) ok = set_num(&e, "charmsOwned", owned);
        if (ok && owned) ok = set_bool(&e, "hasCharm", true);
    }
    if (ok && e.any && jt_edit_finish(&e)) memcpy(w + WH, e.buf, wn - WH);
    jt_edit_free(&e);
    free(now);
}

const GameMod MOD_HK = { "Hollow Knight", NGROUPS, HK_GROUPS, hk_check, hk_fields, hk_apply, "Max all",
    "Hollow Knight saves have no checksum. Both the plain and the PC (encrypted) kind are written back as they came.",
    hk_load, hk_build };
