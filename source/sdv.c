// Stardew Valley: the farm save (a file named like Name_123456789 in a folder of the same name)
// is plain XML written by .NET's XmlSerializer, with no checksum. Element names are the game's
// own field names (the Farmer and SaveGame classes) and were checked against two saves from
// Viren070/NX_Saves (game 1.4.4, one indented and one on a single line).
// Only values inside the host player's <player> element (and the farm's golden walnuts) are
// changed. While the editor is open, each value it may change gets spaces after its digits so a
// longer number fits; saving takes those spaces out again, so a save that wasn't changed is
// written back byte for byte. SaveGameInfo (the load screen's summary) isn't touched, so the load
// screen shows the old money until the game saves again.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDV_MIN_SIZE 64
#define SDV_MAX_SIZE (48u << 20)
#define SDV_W        20           /* room for any value while editing */
#define SDV_MAX_SLOTS 32

enum { G_MONEY, G_SKILLS, NGROUPS };

typedef struct { const char *tag, *name; s64 min, max; bool bulk; int group; } Item;

/* Children of <player>. */
static const Item ITEMS[] = {
    { "money", "Money (gold)", 0, 99999999, true, G_MONEY },
    { "totalMoneyEarned", "Total money earned", 0, 2000000000, false, G_MONEY },
    { "clubCoins", "Qi Club coins", 0, 999999999, true, G_MONEY },
    { "qiGems", "Qi Gems", 0, 9999, true, G_MONEY },
    { "maxHealth", "Max health", 1, 999, false, G_MONEY },
    { "maxStamina", "Max energy", 1, 999, false, G_MONEY },
    { "deepestMineLevel", "Deepest mine level", 0, 999, false, G_MONEY },
    { "farmingLevel", "Farming level", 0, 10, true, G_SKILLS },
    { "fishingLevel", "Fishing level", 0, 10, true, G_SKILLS },
    { "foragingLevel", "Foraging level", 0, 10, true, G_SKILLS },
    { "miningLevel", "Mining level", 0, 10, true, G_SKILLS },
    { "combatLevel", "Combat level", 0, 10, true, G_SKILLS },
    { "luckLevel", "Luck level", 0, 10, false, G_SKILLS },
};
#define NITEMS ((int)(sizeof(ITEMS) / sizeof(*ITEMS)))
/* Children of <SaveGame> (game 1.5 and later). */
#define ROOT_WALNUTS NITEMS
/* <experiencePoints> holds one <int> per skill in this order. */
static const char *const XP_SKILL[6] = { "farmingLevel", "fishingLevel", "foragingLevel", "miningLevel", "combatLevel", "luckLevel" };
#define XP_BASE (NITEMS + 1)
/* Experience the game needs for each level (Farmer.checkForLevelGain). */
static const s64 XP_FOR[11] = { 0, 100, 380, 770, 1300, 2150, 3300, 4800, 6900, 10000, 15000 };

typedef struct { int key; size_t off, len; } Slot; /* the text between <tag> and </tag> */

static bool name_is(const u8 *p, size_t l, const char *s) { return strlen(s) == l && !memcmp(p, s, l); }

/* Finds the values the editor may change. Returns how many, or -1 if the XML is cut short. */
static int scan(const u8 *b, size_t n, Slot *out, int cap)
{
    int depth = 0, k = 0, players = 0;
    bool in_player = false;   /* inside the first <player> */
    bool in_xp = false;
    int xp_i = 0;
    size_t i = 0;
    while (i < n) {
        const u8 *lt = memchr(b + i, '<', n - i);
        if (!lt) break;
        i = (size_t)(lt - b);
        if (i + 1 >= n) return -1;
        u8 c = b[i + 1];
        if (c == '?' || c == '!') { /* declaration, comment or CDATA: skip to its end */
            const char *end = c == '?' ? "?>" : (i + 3 < n && b[i + 2] == '-' && b[i + 3] == '-') ? "-->" :
                              (i + 8 < n && !memcmp(b + i + 2, "[CDATA[", 7)) ? "]]>" : ">";
            size_t el = strlen(end), j = i + 2;
            while (j + el <= n && memcmp(b + j, end, el)) j++;
            if (j + el > n) return -1;
            i = j + el;
            continue;
        }
        const u8 *gt = memchr(b + i, '>', n - i);
        if (!gt) return -1;
        size_t tag_end = (size_t)(gt - b); /* the '>' */
        if (c == '/') {
            size_t s = i + 2, e = s;
            while (e < tag_end && b[e] != ' ' && b[e] != '\t' && b[e] != '\r' && b[e] != '\n') e++;
            if (depth == 3 && in_xp && name_is(b + s, e - s, "experiencePoints")) in_xp = false;
            if (depth == 2 && in_player && name_is(b + s, e - s, "player")) in_player = false;
            depth--;
            if (depth < 0) return -1;
            i = tag_end + 1;
            continue;
        }
        size_t s = i + 1, e = s;
        while (e < tag_end && b[e] != ' ' && b[e] != '\t' && b[e] != '\r' && b[e] != '\n' && b[e] != '/') e++;
        bool self = tag_end > i && b[tag_end - 1] == '/';
        if (!self) depth++;
        if (!self && depth == 2 && name_is(b + s, e - s, "player") && players++ == 0) in_player = true;
        int key = -1;
        if (!self && depth == 3 && in_player) {
            for (int q = 0; q < NITEMS; q++) if (name_is(b + s, e - s, ITEMS[q].tag)) key = q;
            if (name_is(b + s, e - s, "experiencePoints")) { in_xp = true; xp_i = 0; }
        } else if (!self && depth == 2 && name_is(b + s, e - s, "goldenWalnuts")) {
            key = ROOT_WALNUTS;
        } else if (!self && depth == 4 && in_xp && name_is(b + s, e - s, "int")) {
            if (xp_i < 6) key = XP_BASE + xp_i;
            xp_i++;
        }
        i = tag_end + 1;
        if (key >= 0) {
            const u8 *close = memchr(b + i, '<', n - i);
            if (!close) return -1;
            size_t len = (size_t)(close - b) - i;
            bool dup = false;
            for (int q = 0; q < k; q++) if (out[q].key == key) dup = true;
            if (!dup && k < cap) out[k++] = (Slot){ key, i, len };
        }
    }
    return depth == 0 && players > 0 ? k : -1;
}

static bool slot_int(const u8 *b, const Slot *s, s64 *v)
{
    char t[32];
    size_t l = s->len;
    while (l && b[s->off + l - 1] == ' ') l--;
    if (l == 0 || l >= sizeof(t)) return false;
    memcpy(t, b + s->off, l);
    t[l] = '\0';
    size_t i = t[0] == '-' ? 1 : 0;
    if (!t[i]) return false;
    s64 x = 0;
    for (; t[i]; i++) {
        if (t[i] < '0' || t[i] > '9' || x > 99999999999999999LL) return false;
        x = x * 10 + (t[i] - '0');
    }
    *v = t[0] == '-' ? -x : x;
    return true;
}

static bool slot_set(u8 *b, const Slot *s, s64 v)
{
    char t[32];
    int l = snprintf(t, sizeof(t), "%lld", (long long)v);
    if (l <= 0 || (size_t)l > s->len) return false;
    memcpy(b + s->off, t, (size_t)l);
    memset(b + s->off + l, ' ', s->len - (size_t)l);
    return true;
}

static const Slot *find_slot(const Slot *s, int n, int key)
{
    for (int i = 0; i < n; i++) if (s[i].key == key) return &s[i];
    return NULL;
}

static bool sdv_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    size_t start = size >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF ? 3 : 0;
    Slot s[SDV_MAX_SLOTS];
    if (size < SDV_MIN_SIZE || size > SDV_MAX_SIZE || memcmp(b + start, "<?xml", 5) != 0) {
        snprintf(err, errsz, "This isn't a Stardew Valley farm save: it should be XML text.");
        return false;
    }
    size_t look = size - start < 400 ? size - start : 400;
    bool sg = false;
    for (size_t i = start; i + 9 <= start + look; i++) if (!memcmp(b + i, "<SaveGame", 9)) sg = true;
    int k = sg ? scan(b, size, s, SDV_MAX_SLOTS) : -1;
    s64 v;
    const Slot *m = k > 0 ? find_slot(s, k, 0) : NULL;
    if (!sg || k <= 0 || !m || !slot_int(b, m, &v)) {
        snprintf(err, errsz, "This file isn't a farm save the editor understands (no <SaveGame> with a player and money). "
                 "SaveGameInfo and _old files are summaries and backups; pick the file named like the farm folder.");
        return false;
    }
    return true;
}

/* The work buffer: each value gets spaces after it up to SDV_W characters. */
static bool sdv_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    Slot s[SDV_MAX_SLOTS];
    int k = scan(b, size, s, SDV_MAX_SLOTS);
    if (k <= 0) { snprintf(err, errsz, "The save's XML couldn't be read."); return false; }
    for (int i = 0; i < k; i++)
        if (s[i].len && b[s[i].off + s[i].len - 1] == ' ') { snprintf(err, errsz, "A value in this save ends with a space, which the editor doesn't expect."); return false; }
    u8 *w = malloc(size + (size_t)k * SDV_W);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    size_t r = 0, o = 0;
    /* scan() returns slots in file order */
    for (int i = 0; i < k; i++) {
        size_t end = s[i].off + s[i].len;
        memcpy(w + o, b + r, end - r);
        o += end - r;
        r = end;
        if (s[i].len < SDV_W) { memset(w + o, ' ', SDV_W - s[i].len); o += SDV_W - s[i].len; }
    }
    memcpy(w + o, b + r, size - r);
    o += size - r;
    *out = w;
    *outn = o;
    return true;
}

static bool sdv_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    Slot s[SDV_MAX_SLOTS];
    int k = scan(w, wn, s, SDV_MAX_SLOTS);
    if (k <= 0) { snprintf(err, errsz, "The edited save couldn't be read back."); return false; }
    u8 *o = malloc(wn ? wn : 1);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    size_t r = 0, n = 0;
    for (int i = 0; i < k; i++) {
        size_t l = s[i].len;
        while (l && w[s[i].off + l - 1] == ' ') l--;
        size_t keep_end = s[i].off + l;
        memcpy(o + n, w + r, keep_end - r);
        n += keep_end - r;
        r = s[i].off + s[i].len;
    }
    memcpy(o + n, w + r, wn - r);
    n += wn - r;
    *out = o;
    *outn = n;
    return true;
}

static int sdv_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    Slot s[SDV_MAX_SLOTS];
    int k = scan(b, size, s, SDV_MAX_SLOTS);
    if (k <= 0) return 0;
    Field *f = fields_alloc(NITEMS + 1);
    if (!f) return -1;
    int c = 0;
    s64 v;
    for (int i = 0; i < NITEMS; i++) {
        const Slot *x = find_slot(s, k, i);
        if (ITEMS[i].group != g || !x || !slot_int(b, x, &v)) continue;
        s64 lo = v < ITEMS[i].min ? v : ITEMS[i].min, hi = v > ITEMS[i].max ? v : ITEMS[i].max;
        field_int(&f[c++], ITEMS[i].name, ITEMS[i].tag, v, lo, hi, ITEMS[i].bulk);
    }
    const Slot *x = find_slot(s, k, ROOT_WALNUTS);
    if (g == G_MONEY && x && slot_int(b, x, &v))
        field_int(&f[c++], "Golden Walnuts", "goldenWalnuts", v, v < 0 ? v : 0, v > 130 ? v : 130, true);
    if (c == 0) { free(f); return 0; }
    *out = f;
    return c;
}

static void sdv_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    Slot s[SDV_MAX_SLOTS];
    int k = scan(b, size, s, SDV_MAX_SLOTS);
    if (k <= 0) return;
    for (int i = 0; i < n; i++) {
        const Field *x = &f[i];
        if (!x->changed || x->kind != FIELD_INT || x->value < x->min || x->value > x->max) continue;
        int key = -1;
        for (int q = 0; q < NITEMS; q++) if (ITEMS[q].group == g && !strcmp(ITEMS[q].tag, x->id)) key = q;
        if (g == G_MONEY && !strcmp(x->id, "goldenWalnuts")) key = ROOT_WALNUTS;
        const Slot *sl = key >= 0 ? find_slot(s, k, key) : NULL;
        if (!sl || !slot_set(b, sl, x->value)) continue;
        if (g != G_SKILLS || x->value < 0 || x->value > 10) continue;
        /* A level goes with the experience it takes, or the game would lower it again. */
        for (int q = 0; q < 6; q++) {
            if (strcmp(XP_SKILL[q], x->id)) continue;
            const Slot *xs = find_slot(s, k, XP_BASE + q);
            s64 xp;
            if (!xs || !slot_int(b, xs, &xp)) break;
            s64 lo = XP_FOR[x->value], hi = x->value < 10 ? XP_FOR[x->value + 1] - 1 : xp > lo ? xp : lo;
            if (xp < lo || xp > hi) slot_set(b, xs, lo);
        }
    }
}

static const char *const SDV_GROUPS[] = { "Money and stats", "Skills" };
_Static_assert(sizeof(SDV_GROUPS) / sizeof(*SDV_GROUPS) == NGROUPS, "groups");

const GameMod MOD_STARDEW = { "Stardew Valley", NGROUPS, SDV_GROUPS, sdv_check, sdv_fields, sdv_apply, "Max all",
    "Stardew saves have no checksum. The load screen shows the old money until you save in the game. Skill levels "
    "set here skip the profession choice for those levels.",
    sdv_load, sdv_build };
