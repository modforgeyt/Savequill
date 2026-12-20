// Binary saves whose layout is public, each checked against a real save from Viren070/NX_Saves:
//  - A Hat in Time: the Switch save is one archive (GameState) of the game's .ini files and its
//    slotN saves, ending in a CRC-32 of everything before it. The slots use Unreal Engine 3 tagged
//    properties; MyEnergyBits (Pons) and the RouletteToken backpack entry's Amount (Rift Tokens) come
//    from a-hat-in-time-save-editor by H-A-R-D-C-O-R-E (MIT). The archive layout and its CRC were
//    worked out here from the NX_Saves save: unedited, it is written back byte for byte.
//  - Bayonetta and Bayonetta 2: fixed offsets from the EdiZon configs by madhatter
//    (WerWolv/EdiZon_CheatsConfigsAndScripts); Bayonetta's also match thinktech2go's Bayo1-editor.
//  - Unreal Engine 4 saves (GVAS): a value is found by its property name, and only its 4 bytes change.
//    Bravely Default II wraps the GVAS in "SAVE", 1, its size, then zlib (turtle-insect's
//    BravelyDefault2 editor, GPL-3.0, which also gives "money" and its 9,999,999 limit).
// Only values that stay the same size are changed, so no length or offset elsewhere moves.
#include "more.h"
#include "hexedit.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define MG_MAX_SIZE (64u << 20)

static void set_err(char *err, size_t errsz, const char *files)
{
    snprintf(err, errsz, "This file doesn't look like the save the editor knows (%s).", files);
}

/* An Unreal string: length with the NUL, the text, the NUL. Returns its size, or 0 if it won't fit. */
static size_t ue_str(u8 *out, size_t cap, const char *s)
{
    size_t l = strlen(s) + 1;
    if (cap < 4 || l > cap - 4) return 0;
    put32(out, (u32)l);
    memcpy(out + 4, s, l);
    return 4 + l;
}

/* How many times pat is in b, and where the first one starts. */
static int count_pat(const u8 *b, size_t n, const u8 *pat, size_t pl, size_t *first)
{
    int c = 0;
    if (!pl || pl > n) return 0;
    for (size_t p = 0; p + pl <= n; p++) {
        if (b[p] != pat[0] || memcmp(b + p, pat, pl)) continue;
        if (!c && first) *first = p;
        c++;
    }
    return c;
}

/* "name" IntProperty size 4, index 0 (plus a zero "has GUID" byte in Unreal Engine 4): the int
 * follows. Returns the pattern's length, 0 if it doesn't fit. */
static size_t int_tag(u8 *out, size_t cap, const char *name, bool ue4)
{
    size_t a = ue_str(out, cap, name);
    size_t b = a ? ue_str(out + a, cap - a, "IntProperty") : 0;
    size_t n = a + b;
    if (!b || cap - n < 8u + ue4) return 0;
    put32(out + n, 4);
    put32(out + n + 4, 0);
    n += 8;
    if (ue4) out[n++] = 0;
    return n;
}

/* ---------- A Hat in Time ---------- */

static const u8 HAT_MAGIC[8] = { 0x13, 0x22, 0xb2, 0xe5, 0xa8, 0x04, 0x10, 0xdc };
#define HAT_DIR  0xB220A401u
#define HAT_FILE 0x9720CAB1u
#define HAT_DATA 0x3A12B7E9u
#define HAT_SLOTS 8
#define HAT_FIELDS 2

typedef struct { size_t off, len; char name[16]; } HatSlot;

/* The slotN files in the archive. -1 if it isn't one (or, with crc, if its CRC-32 is wrong). */
static int hat_slots(const u8 *b, size_t n, bool crc, HatSlot *s, int cap)
{
    if (n < 16 || n > MG_MAX_SIZE || memcmp(b, HAT_MAGIC, 8)) return -1;
    if (crc && crc32_calc(b, n - 4) != le32(b + n - 4)) return -1;
    size_t p = 8, end = n - 4;
    int c = 0;
    while (p < end) {
        if (end - p < 35) return -1;
        u32 mk = le32(b + p);
        size_t L = le16(b + p + 32), q = p + 34;
        if (L == 0 || L >= end - q) return -1;
        const u8 *path = b + q;
        q += L;
        if (b[q++] != 0) return -1;
        if (mk == HAT_DIR) { p = q; continue; }
        if (mk != HAT_FILE || end - q < 12) return -1;
        u64 sz = (u64)le32(b + q) | (u64)le32(b + q + 4) << 32;
        if (le32(b + q + 8) != HAT_DATA) return -1;
        q += 12;
        if (sz > end - q) return -1;
        static const char dir[] = "/SaveData/slot";
        size_t dl = sizeof(dir) - 1, k = L;
        while (k > 0 && path[k - 1] >= '0' && path[k - 1] <= '9') k--;
        if (k < L && L - k <= 3 && k >= dl && !memcmp(path + k - dl, dir, dl) && c < cap) {
            s[c].off = q;
            s[c].len = (size_t)sz;
            snprintf(s[c].name, sizeof(s[c].name), "slot%.*s", (int)(L - k), (const char *)path + k);
            c++;
        }
        p = q + (size_t)sz;
    }
    return c;
}

/* Where the slot keeps field i's int, or (size_t)-1. */
static size_t hat_find(const u8 *s, size_t n, int i)
{
    u8 pat[256], cls[160];
    size_t first = 0;
    if (i == 0) {
        size_t pl = int_tag(pat, sizeof(pat), "MyEnergyBits", false);
        return pl && count_pat(s, n, pat, pl, &first) == 1 && first + pl + 4 <= n ? first + pl : (size_t)-1;
    }
    /* Amount sits right before the entry's BackpackClass. */
    size_t al = int_tag(pat, sizeof(pat), "Amount", false);
    size_t cl = ue_str(cls, sizeof(cls), "hatintimegamecontent.Hat_Collectible_RouletteToken");
    u8 after[256];
    size_t a = ue_str(after, sizeof(after), "BackpackClass");
    size_t b = a ? ue_str(after + a, sizeof(after) - a, "ObjectProperty") : 0;
    if (!al || !cl || !b || sizeof(after) - a - b < 8 + cl) return (size_t)-1;
    size_t m = a + b;
    put32(after + m, (u32)cl);
    put32(after + m + 4, 0);
    memcpy(after + m + 8, cls, cl);
    m += 8 + cl;
    if (count_pat(s, n, after, m, &first) != 1 || first < al + 4 || memcmp(s + first - al - 4, pat, al))
        return (size_t)-1;
    return first - 4;
}

static const char *const GN_HAT[] = { "Pons and Rift Tokens" };
static const char *const HAT_LABEL[HAT_FIELDS] = { "Pons", "Rift Tokens" };
static const s64 HAT_MAX[HAT_FIELDS] = { 9999, 99 };

static bool hat_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    HatSlot s[HAT_SLOTS];
    int c = hat_slots(b, size, true, s, HAT_SLOTS), found = 0;
    for (int i = 0; i < c; i++)
        for (int f = 0; f < HAT_FIELDS; f++) found += hat_find(b + s[i].off, s[i].len, f) != (size_t)-1;
    if (c <= 0 || !found) {
        snprintf(err, errsz, "This file doesn't look like the save the editor knows (A Hat in Time GameState).");
        return false;
    }
    return true;
}

static int hat_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    HatSlot s[HAT_SLOTS];
    int c = g == 0 ? hat_slots(b, size, false, s, HAT_SLOTS) : -1;
    if (c <= 0) return 0;
    Field *f = fields_alloc(c * HAT_FIELDS);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < c; i++)
        for (int j = 0; j < HAT_FIELDS; j++) {
            size_t at = hat_find(b + s[i].off, s[i].len, j);
            if (at == (size_t)-1) continue;
            s64 v = (s32)le32(b + s[i].off + at);
            if (v < 0) continue;
            char label[96], id[32];
            if (c > 1) snprintf(label, sizeof(label), "%s, %s", HAT_LABEL[j], s[i].name);
            else snprintf(label, sizeof(label), "%s", HAT_LABEL[j]);
            snprintf(id, sizeof(id), "h%d_%d", i, j);
            field_int(&f[k++], label, id, v, 0, v > HAT_MAX[j] ? v : HAT_MAX[j], true);
        }
    *out = f;
    return k;
}

static void hat_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    HatSlot s[HAT_SLOTS];
    int c = g == 0 ? hat_slots(b, size, false, s, HAT_SLOTS) : -1;
    if (c <= 0) return;
    bool any = false;
    for (int i = 0; i < n; i++) {
        int si, j;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || f[i].value < f[i].min || f[i].value > f[i].max ||
            f[i].value > 0x7fffffff || sscanf(f[i].id, "h%d_%d%c", &si, &j, &tail) != 2 || si < 0 || si >= c ||
            j < 0 || j >= HAT_FIELDS) continue;
        size_t at = hat_find(b + s[si].off, s[si].len, j);
        if (at == (size_t)-1) continue;
        put32(b + s[si].off + at, (u32)f[i].value);
        any = true;
    }
    if (any) put32(b + size - 4, crc32_calc(b, size - 4));
}

const GameMod MOD_MG_HAT = { "A Hat in Time", 1, GN_HAT, hat_check, hat_fields, hat_apply, "Max all",
                             "The archive's CRC-32 is fixed when it saves.", NULL, NULL };

/* ---------- fixed offsets ---------- */

typedef struct { u32 off; u8 width; const char *label; s64 max; u8 grp; } BinVal;
typedef struct {
    const char *files;
    u32 size;                               /* exact file size, or 0 when hdr checks it */
    u32 magic;                              /* le32 at 0, when hdr is NULL */
    bool (*hdr)(const u8 *b, size_t size);  /* the file's own check: size, header, checksum */
    void (*fix)(u8 *b, size_t size);        /* rewrites the checksum after an edit, or NULL */
    bool be;                                /* values are big-endian */
    const BinVal *v;
    int nv;
} BinGame;

static const BinVal V_BAYO1[] = {
    { 0xEF64, 4, "Halos", 99999999, 0 },
    { 0xEF7C, 2, "Compound Green", 99, 0 },
    { 0xEF78, 2, "Compound Yellow", 99, 0 },
    { 0xEF80, 2, "Compound Red", 99, 0 },
    { 0xEF84, 2, "Green Herb", 99, 0 },
    { 0xEF88, 2, "Mega Green Herb", 99, 0 },
    { 0xEF8C, 2, "Purple Magic", 99, 0 },
    { 0xEF90, 2, "Mega Purple Magic", 99, 0 },
    { 0xEF94, 2, "Bloody Rose", 99, 0 },
    { 0xEF98, 2, "Mega Bloody Rose", 99, 0 },
    { 0xEF9C, 2, "Yellow Moon", 99, 0 },
    { 0xEFA0, 2, "Mega Yellow Moon", 99, 0 },
    { 0xEFA4, 2, "Broken Heart", 99, 0 },
    { 0xEFAC, 2, "Arcade Bullet", 99, 0 },
    { 0xEFB0, 2, "Red Hot Shot", 99, 0 },
};
static const BinVal V_BAYO2[] = {
    { 0xA3B0, 4, "Halos", 99999999, 0 },
    { 0xA3E4, 2, "Mandragora Root", 99, 0 },
    { 0xA3DC, 2, "Baked Gecko", 99, 0 },
    { 0xA3D4, 2, "Unicorn Horn", 99, 0 },
    { 0xA3EC, 2, "Yellow Moon Lollipop", 99, 0 },
    { 0xA3F4, 2, "Mega Bloody Rose Lollipop", 99, 0 },
    { 0xA3FC, 2, "Bloody Rose Lollipop", 99, 0 },
    { 0xA404, 2, "Mega Purple Magic Lollipop", 99, 0 },
    { 0xA40C, 2, "Purple Magic Lollipop", 99, 0 },
    { 0xA414, 2, "Mega Green Herb Lollipop", 99, 0 },
    { 0xA41C, 2, "Green Herb Lollipop", 99, 0 },
};
/* Donkey Kong Country: Tropical Freeze, from the EdiZon config by kingofblues: big-endian words, and
 * the first 4 bytes are the CRC-32 of the rest without its final XOR. The config reads the low byte or
 * half of each word; the whole word is read here, so a word whose high bytes aren't 0 is refused. */
static const BinVal V_DKTF[] = {
    { 0x86C, 4, "Banana Coins", 999, 0 },
    { 0x870, 4, "Red Balloons", 99, 0 },
    { 0x894, 4, "Squawks", 99, 0 },
    { 0x898, 4, "Crash Guard", 99, 0 },
    { 0x89C, 4, "Heart Boost", 99, 0 },
    { 0x8A0, 4, "Blue Balloons", 99, 0 },
    { 0x8A4, 4, "Green Balloons", 99, 0 },
    { 0x8A8, 4, "Banana Juice", 99, 0 },
    { 0x8AC, 4, "Diddy Kong Barrels", 99, 0 },
    { 0x8B0, 4, "Dixie Kong Barrels", 99, 0 },
    { 0x8B4, 4, "Cranky Kong Barrels", 99, 0 },
};
/* Disgaea 1 Complete: HL from the EdiZon config by findonovan95 (8 bytes at 0x290). The limit here is
 * lower than the config's, well under any the game shows. The character stats in that config are left
 * out: two of them point at the same bytes. */
static const BinVal V_DISG1[] = { { 0x290, 8, "HL", 999999999, 0 } };
static const BinVal V_FEW[] = {
#include "more_few.h"
};
#define NUM(a) ((int)(sizeof(a) / sizeof(*(a))))

static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void putbe32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

static bool dktf_hdr(const u8 *b, size_t size)
{
    return size == 0x40000 && be32(b) == (crc32_calc(b + 4, size - 4) ^ 0xFFFFFFFFu);
}
static void dktf_fix(u8 *b, size_t size)
{
    if (size == 0x40000) putbe32(b, crc32_calc(b + 4, size - 4) ^ 0xFFFFFFFFu);
}
static bool disg1_hdr(const u8 *b, size_t size) { return size == 628012 && b[2] == 0xFD && b[3] == 0xFD; }
/* Fire Emblem Warriors' scenario files: 0x13, then the file's own size. */
static bool few_hdr(const u8 *b, size_t size) { return size >= 0x10000 && size <= 0x40000 && le32(b) == 0x13 && le32(b + 4) == size; }

static const BinGame B_BAYO1 = { "data00", 71168, 0x20090217u, NULL, NULL, false, V_BAYO1, NUM(V_BAYO1) };
static const BinGame B_BAYO2 = { "save0*.sav", 45056, 0x20140207u, NULL, NULL, false, V_BAYO2, NUM(V_BAYO2) };
static const BinGame B_DKTF = { "save.bin", 0x40000, 0, dktf_hdr, dktf_fix, true, V_DKTF, NUM(V_DKTF) };
static const BinGame B_DISG1 = { "save.0*", 628012, 0, disg1_hdr, NULL, false, V_DISG1, NUM(V_DISG1) };
static const BinGame B_FEW = { "scenario*", 0, 0, few_hdr, NULL, false, V_FEW, NUM(V_FEW) };

/* Puyo Puyo Tetris, from Jojo's EdiZon config: Credits. data.bin's first 2046 bytes are covered by a
 * CRC-32 (table of the MSB-first polynomial 0x04C11DB7, run LSB-first, start and final XOR 0xFFFFFFFF)
 * whose low 16 bits are stored at 2046. Checked on two NX_Saves saves. */
static const BinVal V_PPT[] = { { 0x6C4, 2, "Credits", 9999, 0 } };
static u32 ppt_crc(const u8 *b)
{
    static u32 t[256];
    static bool made;
    if (!made) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i << 24;
            for (int k = 0; k < 8; k++) c = c & 0x80000000u ? c << 1 ^ 0x04C11DB7u : c << 1;
            t[i] = c;
        }
        made = true;
    }
    u32 c = 0xFFFFFFFFu;
    for (size_t i = 0; i < 2046; i++) c = c >> 8 ^ t[(c ^ b[i]) & 0xFF];
    return ~c;
}
static bool ppt_hdr(const u8 *b, size_t size) { return size == 10240 && !memcmp(b, "GAME", 4) && le16(b + 2046) == (ppt_crc(b) & 0xFFFF); }
static void ppt_fix(u8 *b, size_t size) { if (size == 10240) put16(b + 2046, (u16)(ppt_crc(b) & 0xFFFF)); }
/* SUPER DRAGON BALL HEROES WORLD MISSION, from the DragonBallHeroes script by KranK: Zeni at 8 and
 * three ticket counts, each after a word that numbers it (1, 2, 3). No checksum. */
static const BinVal V_SDBH[] = {
    { 0x08, 4, "Zeni", 999999999, 0 },
    { 0x14, 4, "Blue Tickets", 999, 0 },
    { 0x1C, 4, "Gold Tickets", 999, 0 },
    { 0x24, 4, "Dark Blue Tickets", 999, 0 },
};
static bool sdbh_hdr(const u8 *b, size_t size)
{
    return size == 120488 && le32(b) == 0x13 && le32(b + 0x10) == 1 && le32(b + 0x18) == 2 && le32(b + 0x20) == 3;
}
/* Super Bomberman R, from Jojo's EdiZon config: coins in systemData. No checksum. */
static const BinVal V_SBR[] = { { 0x458, 4, "Coins", 999999999, 0 } };
/* The Lost Child, from the EdiZon config by Teren: karma and money at the start of each MySaveData
 * file. No checksum. The config's character stats are left out. */
static const BinVal V_TLC[] = {
    { 0x04, 4, "Blue Karma", 99999999, 0 },
    { 0x08, 4, "Purple Karma", 99999999, 0 },
    { 0x0C, 4, "Red Karma", 99999999, 0 },
    { 0x10, 4, "Money", 99999999, 0 },
};
/* WORLD OF FINAL FANTASY MAXIMA, from turtle-insect's WOFF editor (GPL-3.0): gamedata is cut into 25
 * blocks, each starting with a checksum of the rest of the block. Money is in the block at 0x570. */
static const BinVal V_WOFF[] = { { 0x344B8, 4, "Gil", 9999999, 0 } };
static const u32 WOFF_AT[] = { 0, 0x90, 0x120, 0x1B0, 0x240, 0x2D0, 0x4E0, 0x570, 0x37580, 0x3B190, 0x3B220, 0x3B2B0, 0x3B6C0,
                               0x3B750, 0x3DB60, 0x3E770, 0x40780, 0x44F90, 0x45020, 0x450B0, 0x45140, 0x45250, 0x45660,
                               0x45770, 0x56F80, 0x56F90 };
#define WOFF_SIZE 512000u
static u32 woff_sum(const u8 *p, size_t n)
{
    u32 hi = 1, lo = 0;
    for (size_t i = 0; i < n; i++) {
        hi = p[i] + 0x6C078965u * hi;
        lo += (u32)(p[i] + 1) * (u32)(i + 1) + 1;
    }
    return (hi & 0xFFFF) << 16 | (lo & 0xFFFF);
}
static bool woff_hdr(const u8 *b, size_t size)
{
    if (size != WOFF_SIZE) return false;
    for (int i = 0; i + 1 < NUM(WOFF_AT); i++)
        if (le32(b + WOFF_AT[i]) != woff_sum(b + WOFF_AT[i] + 4, WOFF_AT[i + 1] - WOFF_AT[i] - 4)) return false;
    return true;
}
static void woff_fix(u8 *b, size_t size)
{
    if (size != WOFF_SIZE) return;
    for (int i = 0; i + 1 < NUM(WOFF_AT); i++) put32(b + WOFF_AT[i], woff_sum(b + WOFF_AT[i] + 4, WOFF_AT[i + 1] - WOFF_AT[i] - 4));
}
/* Futari de! Nyanko Daisensou, from the EdiZon config by robin5968: Cat Cans, XP, the battle items
 * and the gacha tickets. No checksum. The Matatabi values are left out: they were all 0 in the save
 * they were checked on. */
static const BinVal V_NYAN[] = {
    { 0x2F, 4, "Cat Cans", 999999, 0 },
    { 0x73, 4, "XP", 99999999, 0 },
    { 0x2D20, 4, "Speed-up", 9999, 1 },
    { 0x2D24, 4, "Treasure Radar", 9999, 1 },
    { 0x2D28, 4, "Max Worker Rate", 9999, 1 },
    { 0x2D2C, 4, "Cat-Puter", 9999, 1 },
    { 0x2D30, 4, "XP-Up", 9999, 1 },
    { 0x2D34, 4, "Sniper", 9999, 1 },
    { 0x2F57, 4, "Silver Gacha Tickets", 9999, 1 },
    { 0x2F5B, 4, "Gold Gacha Tickets", 9999, 1 },
};

static const BinGame B_PPT = { "data.bin", 10240, 0, ppt_hdr, ppt_fix, false, V_PPT, NUM(V_PPT) };
#define B_PPTEU B_PPT
static const BinGame B_SDBH = { "save_play_data.dat", 120488, 0, sdbh_hdr, NULL, false, V_SDBH, NUM(V_SDBH) };
#define B_SDBHJ B_SDBH
static const BinGame B_SBR = { "systemData", 1312, 6, NULL, NULL, false, V_SBR, NUM(V_SBR) };
static const BinGame B_TLC = { "MySaveData*", 0x100000, 6, NULL, NULL, false, V_TLC, NUM(V_TLC) };
static const BinGame B_WOFF = { "gamedata", WOFF_SIZE, 0, woff_hdr, woff_fix, false, V_WOFF, NUM(V_WOFF) };
static const BinGame B_NYAN = { "savedata", 458792, 0, NULL, NULL, false, V_NYAN, NUM(V_NYAN) };

static bool bin_fits(const BinGame *g, size_t size, const BinVal *v)
{
    return (g->size == 0 || size == g->size) && v->off <= size && v->width <= size - v->off;
}

static u64 bin_get(const BinGame *g, const u8 *b, const BinVal *v)
{
    u64 x = 0;
    for (int i = 0; i < v->width; i++) x |= (u64)b[v->off + (g->be ? v->width - 1 - i : i)] << (8 * i);
    return x;
}

static void bin_put(const BinGame *g, u8 *b, const BinVal *v, u64 x)
{
    for (int i = 0; i < v->width; i++) b[v->off + (g->be ? v->width - 1 - i : i)] = (u8)(x >> (8 * i));
}

static bool bin_check(const BinGame *g, const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = (g->size == 0 || size == g->size) && size >= 8 && (g->hdr ? g->hdr(b, size) : le32(b) == g->magic);
    /* every value in range: a save laid out differently is refused, not misread */
    for (int i = 0; ok && i < g->nv; i++) ok = bin_fits(g, size, &g->v[i]) && bin_get(g, b, &g->v[i]) <= (u64)g->v[i].max;
    if (!ok) set_err(err, errsz, g->files);
    return ok;
}

static int bin_fields(const BinGame *g, const u8 *b, size_t size, int grp, Field **out)
{
    *out = NULL;
    int n = 0;
    for (int i = 0; i < g->nv; i++) n += g->v[i].grp == grp;
    if (!n) return 0;
    Field *f = fields_alloc(n);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < g->nv; i++) {
        if (g->v[i].grp != grp || !bin_fits(g, size, &g->v[i])) continue;
        u64 x = bin_get(g, b, &g->v[i]);
        char id[16];
        snprintf(id, sizeof(id), "b%d", i);
        field_int(&f[k++], g->v[i].label, id, x > (u64)g->v[i].max ? g->v[i].max : (s64)x, 0, g->v[i].max, true);
    }
    *out = f;
    return k;
}

static void bin_apply(const BinGame *g, u8 *b, size_t size, int grp, const Field *f, int n)
{
    bool any = false;
    for (int i = 0; i < n; i++) {
        int k;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "b%d%c", &k, &tail) != 1 || k < 0 || k >= g->nv ||
            g->v[k].grp != grp || !bin_fits(g, size, &g->v[k]) || f[i].value < 0 || f[i].value > g->v[k].max) continue;
        bin_put(g, b, &g->v[k], (u64)f[i].value);
        any = true;
    }
    if (any && g->fix) g->fix(b, size);
}

/* ---------- Unreal Engine 4 (GVAS) ---------- */

typedef struct { const char *prop, *label; s64 max; } GvVal;
typedef struct { const char *files; bool zlib; const GvVal *v; int nv; } GvGame;

static const GvVal V_BD2[] = { { "money", "Money (pg)", 9999999 } };
static const GvGame G_BD2 = { "SaveGameData*", true, V_BD2, NUM(V_BD2) };
/* DAEMON X MACHINA: "Cash" is the only property of that name in the NX_Saves save (974,643,722 there). */
static const GvVal V_DXM[] = { { "Cash", "Credits", 999999999 } };
static const GvGame G_DXM = { "Slot*", false, V_DXM, NUM(V_DXM) };

/* A zlib stream behind a 12-byte header that gives the unpacked size and a version. Bravely Default II:
 * "SAVE", 1, size. FINAL FANTASY XII: "SAFH", size, 9. */
typedef struct { char magic[5]; u8 size_off, ver_off; u32 ver; bool gvas; } ZBox;
static const ZBox ZB_SAVE = { "SAVE", 8, 4, 1, true };
static const ZBox ZB_SAFH = { "SAFH", 4, 8, 9, false };

#define GV_HDR 12    /* "SAVE", 1, size of the GVAS */
/* Work buffer: "GVZ1", the file's size, the CRC-32 of its GVAS, the file itself, then the GVAS.
 * Keeping the file means an unedited save is written back byte for byte, not packed again. */
#define GV_WORK 12

/* The unpacked data inside a work buffer. */
static bool zb_body(const u8 *w, size_t wn, const u8 **g, size_t *gn)
{
    if (wn < GV_WORK || memcmp(w, "GVZ1", 4)) return false;
    size_t fn = le32(w + 4);
    if (fn < GV_HDR || fn > wn - GV_WORK || wn - GV_WORK - fn < 4) return false;
    *g = w + GV_WORK + fn;
    *gn = wn - GV_WORK - fn;
    return true;
}

/* The GVAS text inside a work buffer (or a plain GVAS file). */
static bool gv_body(const u8 *w, size_t wn, bool packed, const u8 **g, size_t *gn)
{
    /* a packed game's copy is always a work buffer and a plain game's never is, so a plain file that starts
     * like a work buffer is not read as one */
    if (packed) return zb_body(w, wn, g, gn) && !memcmp(*g, "GVAS", 4);
    if (wn >= 4 && !memcmp(w, "GVAS", 4)) {
        *g = w;
        *gn = wn;
        return true;
    }
    return false;
}

/* Unpacks the header + zlib into a work buffer. The stream must give exactly the size the header names.
 * The real saves have other bytes after the stream (20 to 25 KB in Bravely Default II, 3 KB in FINAL
 * FANTASY XII); they are kept where they are. */
static bool zb_unpack(const ZBox *zb, const u8 *b, size_t size, u8 **out, size_t *outn)
{
    *out = NULL;
    if (size < GV_HDR + 2 || size > MG_MAX_SIZE || memcmp(b, zb->magic, 4) || le32(b + zb->ver_off) != zb->ver) return false;
    size_t un = le32(b + zb->size_off);
    if (un < 4 || un > MG_MAX_SIZE) return false;
    u8 *w = malloc(GV_WORK + size + un);
    if (!w) return false;
    u8 *g = w + GV_WORK + size;
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (inflateInit(&z) != Z_OK) { free(w); return false; }
    z.next_in = (Bytef *)(b + GV_HDR);
    z.avail_in = (uInt)(size - GV_HDR);
    z.next_out = g;
    z.avail_out = (uInt)un;
    int r = inflate(&z, Z_FINISH);
    bool ok = r == Z_STREAM_END && z.total_out == un && (!zb->gvas || !memcmp(g, "GVAS", 4));
    inflateEnd(&z);
    if (!ok) { free(w); return false; }
    memcpy(w, "GVZ1", 4);
    put32(w + 4, (u32)size);
    put32(w + 8, crc32_calc(g, un));
    memcpy(w + GV_WORK, b, size);
    *out = w;
    *outn = GV_WORK + size + un;
    return true;
}

static bool zb_load(const ZBox *zb, const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (zb_unpack(zb, b, size, out, outn)) return true;
    snprintf(err, errsz, "The save couldn't be unpacked.");
    return false;
}

static bool zb_build(const ZBox *zb, u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    const u8 *g;
    size_t gn;
    if (!zb_body(w, wn, &g, &gn) || gn > MG_MAX_SIZE) {
        snprintf(err, errsz, "The editor's copy of the save is damaged.");
        return false;
    }
    const u8 *file = w + GV_WORK;
    size_t fn = le32(w + 4);
    if (crc32_calc(g, gn) == le32(w + 8) && le32(file + zb->size_off) == gn) {
        u8 *o = malloc(fn);
        if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
        memcpy(o, file, fn);
        *out = o;
        *outn = fn;
        return true;
    }
    /* Packed again in place, so the file keeps its size and the bytes after the stream stay where the
     * game left them: zlib's default level first (for Bravely Default II it gives the same stream length
     * as the game's), then its best one. A stream that no longer fits isn't written. */
    uLongf cap = compressBound((uLong)gn);
    u8 *z = malloc(cap);
    u8 *o = malloc(fn);
    if (!z || !o) { free(z); free(o); snprintf(err, errsz, "Out of memory."); return false; }
    uLongf cn = cap;
    int r = compress2(z, &cn, g, (uLong)gn, Z_DEFAULT_COMPRESSION);
    if (r == Z_OK && cn > fn - GV_HDR) { cn = cap; r = compress2(z, &cn, g, (uLong)gn, Z_BEST_COMPRESSION); }
    if (r != Z_OK || cn > fn - GV_HDR) {
        free(z); free(o);
        snprintf(err, errsz, "The edited save no longer fits in the file's size, so it wasn't saved.");
        return false;
    }
    memcpy(o, file, fn);
    memcpy(o + GV_HDR, z, cn);
    put32(o + zb->size_off, (u32)gn);
    free(z);
    *out = o;
    *outn = fn;
    return true;
}

static bool gv_unpack(const u8 *b, size_t size, u8 **out, size_t *outn) { return zb_unpack(&ZB_SAVE, b, size, out, outn); }
static bool gv_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return zb_load(&ZB_SAVE, b, size, out, outn, err, errsz);
}
static bool gv_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    const u8 *g;
    size_t gn;
    if (!gv_body(w, wn, true, &g, &gn) || g == w) { snprintf(err, errsz, "The editor's copy of the save is damaged."); return false; }
    return zb_build(&ZB_SAVE, w, wn, out, outn, err, errsz);
}

static size_t gv_find(const u8 *g, size_t gn, const char *prop)
{
    u8 pat[160];
    size_t pl = int_tag(pat, sizeof(pat), prop, true), first = 0;
    return pl && count_pat(g, gn, pat, pl, &first) == 1 && first + pl + 4 <= gn ? first + pl : (size_t)-1;
}

static bool gv_check(const GvGame *gg, const u8 *b, size_t size, char *err, size_t errsz)
{
    u8 *w = NULL;
    size_t wn = 0;
    const u8 *g = NULL;
    size_t gn = 0;
    bool ok = gg->zlib ? gv_unpack(b, size, &w, &wn) && gv_body(w, wn, true, &g, &gn)
                       : size <= MG_MAX_SIZE && gv_body(b, size, false, &g, &gn);
    int found = 0;
    for (int i = 0; ok && i < gg->nv; i++) {
        size_t at = gv_find(g, gn, gg->v[i].prop);
        found += at != (size_t)-1 && (s32)le32(g + at) >= 0;
    }
    free(w);
    if (!ok || !found) { set_err(err, errsz, gg->files); return false; }
    return true;
}

static int gv_fields(const GvGame *gg, const u8 *w, size_t wn, int grp, Field **out)
{
    *out = NULL;
    const u8 *g;
    size_t gn;
    if (grp != 0 || !gv_body(w, wn, gg->zlib, &g, &gn)) return 0;
    Field *f = fields_alloc(gg->nv);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < gg->nv; i++) {
        size_t at = gv_find(g, gn, gg->v[i].prop);
        if (at == (size_t)-1) continue;
        s64 v = (s32)le32(g + at);
        if (v < 0) continue;
        char id[16];
        snprintf(id, sizeof(id), "g%d", i);
        field_int(&f[k++], gg->v[i].label, id, v, 0, v > gg->v[i].max ? v : gg->v[i].max, true);
    }
    *out = f;
    return k;
}

static void gv_apply(const GvGame *gg, u8 *w, size_t wn, int grp, const Field *f, int n)
{
    const u8 *g;
    size_t gn;
    if (grp != 0 || !gv_body(w, wn, gg->zlib, &g, &gn)) return;
    u8 *gw = w + (g - w);
    for (int i = 0; i < n; i++) {
        int k;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "g%d%c", &k, &tail) != 1 || k < 0 || k >= gg->nv ||
            f[i].value < f[i].min || f[i].value > f[i].max || f[i].value > 0x7fffffff) continue;
        size_t at = gv_find(g, gn, gg->v[k].prop);
        if (at != (size_t)-1) put32(gw + at, (u32)f[i].value);
    }
}

/* ---------- MD5 (RFC 1321), for DARK SOULS: REMASTERED ---------- */

typedef struct { u32 h[4]; u64 n; u8 buf[64]; size_t bn; } Md5;

static u32 rol32(u32 x, int c) { return (x << c) | (x >> (32 - c)); }

static void md5_block(Md5 *m, const u8 *p)
{
    static const u32 K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
    static const u8 R[64] = { 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                              5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                              4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                              6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21 };
    u32 w[16];
    for (int i = 0; i < 16; i++) w[i] = le32(p + 4 * i);
    u32 a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (int i = 0; i < 64; i++) {
        u32 f;
        int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        u32 t = d;
        d = c;
        c = b;
        b = b + rol32(a + f + K[i] + w[g], R[i]);
        a = t;
    }
    m->h[0] += a; m->h[1] += b; m->h[2] += c; m->h[3] += d;
}

static void md5(const u8 *p, size_t n, u8 out[16])
{
    Md5 m = { { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }, 0, { 0 }, 0 };
    size_t i = 0;
    for (; n - i >= 64; i += 64) md5_block(&m, p + i);
    u8 last[128] = { 0 };
    size_t r = n - i;
    memcpy(last, p + i, r);
    last[r] = 0x80;
    size_t ln = r < 56 ? 64 : 128;
    u64 bits = (u64)n * 8;
    for (int k = 0; k < 8; k++) last[ln - 8 + k] = (u8)(bits >> (8 * k));
    md5_block(&m, last);
    if (ln == 128) md5_block(&m, last + 64);
    for (int k = 0; k < 4; k++) put32(out + 4 * k, m.h[k]);
}

/* ---------- DARK SOULS: REMASTERED ---------- */
/* DRAKSnnnn.sl2 is a BND4 archive of 11 entries: 10 characters and the system data. Each entry starts with
 * the MD5 of its next 0x60000 bytes (darksouls.lua and the config by Jojo and DNA in WerWolv's EdiZon
 * configs, where Souls is at 0xF0 and Level at 0xEC). Only Souls changes, then that entry's MD5. */

#define DSR_ENTRIES 11
#define DSR_CHARS 10
#define DSR_DATA 0x60000u

static size_t dsr_entry(const u8 *b, size_t size, int i)
{
    size_t e = 0x40 + 0x20 * (size_t)i;
    if (e + 0x20 > size || le32(b + e) != 0x50 || le32(b + e + 8) != DSR_DATA + 16 || le32(b + e + 12) != 0) return 0;
    size_t off = le32(b + e + 0x10);
    return off >= 0x40 + 0x20 * DSR_ENTRIES && off <= size && size - off >= DSR_DATA + 16 ? off : 0;
}

static bool dsr_used(const u8 *b, size_t off)
{
    u32 level = le32(b + off + 0xEC);
    return level >= 1 && level <= 999 && le32(b + off + 0xF0) <= 999999999u;
}

static bool dsr_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = size >= 0x200 && size <= MG_MAX_SIZE && !memcmp(b, "BND4", 4) && le32(b + 0x0C) == DSR_ENTRIES;
    int used = 0;
    for (int i = 0; ok && i < DSR_ENTRIES; i++) {
        size_t off = dsr_entry(b, size, i);
        u8 h[16];
        if (off) md5(b + off + 16, DSR_DATA, h);
        ok = off && !memcmp(h, b + off, 16);
        if (ok && i < DSR_CHARS) used += dsr_used(b, off);
    }
    if (!ok || !used) { set_err(err, errsz, "DRAKS*.sl2"); return false; }
    return true;
}

static int dsr_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0) return 0;
    Field *f = fields_alloc(DSR_CHARS);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < DSR_CHARS; i++) {
        size_t off = dsr_entry(b, size, i);
        if (!off || !dsr_used(b, off)) continue;
        char id[16], label[48];
        snprintf(id, sizeof(id), "d%d", i);
        snprintf(label, sizeof(label), "Character %d souls", i + 1);
        field_int(&f[k++], label, id, le32(b + off + 0xF0), 0, 999999999, true);
    }
    *out = f;
    return k;
}

static void dsr_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0) return;
    for (int i = 0; i < n; i++) {
        int k;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "d%d%c", &k, &tail) != 1 || k < 0 || k >= DSR_CHARS ||
            f[i].value < 0 || f[i].value > 999999999) continue;
        size_t off = dsr_entry(b, size, k);
        if (!off || !dsr_used(b, off)) continue;
        put32(b + off + 0xF0, (u32)f[i].value);
        md5(b + off + 16, DSR_DATA, b + off);
    }
}

/* ---------- FINAL FANTASY VII and X: CRC-16 ---------- */

/* CRC-16/CCITT starting at 0xFFFF with a final XOR. FINAL FANTASY X's table has 0 at 255 (turtle-insect's
 * FF10 editor builds it that way, and the NX_Saves saves only match it so). */
static u16 crc16_ff(const u8 *p, size_t n, bool zero255, size_t skip)
{
    u16 t[256];
    for (int i = 0; i < 256; i++) {
        u16 x = (u16)(i << 8);
        for (int j = 0; j < 8; j++) x = (u16)(x & 0x8000 ? (x << 1) ^ 0x1021 : x << 1);
        t[i] = x;
    }
    if (zero255) t[255] = 0;
    u32 c = 0xFFFF;
    /* the two bytes at skip (the stored copy of the CRC) are read as 0 */
    for (size_t i = 0; i < n; i++) c = (t[((c >> 8) ^ (skip != SIZE_MAX && i - skip < 2 ? 0 : p[i])) & 0xFF] ^ (c << 8)) & 0xFFFF;
    return (u16)(c ^ 0xFFFF);
}

/* FINAL FANTASY VII: ff7slotNN holds 15 saves of 0x10F4 bytes after a 9-byte header. Each starts with the
 * CRC-16 of its 4336 bytes from offset 4; Gil is at 0xB85 and GP at 0xCF7 (turtle-insect's FF7 editor). */
#define FF7_SIZE 65109u
#define FF7_SAVES 15
#define FF7_STEP 0x10F4u
static bool ff7_empty(const u8 *b, int s)
{
    const u8 *p = b + 9 + FF7_STEP * (u32)s;
    for (u32 i = 0; i < FF7_STEP; i++) if (p[i]) return false;
    return true;
}
static bool ff7_valid(const u8 *b, int s)
{
    size_t base = FF7_STEP * (size_t)s;
    return le16(b + 9 + base) == crc16_ff(b + 13 + base, 4336, false, SIZE_MAX);
}
static bool ff7_used(const u8 *b, int s)
{
    size_t base = FF7_STEP * (size_t)s;
    return ff7_valid(b, s) && le32(b + 0xB85 + base) <= 999999999u && le16(b + 0xCF7 + base) <= 9999;
}

static bool ff7_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = size == FF7_SIZE;
    int used = 0;
    for (int s = 0; ok && s < FF7_SAVES; s++) {
        if (ff7_empty(b, s)) continue;
        ok = ff7_used(b, s);
        used += ok;
    }
    if (!ok || !used) { set_err(err, errsz, "ff7slot*"); return false; }
    return true;
}

static int ff7_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0 || size != FF7_SIZE) return 0;
    Field *f = fields_alloc(2 * FF7_SAVES);
    if (!f) return -1;
    int k = 0;
    for (int s = 0; s < FF7_SAVES; s++) {
        if (ff7_empty(b, s) || !ff7_used(b, s)) continue;
        size_t base = FF7_STEP * (size_t)s;
        char id[16], label[48];
        snprintf(id, sizeof(id), "f%d_0", s);
        snprintf(label, sizeof(label), "Save %d Gil", s + 1);
        field_int(&f[k++], label, id, le32(b + 0xB85 + base), 0, 999999999, true);
        snprintf(id, sizeof(id), "f%d_1", s);
        snprintf(label, sizeof(label), "Save %d GP", s + 1);
        field_int(&f[k++], label, id, le16(b + 0xCF7 + base), 0, 9999, true);
    }
    *out = f;
    return k;
}

static void ff7_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0 || size != FF7_SIZE) return;
    for (int i = 0; i < n; i++) {
        int s, w;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "f%d_%d%c", &s, &w, &tail) != 2 || s < 0 ||
            s >= FF7_SAVES || w < 0 || w > 1 || f[i].value < 0 || f[i].value > (w ? 9999 : 999999999) || ff7_empty(b, s) ||
            !ff7_used(b, s)) continue;
        size_t base = FF7_STEP * (size_t)s;
        if (w) put16(b + 0xCF7 + base, (u16)f[i].value);
        else put32(b + 0xB85 + base, (u32)f[i].value);
        put16(b + 9 + base, crc16_ff(b + 13 + base, 4336, false, SIZE_MAX));
    }
}

/* FINAL FANTASY X: ffx_NNN, 26880 bytes. The CRC-16 of 0x48 to 0x6500 (with its own copy at 0x64FC read as
 * 0) is at 0x22 and 0x64FC; Gil is at 0x3D90 (turtle-insect's FF10 editor). */
#define FFX_SIZE 26880u
static u16 ffx_crc(const u8 *b) { return crc16_ff(b + 0x48, 0x6500 - 0x48, true, 0x64FC - 0x48); }
static bool ffx_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = size == FFX_SIZE && le16(b + 0x22) == le16(b + 0x64FC) && le16(b + 0x22) == ffx_crc(b) &&
              le32(b + 0x3D90) <= 999999999u;
    if (!ok) set_err(err, errsz, "ffx_*");
    return ok;
}
static int ffx_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0 || size != FFX_SIZE) return 0;
    Field *f = fields_alloc(1);
    if (!f) return -1;
    field_int(&f[0], "Gil", "x0", le32(b + 0x3D90), 0, 999999999, true);
    *out = f;
    return 1;
}
static void ffx_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0 || size != FFX_SIZE) return;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind != FIELD_INT || strcmp(f[i].id, "x0") || f[i].value < 0 || f[i].value > 999999999) continue;
        put32(b + 0x3D90, (u32)f[i].value);
        u16 c = ffx_crc(b);
        put16(b + 0x22, c);
        put16(b + 0x64FC, c);
    }
}

/* ---------- FINAL FANTASY XII THE ZODIAC AGE ---------- */
/* FFXII_NNN: "SAFH", the unpacked size, 9, then zlib. Unpacked, the CRC-32 of 8 to 0x10200 is at 0 and at
 * 0x10200, and Gil is at 8 (turtle-insect's FF12 editor). */
static bool ff12_data(const u8 *w, size_t wn, u8 **g, size_t *gn)
{
    const u8 *cg;
    if (!zb_body(w, wn, &cg, gn) || *gn < 0x10204) return false;
    *g = (u8 *)w + (cg - w);
    return true;
}
static bool ff12_ok(const u8 *g)
{
    u32 c = crc32_calc(g + 8, 0x10200 - 8);
    return le32(g) == c && le32(g + 0x10200) == c && le32(g + 8) <= 99999999u;
}
static bool ff12_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    u8 *w = NULL, *g = NULL;
    size_t wn = 0, gn = 0;
    bool ok = zb_unpack(&ZB_SAFH, b, size, &w, &wn) && ff12_data(w, wn, &g, &gn) && ff12_ok(g);
    free(w);
    if (!ok) set_err(err, errsz, "FFXII_*");
    return ok;
}
static bool ff12_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return zb_load(&ZB_SAFH, b, size, out, outn, err, errsz);
}
static bool ff12_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return zb_build(&ZB_SAFH, w, wn, out, outn, err, errsz);
}
static int ff12_fields(const u8 *w, size_t wn, int grp, Field **out)
{
    *out = NULL;
    u8 *g;
    size_t gn;
    if (grp != 0 || !ff12_data(w, wn, &g, &gn)) return 0;
    Field *f = fields_alloc(1);
    if (!f) return -1;
    field_int(&f[0], "Gil", "z0", le32(g + 8), 0, 99999999, true);
    *out = f;
    return 1;
}
static void ff12_apply(u8 *w, size_t wn, int grp, const Field *f, int n)
{
    u8 *g;
    size_t gn;
    if (grp != 0 || !ff12_data(w, wn, &g, &gn)) return;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind != FIELD_INT || strcmp(f[i].id, "z0") || f[i].value < 0 || f[i].value > 99999999) continue;
        put32(g + 8, (u32)f[i].value);
        u32 c = crc32_calc(g + 8, 0x10200 - 8);
        put32(g, c);
        put32(g + 0x10200, c);
    }
}

/* ---------- Kirby Star Allies ---------- */
/* savedata.dat: 4 MB; files 1 to 3 at 1, 2 and 3 MB, each a MessagePack map that starts with "meta"
 * (kirbysa.py by Ac_K in WerWolv's EdiZon configs). Each value is written as 02 02 04 d2 and a
 * big-endian 32-bit number. Lives (restPlayer) and point stars (pointStarNum) are found by the whole
 * run of bytes that holds both under StoryData.HeroData, which must appear exactly once in the file. */
#define KSA_SIZE 0x400000u
static const u8 KSA_HERO[] = "\xd9\x1fStorage.Data.StoryData.HeroData\x07\x92\x83\x01\xaarestPlayer\x02\x02\x04\xd2";
static const u8 KSA_STAR[] = "\x83\x01\xacpointStarNum\x02\x02\x04\xd2";
#define KSA_HERO_N (sizeof(KSA_HERO) - 1)
#define KSA_STAR_N (sizeof(KSA_STAR) - 1)

static bool ksa_slot(const u8 *b, int s) { return !memcmp(b + 0x100000u * (u32)(s + 1), "\x83\xa4meta", 6); }

/* Offset of the lives number in file s, or 0. */
static size_t ksa_find(const u8 *b, int s)
{
    const u8 *p = b + 0x100000u * (u32)(s + 1);
    size_t first = 0;
    if (count_pat(p, 0x100000, KSA_HERO, KSA_HERO_N, &first) != 1) return 0;
    size_t at = first + KSA_HERO_N;
    if (at + 4 + KSA_STAR_N + 4 > 0x100000 || memcmp(p + at + 4, KSA_STAR, KSA_STAR_N)) return 0;
    if (be32(p + at) > 255 || be32(p + at + 4 + KSA_STAR_N) > 99) return 0;
    return 0x100000u * (u32)(s + 1) + at;
}

static bool ksa_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = size == KSA_SIZE;
    int used = 0;
    for (int s = 0; ok && s < 3; s++) {
        if (!ksa_slot(b, s)) continue;
        ok = ksa_find(b, s) != 0;
        used += ok;
    }
    if (!ok || !used) { set_err(err, errsz, "savedata.dat"); return false; }
    return true;
}

static int ksa_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0 || size != KSA_SIZE) return 0;
    Field *f = fields_alloc(6);
    if (!f) return -1;
    int k = 0;
    for (int s = 0; s < 3; s++) {
        size_t at = ksa_slot(b, s) ? ksa_find(b, s) : 0;
        if (!at) continue;
        char id[16], label[48];
        snprintf(id, sizeof(id), "k%d_0", s);
        snprintf(label, sizeof(label), "File %d lives", s + 1);
        field_int(&f[k++], label, id, be32(b + at), 0, 255, true);
        snprintf(id, sizeof(id), "k%d_1", s);
        snprintf(label, sizeof(label), "File %d point stars", s + 1);
        field_int(&f[k++], label, id, be32(b + at + 4 + KSA_STAR_N), 0, 99, true);
    }
    *out = f;
    return k;
}

static void ksa_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0 || size != KSA_SIZE) return;
    for (int i = 0; i < n; i++) {
        int s, w;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "k%d_%d%c", &s, &w, &tail) != 2 || s < 0 || s > 2 ||
            w < 0 || w > 1 || f[i].value < 0 || f[i].value > (w ? 99 : 255) || !ksa_slot(b, s)) continue;
        size_t at = ksa_find(b, s);
        if (at) putbe32(b + at + (w ? 4 + KSA_STAR_N : 0), (u32)f[i].value);
    }
}

/* ---------- New Super Mario Bros. U Deluxe ---------- */

/* rp_savedata.dat, from DNA's EdiZon script: "RPSD", a CRC-32 (big-endian, at 0xC) of the 12 bytes
 * before it, then 6 files of 0x208 bytes, each ending with a CRC-32 of its first 0x204 bytes. The
 * lives are 5 bytes at 0xC in a file; the script writes the same count to all 5, and so does this. */
#define NSM_SIZE 49780u
#define NSM_FILES 6
#define NSM_STEP 0x208u
static const u8 *nsm_file(const u8 *b, int s) { return b + 0x10 + NSM_STEP * (u32)s; }
static bool nsm_ok(const u8 *b, int s) { const u8 *p = nsm_file(b, s); return be32(p + 0x204) == crc32_calc(p, 0x204); }
static bool nsm_used(const u8 *b, int s)
{
    const u8 *p = nsm_file(b, s);
    for (u32 i = 0; i < 0x204; i++) if (p[i]) return true;
    return false;
}
static bool nsm_lives_ok(const u8 *b, int s)
{
    for (int i = 0; i < 5; i++) if (nsm_file(b, s)[0xC + i] > 99) return false;
    return true;
}

static bool nsmbud_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    bool ok = size == NSM_SIZE && !memcmp(b, "RPSD", 4) && be32(b + 0xC) == crc32_calc(b, 0xC);
    int used = 0;
    for (int s = 0; ok && s < NSM_FILES; s++) {
        ok = nsm_ok(b, s);
        if (ok && nsm_used(b, s)) { ok = nsm_lives_ok(b, s); used++; }
    }
    if (!ok || !used) { set_err(err, errsz, "rp_savedata.dat"); return false; }
    return true;
}

static int nsmbud_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0 || size != NSM_SIZE) return 0;
    Field *f = fields_alloc(NSM_FILES);
    if (!f) return -1;
    int k = 0;
    for (int s = 0; s < NSM_FILES; s++) {
        if (!nsm_used(b, s) || !nsm_lives_ok(b, s)) continue;
        int v = nsm_file(b, s)[0xC];
        char id[16], label[32];
        snprintf(id, sizeof(id), "u%d", s);
        snprintf(label, sizeof(label), "File %d lives", s + 1);
        field_int(&f[k++], label, id, v, v < 1 ? v : 1, 99, true);
    }
    *out = f;
    return k;
}

static void nsmbud_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0 || size != NSM_SIZE) return;
    for (int i = 0; i < n; i++) {
        int s;
        char tail;
        if (!f[i].changed || f[i].kind != FIELD_INT || sscanf(f[i].id, "u%d%c", &s, &tail) != 1 || s < 0 || s >= NSM_FILES ||
            f[i].value < 1 || f[i].value > 99 || !nsm_used(b, s)) continue;
        u8 *p = b + 0x10 + NSM_STEP * (u32)s;
        memset(p + 0xC, (int)f[i].value, 5);
        putbe32(p + 0x204, crc32_calc(p, 0x204));
    }
}

/* ---------- one GameMod for each game ---------- */

#define BINMOD(id, title, ng, note, ...) \
    static const char *const GN_##id[] = { __VA_ARGS__ }; \
    static bool id##_check(const u8 *b, size_t s, char *e, size_t es) { return bin_check(&B_##id, b, s, e, es); } \
    static int id##_fields(const u8 *b, size_t s, int g, Field **o) { return bin_fields(&B_##id, b, s, g, o); } \
    static void id##_apply(u8 *b, size_t s, int g, const Field *f, int n) { bin_apply(&B_##id, b, s, g, f, n); } \
    const GameMod MOD_MG_##id = { title, ng, GN_##id, id##_check, id##_fields, id##_apply, "Max all", note, NULL, NULL };
#define NOSUM "This save has no checksum to fix."
BINMOD(BAYO1, "Bayonetta", 1, NOSUM, "Halos and items")
BINMOD(BAYO2, "Bayonetta 2", 1, NOSUM, "Halos and items")
BINMOD(DKTF, "Donkey Kong Country: Tropical Freeze", 1, "The save's CRC-32 is fixed when it saves.", "Coins and items")
BINMOD(DISG1, "Disgaea 1 Complete", 1, NOSUM, "HL")
BINMOD(FEW, "Fire Emblem Warriors", 2, NOSUM, "Gold", "Materials")
BINMOD(PPT, "Puyo Puyo Tetris", 1, "The save's CRC is fixed when it saves.", "Credits")
BINMOD(PPTEU, "Puyo Puyo Tetris", 1, "The save's CRC is fixed when it saves.", "Credits")
BINMOD(SDBH, "SUPER DRAGON BALL HEROES WORLD MISSION", 1, NOSUM, "Zeni and tickets")
BINMOD(SDBHJ, "SUPER DRAGON BALL HEROES WORLD MISSION", 1, NOSUM, "Zeni and tickets")
BINMOD(SBR, "Super Bomberman R", 1, NOSUM, "Coins")
BINMOD(TLC, "The Lost Child", 1, NOSUM, "Karma and money")
BINMOD(WOFF, "WORLD OF FINAL FANTASY MAXIMA", 1, "The save's 25 block checksums are fixed when it saves.", "Gil")
BINMOD(NYAN, "Futari de! Nyanko Daisensou", 2, NOSUM, "Cat Cans and XP", "Items and tickets")

#define GVMOD(id, title, group, ld, bd) \
    static const char *const GN_##id[] = { group }; \
    static bool id##_check(const u8 *b, size_t s, char *e, size_t es) { return gv_check(&G_##id, b, s, e, es); } \
    static int id##_fields(const u8 *b, size_t s, int g, Field **o) { return gv_fields(&G_##id, b, s, g, o); } \
    static void id##_apply(u8 *b, size_t s, int g, const Field *f, int n) { gv_apply(&G_##id, b, s, g, f, n); } \
    const GameMod MOD_MG_##id = { title, 1, GN_##id, id##_check, id##_fields, id##_apply, "Max all", \
                                  "This save has no checksum.", ld, bd };
GVMOD(BD2, "Bravely Default II", "Money", gv_load, gv_build)
GVMOD(DXM, "DAEMON X MACHINA", "Credits", NULL, NULL)

#define OWNMOD(id, title, group, pre, note, ld, bd) \
    static const char *const GN_##id[] = { group }; \
    const GameMod MOD_MG_##id = { title, 1, GN_##id, pre##_check, pre##_fields, pre##_apply, "Max all", note, ld, bd };
OWNMOD(DSR, "DARK SOULS: REMASTERED", "Souls", dsr, "Each character's MD5 is fixed when it saves.", NULL, NULL)
OWNMOD(FF7, "FINAL FANTASY VII", "Gil and GP", ff7, "Each save's CRC-16 is fixed when it saves.", NULL, NULL)
OWNMOD(FFX, "FINAL FANTASY X", "Gil", ffx, "The save's CRC-16 is fixed when it saves.", NULL, NULL)
OWNMOD(FF12, "FINAL FANTASY XII THE ZODIAC AGE", "Gil", ff12, "The CRC-32 is fixed and the save packed again in the same space.",
       ff12_load, ff12_build)
OWNMOD(KSA, "Kirby Star Allies", "Lives and point stars", ksa, NOSUM, NULL, NULL)
OWNMOD(NSMBUD, "New Super Mario Bros. U Deluxe", "Lives", nsmbud, "Each file's CRC-32 is fixed when it saves.", NULL, NULL)

static const struct { GameKind kind; const GameMod *mod; const char *name, *files, *note; } MG_ALL[] = {
    { GAME_HAT, &MOD_MG_HAT, "hat", "A Hat in Time GameState",
      "Edit collectables changes Pons and Rift Tokens in each slot of the GameState file, and fixes its CRC-32." },
    { GAME_BAYO1, &MOD_MG_BAYO1, "bayo1", "data00",
      "Edit collectables changes Halos and item counts in data00. No checksum to fix." },
    { GAME_BAYO2, &MOD_MG_BAYO2, "bayo2", "save0*.sav",
      "Edit collectables changes Halos and item counts in save0000.sav. No checksum to fix." },
    { GAME_BD2, &MOD_MG_BD2, "bd2", "SaveGameData*",
      "Edit collectables changes money in each SaveGameData file. The save is unpacked, then packed again with zlib in the same space, so the file keeps its size." },
    { GAME_DSR, &MOD_MG_DSR, "dsr", "DRAKS*.sl2",
      "Edit collectables changes each character's Souls in DRAKS0005.sl2 and fixes that character's MD5." },
    { GAME_DXM, &MOD_MG_DXM, "dxm", "Slot*",
      "Edit collectables changes Credits in each Slot file. No checksum to fix." },
    { GAME_DISG1, &MOD_MG_DISG1, "disg1", "save.0*",
      "Edit collectables changes HL in each save.0NN file. No checksum to fix." },
    { GAME_DKTF, &MOD_MG_DKTF, "dktf", "save.bin",
      "Edit collectables changes Banana Coins and the items bought from Funky in save.bin, and fixes its CRC-32." },
    { GAME_FEW, &MOD_MG_FEW, "few", "scenario*",
      "Edit collectables changes Gold and all 203 materials in each scenario file. No checksum to fix." },
    { GAME_FF7, &MOD_MG_FF7, "ff7", "ff7slot*",
      "Edit collectables changes Gil and GP in each save of an ff7slot file, and fixes that save's CRC-16." },
    { GAME_FFX, &MOD_MG_FFX, "ffx", "ffx_*",
      "Edit collectables changes Gil in each FINAL FANTASY X save (ffx_NNN) and fixes its CRC-16. FINAL FANTASY X-2 saves aren't edited." },
    { GAME_FF12, &MOD_MG_FF12, "ff12", "FFXII_*",
      "Edit collectables changes Gil in each FFXII save and fixes its CRC-32. The save is unpacked, then packed again with zlib in the same space." },
    { GAME_KSA, &MOD_MG_KSA, "ksa", "savedata.dat",
      "Edit collectables changes lives and point stars in each story file of savedata.dat. No checksum to fix." },
    { GAME_NSMBUD, &MOD_MG_NSMBUD, "nsmbud", "rp_savedata.dat",
      "Edit collectables changes the lives in each file of rp_savedata.dat and fixes that file's CRC-32." },
    { GAME_PPT, &MOD_MG_PPT, "ppt", "data.bin",
      "Edit collectables changes Credits in data.bin and fixes its CRC." },
    { GAME_PPTEU, &MOD_MG_PPTEU, "ppteu", "data.bin",
      "Edit collectables changes Credits in data.bin and fixes its CRC." },
    { GAME_SDBH, &MOD_MG_SDBH, "sdbh", "save_play_data.dat",
      "Edit collectables changes Zeni and the three ticket counts in save_play_data.dat. No checksum to fix." },
    { GAME_SDBHJ, &MOD_MG_SDBHJ, "sdbhj", "save_play_data.dat",
      "Edit collectables changes Zeni and the three ticket counts in save_play_data.dat. No checksum to fix." },
    { GAME_SBR, &MOD_MG_SBR, "sbr", "systemData",
      "Edit collectables changes coins in systemData. No checksum to fix." },
    { GAME_TLC, &MOD_MG_TLC, "tlc", "MySaveData*",
      "Edit collectables changes the three karma counts and money in each MySaveData file. No checksum to fix." },
    { GAME_WOFF, &MOD_MG_WOFF, "woff", "gamedata",
      "Edit collectables changes Gil in gamedata and fixes all 25 block checksums." },
    { GAME_NYAN, &MOD_MG_NYAN, "nyan", "savedata",
      "Edit collectables changes Cat Cans, XP, the six battle items and the two gacha ticket counts in savedata. No checksum to fix." },
};
#define MG_COUNT (sizeof(MG_ALL) / sizeof(*MG_ALL))

const GameMod *more_mod(GameKind kind, const char **files)
{
    for (size_t i = 0; i < MG_COUNT; i++)
        if (MG_ALL[i].kind == kind) {
            if (files) *files = MG_ALL[i].files;
            return MG_ALL[i].mod;
        }
    return NULL;
}

const char *more_note(GameKind kind)
{
    for (size_t i = 0; i < MG_COUNT; i++) if (MG_ALL[i].kind == kind) return MG_ALL[i].note;
    return NULL;
}

const GameMod *more_by_name(const char *name)
{
    for (size_t i = 0; i < MG_COUNT; i++) if (!strcmp(MG_ALL[i].name, name)) return MG_ALL[i].mod;
    return NULL;
}

void more_md5(const u8 *p, size_t n, u8 out[16]) { md5(p, n, out); }
