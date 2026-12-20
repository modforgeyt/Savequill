// Games that save plain JSON text with no checksum:
//  - Cuphead: cuphead_player_data_v1_slot_0.sav to _2.sav, compact JSON padded with zero bytes to
//    64 KB (Unity's JsonUtility). Names are the game's own field names.
//  - Enter the Gungeon: SlotA.save and the other slots, compact JSON (the Switch version doesn't
//    encrypt it). Hegemony Credits are the META_CURRENCY stat, kept per character and added up by
//    the game; the editor puts the whole amount on the first character, like the game does when
//    credits are spent.
//  - Slay the Spire: preferences/STSDataVagabond, STSDataTheSilent, STSDataDefect and
//    STSDataWatcher, indented JSON where every value is a string.
//  - Moonlighter: gameslot, compact JSON with every game slot's gold (below).
// All four were checked against saves from Viren070/NX_Saves. While the editor is open the text
// gets spaces after its end, which make room when a value or list grows; saving takes them out,
// so an unchanged save is written back byte for byte.
#include "jsongames.h"
#include "hexedit.h"
#include "jsontext.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- shared helpers ---------- */

static size_t trailing_spaces(const u8 *b, size_t n)
{
    size_t k = 0;
    while (k < n && b[n - 1 - k] == ' ') k++;
    return k;
}

/* The length of the text without the room added for editing. */
static size_t text_end(const u8 *b, size_t n) { return n - trailing_spaces(b, n); }

/* Puts text in place of b[off, off+len), using the room at the end. */
static bool replace(u8 *b, size_t size, size_t off, size_t len, const char *text)
{
    size_t tl = strlen(text), e = text_end(b, size);
    if (off > e || len > e - off) return false;
    if (tl > len && tl - len > size - e) return false;
    memmove(b + off + tl, b + off + len, e - off - len);
    memcpy(b + off, text, tl);
    size_t ne = e - len + tl;
    if (ne < size) memset(b + ne, ' ', size - ne);
    return true;
}

static bool load_room(const u8 *b, size_t size, size_t room, u8 **out, size_t *outn, char *err, size_t errsz)
{
    if (size && b[size - 1] == ' ') { snprintf(err, errsz, "This save ends with a space, which the editor doesn't expect."); return false; }
    u8 *w = malloc(size + room);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(w, b, size);
    memset(w + size, ' ', room);
    *out = w;
    *outn = size + room;
    return true;
}

static bool build_trim(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    size_t n = text_end(w, wn);
    u8 *o = malloc(n ? n : 1);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, w, n);
    *out = o;
    *outn = n;
    return true;
}

static bool get_int(const u8 *b, size_t n, const char *path, s64 *v)
{
    JtTok t;
    return jt_find(b, n, path, &t) && jt_int(b, &t, v);
}

static bool get_bool(const u8 *b, size_t n, const char *path, s64 *v)
{
    JtTok t;
    if (!jt_find(b, n, path, &t)) return false;
    if (t.len == 4 && !memcmp(b + t.off, "true", 4)) { *v = 1; return true; }
    if (t.len == 5 && !memcmp(b + t.off, "false", 5)) { *v = 0; return true; }
    return false;
}

static bool set_path(u8 *b, size_t size, const char *path, const char *text)
{
    JtTok t;
    return jt_find(b, text_end(b, size), path, &t) && replace(b, size, t.off, t.len, text);
}

/* Reads up to cap whole numbers from the array token t. -1 if it isn't an array of numbers. */
static int int_array(const u8 *b, const JtTok *t, s64 *out, int cap)
{
    size_t p = t->off, e = t->off + t->len;
    if (t->len < 2 || b[p] != '[' || b[e - 1] != ']') return -1;
    p = jt_ws(b, e - 1, p + 1);
    int k = 0;
    if (p == e - 1) return 0;
    while (p < e - 1) {
        size_t q = jt_value_end(b, e - 1, p);
        if (!q || q <= p) return -1;
        JtTok v = { p, q - p };
        s64 x;
        if (!jt_int(b, &v, &x)) return -1;
        if (k < cap) out[k] = x;
        k++;
        p = jt_ws(b, e - 1, q);
        if (p < e - 1) {
            if (b[p] != ',') return -1;
            p = jt_ws(b, e - 1, p + 1);
        }
    }
    return k;
}

/* ---------- Cuphead ---------- */

enum { CG_MAIN, CG_ITEMS, CUP_GROUPS };

/* Every weapon, super and charm owned in the "200 Percent Save" from Viren070/NX_Saves (the base
 * game; the IDs are the game's own). */
static const s64 CUP_WEAPONS[] = { 1456773641, 1457006169, 1466518900, 1456773649, 1466416941, 1492758857,
                                   1467024095, 1460621839 };
static const s64 CUP_SUPERS[] = { 1456815409, 1495012282, 1467617939 };
static const s64 CUP_CHARMS[] = { 1461001046, 1487051212, 1460880866, 1460832742, 1500641115, 1500621999 };
static const struct { const char *key; const s64 *ids; int n; } CUP_LISTS[3] = {
    { "_weapons", CUP_WEAPONS, (int)(sizeof(CUP_WEAPONS) / sizeof(*CUP_WEAPONS)) },
    { "_supers", CUP_SUPERS, (int)(sizeof(CUP_SUPERS) / sizeof(*CUP_SUPERS)) },
    { "_charms", CUP_CHARMS, (int)(sizeof(CUP_CHARMS) / sizeof(*CUP_CHARMS)) },
};
static const char *const CUP_PLAYERS[2] = { "playerOne", "playerTwo" };
#define CUP_ROOM 4096
#define CUP_MAXLIST 64

static bool cup_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    const u8 *z = size == CUP_FILE_SIZE ? memchr(b, 0, size) : NULL;
    size_t t = z ? (size_t)(z - b) : 0;
    bool zeros = z != NULL;
    for (size_t i = t; zeros && i < size; i++) if (b[i]) zeros = false;
    s64 v;
    if (!zeros || t < 2 || b[0] != '{' || !get_int(b, t, "inventories/playerOne/money", &v)) {
        snprintf(err, errsz, "This isn't a Cuphead player save: it should be 64 KB of JSON text with the coins in it.");
        return false;
    }
    return true;
}

static bool cup_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    const u8 *z = memchr(b, 0, size);
    return load_room(b, z ? (size_t)(z - b) : size, CUP_ROOM, out, outn, err, errsz);
}

static bool cup_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    size_t n = text_end(w, wn);
    if (n >= CUP_FILE_SIZE) { snprintf(err, errsz, "The save would be bigger than the game's 64 KB slot."); return false; }
    u8 *o = calloc(1, CUP_FILE_SIZE);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(o, w, n);
    *out = o;
    *outn = CUP_FILE_SIZE;
    return true;
}

/* How many of the known items player p owns, out of how many; -1 if a list can't be read. */
static int cup_owned(const u8 *b, size_t n, int p, int *total)
{
    int have = 0;
    *total = 0;
    for (int l = 0; l < 3; l++) {
        char path[64];
        snprintf(path, sizeof(path), "inventories/%s/%s", CUP_PLAYERS[p], CUP_LISTS[l].key);
        JtTok t;
        s64 ids[CUP_MAXLIST];
        int c = jt_find(b, n, path, &t) ? int_array(b, &t, ids, CUP_MAXLIST) : -1;
        if (c < 0 || c > CUP_MAXLIST) return -1;
        for (int i = 0; i < CUP_LISTS[l].n; i++) {
            for (int j = 0; j < c; j++) if (ids[j] == CUP_LISTS[l].ids[i]) { have++; break; }
        }
        *total += CUP_LISTS[l].n;
    }
    return have;
}

static const struct { const char *path, *name; } CUP_SWITCHES[] = {
    { "_isHardModeAvailable", "Expert difficulty" },
    { "unlockedBlackAndWhite", "Black and white filter" },
    { "unlocked2Strip", "Two-strip color filter" },
};

static int cup_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    size_t n = text_end(b, size);
    Field *f = fields_alloc(6);
    if (!f) return -1;
    int k = 0;
    s64 v;
    if (g == CG_MAIN) {
        if (get_int(b, n, "inventories/playerOne/money", &v))
            field_int(&f[k++], "Coins (Cuphead)", "inventories/playerOne/money", v, v < 0 ? v : 0, v > 99 ? v : 99, true);
        if (get_int(b, n, "inventories/playerTwo/money", &v))
            field_int(&f[k++], "Coins (Mugman, two players)", "inventories/playerTwo/money", v, v < 0 ? v : 0, v > 99 ? v : 99, false);
        for (size_t i = 0; i < sizeof(CUP_SWITCHES) / sizeof(*CUP_SWITCHES); i++) {
            if (!get_bool(b, n, CUP_SWITCHES[i].path, &v)) continue;
            field_int(&f[k], CUP_SWITCHES[i].name, CUP_SWITCHES[i].path, v, 0, 1, true);
            f[k++].kind = FIELD_BOOL;
        }
    } else if (g == CG_ITEMS) {
        for (int p = 0; p < 2; p++) {
            int total, have = cup_owned(b, n, p, &total);
            if (have < 0) continue;
            char label[96];
            snprintf(label, sizeof(label), "%s: every weapon, super and charm (%d of %d now)",
                     p ? "Mugman (two players)" : "Cuphead", have, total);
            if (have == total) {
                memset(&f[k], 0, sizeof(f[k]));
                snprintf(f[k].label, sizeof(f[k].label), "%s", label);
                snprintf(f[k].text, sizeof(f[k].text), "All owned");
                f[k++].kind = FIELD_TEXT;
            } else {
                field_int(&f[k], label, CUP_PLAYERS[p], 0, 0, 1, true);
                f[k++].kind = FIELD_BOOL;
            }
        }
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

static void cup_give_all(u8 *b, size_t size, int p)
{
    for (int l = 0; l < 3; l++) {
        char path[64], text[CUP_MAXLIST * 12 + 8];
        snprintf(path, sizeof(path), "inventories/%s/%s", CUP_PLAYERS[p], CUP_LISTS[l].key);
        JtTok t;
        s64 ids[CUP_MAXLIST];
        int c = jt_find(b, text_end(b, size), path, &t) ? int_array(b, &t, ids, CUP_MAXLIST) : -1;
        if (c < 0 || c > CUP_MAXLIST - CUP_LISTS[l].n) continue;
        for (int i = 0; i < CUP_LISTS[l].n; i++) {
            bool got = false;
            for (int j = 0; j < c; j++) if (ids[j] == CUP_LISTS[l].ids[i]) got = true;
            if (!got) ids[c++] = CUP_LISTS[l].ids[i];
        }
        size_t o = 0;
        text[o++] = '[';
        for (int j = 0; j < c; j++) o += (size_t)snprintf(text + o, sizeof(text) - o, j ? ",%lld" : "%lld", (long long)ids[j]);
        text[o++] = ']';
        text[o] = '\0';
        replace(b, size, t.off, t.len, text);
    }
}

static void cup_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    char text[32];
    for (int i = 0; i < n; i++) {
        const Field *x = &f[i];
        if (!x->changed || x->value < x->min || x->value > x->max) continue;
        if (g == CG_MAIN && x->kind == FIELD_INT &&
            (!strcmp(x->id, "inventories/playerOne/money") || !strcmp(x->id, "inventories/playerTwo/money"))) {
            snprintf(text, sizeof(text), "%lld", (long long)x->value);
            set_path(b, size, x->id, text);
        } else if (g == CG_MAIN && x->kind == FIELD_BOOL) {
            for (size_t q = 0; q < sizeof(CUP_SWITCHES) / sizeof(*CUP_SWITCHES); q++)
                if (!strcmp(x->id, CUP_SWITCHES[q].path)) set_path(b, size, x->id, x->value ? "true" : "false");
        } else if (g == CG_ITEMS && x->kind == FIELD_BOOL && x->value == 1) {
            for (int p = 0; p < 2; p++) if (!strcmp(x->id, CUP_PLAYERS[p])) cup_give_all(b, size, p);
        }
    }
}

static const char *const CUP_GROUP_NAMES[] = { "Coins and modes", "Weapons, supers and charms" };
_Static_assert(sizeof(CUP_GROUP_NAMES) / sizeof(*CUP_GROUP_NAMES) == CUP_GROUPS, "groups");

const GameMod MOD_CUPHEAD = { "Cuphead", CUP_GROUPS, CUP_GROUP_NAMES, cup_check, cup_fields, cup_apply, "Unlock all",
    "Cuphead saves have no checksum. Items are the base game's; The Delicious Last Course items aren't listed.",
    cup_load, cup_build };

/* ---------- Enter the Gungeon ---------- */

enum { EG_MAIN, EG_UNLOCK, ETG_GROUPS };
#define ETG_ROOM   (24u * 1024u)
#define ETG_CHARS  24
#define ETG_CREDITS_MAX 99999

static bool etg_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    JtTok t, f;
    size_t s = jt_ws(b, size, 0);
    if (size < 16 || size > HEX_MAX_FILE || s >= size || b[s] != '{' || !jt_find(b, size, "m_characterStats", &t) ||
        b[t.off] != '{' || !jt_find(b, size, "m_flags", &f) || b[f.off] != '[') {
        snprintf(err, errsz, "This isn't an Enter the Gungeon save: it should be JSON text with character stats and flags.");
        return false;
    }
    return true;
}

static bool etg_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return load_room(b, size, ETG_ROOM, out, outn, err, errsz);
}

/* The characters that have a META_CURRENCY stat, in file order. */
static int etg_chars(const u8 *b, size_t n, char names[ETG_CHARS][32], s64 *credits)
{
    JtTok t, key, val;
    if (!jt_find(b, n, "m_characterStats", &t) || b[t.off] != '{') return 0;
    size_t it = 0;
    int k = 0;
    *credits = 0;
    while (k < ETG_CHARS && jt_next_member(b, n, t.off, &it, &key, &val)) {
        char name[32], path[96];
        if (key.len == 0 || key.len >= sizeof(name) || memchr(b + key.off, '\\', key.len) || memchr(b + key.off, '/', key.len)) continue;
        memcpy(name, b + key.off, key.len);
        name[key.len] = '\0';
        snprintf(path, sizeof(path), "m_characterStats/%.31s/stats/META_CURRENCY", name);
        s64 v;
        if (!get_int(b, n, path, &v)) continue;
        memcpy(names[k++], name, key.len + 1);
        *credits += v;
    }
    return k;
}

static bool etg_has_flag(const u8 *b, const JtTok *t, const char *flag)
{
    size_t l = strlen(flag);
    for (size_t i = t->off; i + l + 2 <= t->off + t->len; i++)
        if (b[i] == '"' && b[i + l + 1] == '"' && !memcmp(b + i + 1, flag, l)) return true;
    return false;
}

static int etg_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    size_t n = text_end(b, size);
    Field *f = fields_alloc(2);
    if (!f) return -1;
    int k = 0;
    if (g == EG_MAIN) {
        char names[ETG_CHARS][32];
        s64 c;
        if (etg_chars(b, n, names, &c) > 0)
            field_int(&f[k++], "Hegemony Credits", "META_CURRENCY", c, c < 0 ? c : 0, c > ETG_CREDITS_MAX ? c : ETG_CREDITS_MAX, true);
    } else if (g == EG_UNLOCK) {
        JtTok t;
        if (jt_find(b, n, "m_flags", &t)) {
            int have = 0;
            for (int i = 0; i < ETG_NFLAGS; i++) if (etg_has_flag(b, &t, ETG_FLAGS[i])) have++;
            char label[96];
            snprintf(label, sizeof(label), "Everything a 100%% save has: NPCs, shops, bosses, guns (%d of %d now)", have, ETG_NFLAGS);
            if (have == ETG_NFLAGS) {
                memset(&f[k], 0, sizeof(f[k]));
                snprintf(f[k].label, sizeof(f[k].label), "%s", label);
                snprintf(f[k].text, sizeof(f[k].text), "All unlocked");
                f[k++].kind = FIELD_TEXT;
            } else {
                field_int(&f[k], label, "m_flags", 0, 0, 1, true);
                f[k++].kind = FIELD_BOOL;
            }
        }
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

static void etg_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    for (int i = 0; i < n; i++) {
        const Field *x = &f[i];
        if (!x->changed || x->value < x->min || x->value > x->max) continue;
        if (g == EG_MAIN && x->kind == FIELD_INT && !strcmp(x->id, "META_CURRENCY") && x->value >= 0) {
            char names[ETG_CHARS][32], path[96], text[32];
            s64 c;
            int k = etg_chars(b, text_end(b, size), names, &c);
            for (int j = 0; j < k; j++) {
                snprintf(path, sizeof(path), "m_characterStats/%.31s/stats/META_CURRENCY", names[j]);
                snprintf(text, sizeof(text), "%lld.0", (long long)(j == 0 ? x->value : 0));
                set_path(b, size, path, text);
            }
        } else if (g == EG_UNLOCK && x->kind == FIELD_BOOL && x->value == 1 && !strcmp(x->id, "m_flags")) {
            JtTok t;
            if (!jt_find(b, text_end(b, size), "m_flags", &t) || t.len < 2 || b[t.off] != '[') return;
            size_t cap = 4, o = 0;
            for (int q = 0; q < ETG_NFLAGS; q++) cap += strlen(ETG_FLAGS[q]) + 3;
            char *text = calloc(1, cap);
            if (!text) return;
            bool empty = jt_ws(b, t.off + t.len - 1, t.off + 1) == t.off + t.len - 1;
            for (int q = 0; q < ETG_NFLAGS; q++) {
                if (etg_has_flag(b, &t, ETG_FLAGS[q])) continue;
                o += (size_t)snprintf(text + o, cap - o, "%s\"%s\"", empty && o == 0 ? "" : ",", ETG_FLAGS[q]);
            }
            text[o++] = ']';
            text[o] = '\0';
            replace(b, size, t.off + t.len - 1, 1, text);
            free(text);
        }
    }
}

static const char *const ETG_GROUP_NAMES[] = { "Hegemony Credits", "Unlocks" };
_Static_assert(sizeof(ETG_GROUP_NAMES) / sizeof(*ETG_GROUP_NAMES) == ETG_GROUPS, "groups");

const GameMod MOD_ETG = { "Enter the Gungeon", ETG_GROUPS, ETG_GROUP_NAMES, etg_check, etg_fields, etg_apply, "Unlock all",
    "Enter the Gungeon saves have no checksum. Unlocks add the game flags a 100% save has.",
    etg_load, build_trim };

/* ---------- Slay the Spire ---------- */

#define STS_ROOM 512
#define STS_MAX_SIZE (256u * 1024u)

static const struct { const char *key, *name; s64 max; bool bulk, add; } STS_STATS[] = {
    { "ASCENSION_LEVEL", "Highest Ascension unlocked", 20, true, true },
    { "LAST_ASCENSION_LEVEL", "Ascension picked last", 20, false, true },
    { "WIN_COUNT", "Wins", 999999, false, false },
    { "LOSE_COUNT", "Losses", 999999, false, false },
    { "WIN_STREAK", "Win streak", 999999, false, false },
    { "BEST_WIN_STREAK", "Best win streak", 999999, false, false },
    { "HIGHEST_SCORE", "Highest score", 99999999, false, false },
    { "HIGHEST_FLOOR", "Highest floor", 57, false, false },
    { "BOSS_KILL", "Bosses beaten", 99999999, false, false },
    { "ENEMY_KILL", "Enemies beaten", 99999999, false, false },
    { "TOTAL_FLOORS", "Floors climbed", 99999999, false, false },
    { "PLAYTIME", "Play time (seconds)", 999999999, false, false },
    { "FAST_VICTORY", "Fastest win (seconds)", 999999999, false, false },
};
#define STS_N ((int)(sizeof(STS_STATS) / sizeof(*STS_STATS)))

/* A whole number written as a JSON string, like "12". */
static bool str_int(const u8 *b, const JtTok *t, s64 *v)
{
    if (t->len < 3 || b[t->off] != '"' || b[t->off + t->len - 1] != '"') return false;
    JtTok in = { t->off + 1, t->len - 2 };
    return jt_int(b, &in, v);
}

static bool sts_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    size_t s = jt_ws(b, size, 0);
    bool ok = size >= 2 && size <= STS_MAX_SIZE && s < size && b[s] == '{' && jt_value_end(b, size, s) != 0;
    int known = 0;
    if (ok) {
        JtTok key, val;
        size_t it = 0;
        while (jt_next_member(b, size, s, &it, &key, &val)) {
            if (val.len < 2 || b[val.off] != '"') { ok = false; break; }
            for (int i = 0; i < STS_N; i++) if (key.len == strlen(STS_STATS[i].key) && !memcmp(b + key.off, STS_STATS[i].key, key.len)) known++;
        }
    }
    if (!ok || known == 0) {
        snprintf(err, errsz, "This isn't a Slay the Spire character file (STSData...): it should be JSON with the character's stats.");
        return false;
    }
    return true;
}

static bool sts_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return load_room(b, size, STS_ROOM, out, outn, err, errsz);
}

static int sts_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g != 0) return 0;
    size_t n = text_end(b, size);
    Field *f = fields_alloc(STS_N);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < STS_N; i++) {
        JtTok t;
        s64 v = 0;
        bool have = jt_find(b, n, STS_STATS[i].key, &t) && str_int(b, &t, &v);
        if (!have && !STS_STATS[i].add) continue;
        field_int(&f[k++], STS_STATS[i].name, STS_STATS[i].key, v, v < 0 ? v : 0, v > STS_STATS[i].max ? v : STS_STATS[i].max,
                  STS_STATS[i].bulk);
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

static void sts_set(u8 *b, size_t size, const char *key, s64 v)
{
    char text[64];
    JtTok t;
    size_t n = text_end(b, size), s = jt_ws(b, n, 0);
    if (jt_find(b, n, key, &t)) {
        snprintf(text, sizeof(text), "\"%lld\"", (long long)v);
        replace(b, size, t.off, t.len, text);
    } else if (s < n && b[s] == '{') {
        /* a new first member, written the way the game indents */
        JtTok k2, v2;
        size_t it = 0;
        bool any = jt_next_member(b, n, s, &it, &k2, &v2);
        snprintf(text, sizeof(text), "\n  \"%s\": \"%lld\"%s", key, (long long)v, any ? "," : "\n");
        replace(b, size, s + 1, 0, text);
    }
}

static void sts_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0) return;
    for (int i = 0; i < n; i++) {
        const Field *x = &f[i];
        if (!x->changed || x->kind != FIELD_INT || x->value < x->min || x->value > x->max) continue;
        for (int q = 0; q < STS_N; q++) if (!strcmp(STS_STATS[q].key, x->id)) sts_set(b, size, x->id, x->value);
    }
    /* The game can't pick an Ascension above the highest one unlocked. */
    s64 hi, last;
    JtTok t;
    size_t e = text_end(b, size);
    if (jt_find(b, e, "ASCENSION_LEVEL", &t) && str_int(b, &t, &hi) && jt_find(b, e, "LAST_ASCENSION_LEVEL", &t) &&
        str_int(b, &t, &last) && last > hi)
        sts_set(b, size, "LAST_ASCENSION_LEVEL", hi);
}

static const char *const STS_GROUP_NAMES[] = { "Character" };

const GameMod MOD_STS = { "Slay the Spire", 1, STS_GROUP_NAMES, sts_check, sts_fields, sts_apply, "Max all",
    "Slay the Spire keeps a .backUp copy of each file; the game reads the main one. No checksum.",
    sts_load, build_trim };

/* ---------- Moonlighter ---------- */
/* gameslot: compact JSON, {"gameSlots":[slot or null, ...], ...}. Each slot keeps Will's gold in
 * willGold. Checked on the NX_Saves "Clear NG+" save (five slots, two empty). */

#define ML_ROOM 256
#define ML_SLOTS 8
#define ML_GOLD_MAX 99999999
#define ML_MAX_SIZE (32u << 20)

/* The objects in the gameSlots array: their offsets (0 for an empty slot). Returns how many slots. */
static int ml_slots(const u8 *b, size_t n, size_t obj[ML_SLOTS])
{
    JtTok t;
    if (!jt_find(b, n, "gameSlots", &t) || t.len < 2 || b[t.off] != '[') return -1;
    size_t e = t.off + t.len - 1, p = jt_ws(b, e, t.off + 1);
    int k = 0;
    while (p < e && k < ML_SLOTS) {
        size_t q = jt_value_end(b, e, p);
        if (!q || q <= p) return -1;
        obj[k++] = b[p] == '{' ? p : 0;
        p = jt_ws(b, e, q);
        if (p < e) {
            if (b[p] != ',') return -1;
            p = jt_ws(b, e, p + 1);
        }
    }
    return k;
}

static bool ml_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    size_t obj[ML_SLOTS];
    JtTok t;
    int k = size >= 16 && size <= ML_MAX_SIZE && b[0] == '{' ? ml_slots(b, size, obj) : -1;
    bool gold = false;
    for (int i = 0; i < k; i++) gold |= obj[i] && jt_member(b, size, obj[i], "willGold", &t);
    if (k < 0 || !gold) {
        snprintf(err, errsz, "This file doesn't look like Moonlighter's gameslot (no game slots with gold).");
        return false;
    }
    return true;
}

static bool ml_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    return load_room(b, size, ML_ROOM, out, outn, err, errsz);
}

static int ml_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    size_t n = text_end(b, size), obj[ML_SLOTS];
    int k = g == 0 ? ml_slots(b, n, obj) : -1;
    if (k <= 0) return 0;
    Field *f = fields_alloc(k);
    if (!f) return -1;
    int c = 0;
    for (int i = 0; i < k; i++) {
        JtTok t, gt;
        s64 v;
        if (!obj[i] || !jt_member(b, n, obj[i], "willGold", &t) || !jt_int(b, &t, &v)) continue;
        char type[24] = "", label[64], id[16];
        if (jt_member(b, n, obj[i], "gameType", &gt)) jt_str(b, &gt, type, sizeof(type));
        snprintf(label, sizeof(label), "Slot %d%s%s%s gold", i + 1, type[0] ? " (" : "", type,
                 type[0] ? ")" : "");
        snprintf(id, sizeof(id), "g%d", i);
        field_int(&f[c++], label, id, v, v < 0 ? v : 0, v > ML_GOLD_MAX ? v : ML_GOLD_MAX, true);
    }
    *out = f;
    return c;
}

static void ml_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (g != 0) return;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind != FIELD_INT || f[i].value < 0 || f[i].value > f[i].max ||
            f[i].id[0] != 'g' || f[i].id[1] < '0' || f[i].id[1] > '7' || f[i].id[2]) continue;
        size_t obj[ML_SLOTS];
        int k = ml_slots(b, text_end(b, size), obj), s = f[i].id[1] - '0';
        JtTok t;
        if (s >= k || !obj[s] || !jt_member(b, text_end(b, size), obj[s], "willGold", &t)) continue;
        char num[24];
        snprintf(num, sizeof(num), "%lld", (long long)f[i].value);
        replace(b, size, t.off, t.len, num);
    }
}

static const char *const ML_GROUP_NAMES[] = { "Gold" };

const GameMod MOD_MOONLIGHTER = { "Moonlighter", 1, ML_GROUP_NAMES, ml_check, ml_fields, ml_apply, "Max all",
    "Moonlighter's gameslot has no checksum.", ml_load, build_trim };
