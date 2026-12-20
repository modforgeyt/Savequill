// Undertale file0 (and its copies file8 and file9): plain text, one value per line, lines split by
// CR LF, with no checksum. Line 1 is the name; the rest are numbers the game writes as "4 " (a
// number and a space), though saves made by other tools may leave the space off, and a few lines
// can hold decimals. Line numbers and item IDs are facts from Cofeiini's UndertaleSaveEditor
// (GPL-3.0, github.com/Cofeiini/UndertaleSaveEditor) and were checked against saves from
// Viren070/NX_Saves.
//
// A number can grow or shrink, so the editor works on a copy where every whole-number line is
// padded to a fixed width (load) and strips the padding again when saving (build). Lines it doesn't
// edit, decimals included, are written back exactly as they were.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UT_LINES    549          /* lines in a normal save */
#define UT_MIN_SIZE 600
#define UT_MAX_SIZE (256u << 10)
#define UT_W        20           /* padded width of a number in the work copy */
#define UT_DIGITS   18           /* longest number treated as a whole number */

enum { G_STATS, G_ITEMS, G_EQUIP, G_BOXA, G_BOXB, G_KILLS, NGROUPS };

static const char *const ITEMS[] = {
    "Empty", "Monster Candy", "Croquet Roll", "Stick", "Bandage", "Rock Candy", "Pumpkin Rings",
    "Spider Donut", "Stoic Onion", "Ghost Fruit", "Spider Cider", "Butterscotch Pie", "Faded Ribbon",
    "Toy Knife", "Tough Glove", "Manly Bandanna", "Snowman Piece", "Nice Cream", "Puppydough Icecream",
    "Bisicle", "Unisicle", "Cinnamon Bunny", "Temmie Flakes", "Abandoned Quiche", "Old Tutu",
    "Ballet Shoes", "Punch Card", "Annoying Dog", "Dog Salad", "Dog Residue (1)", "Dog Residue (2)",
    "Dog Residue (3)", "Dog Residue (4)", "Dog Residue (5)", "Dog Residue (6)", "Astronaut Food",
    "Instant Noodles", "Crab Apple", "Hot Dog...?", "Hot Cat", "Glamburger", "Sea Tea", "Starfait",
    "Legendary Hero", "Cloudy Glasses", "Torn Notebook", "Stained Apron", "Burnt Pan", "Cowboy Hat",
    "Empty Gun", "Heart Locket", "Worn Dagger", "Real Knife", "The Locket", "Bad Memory", "Dream",
    "Undyne's Letter", "Undyne Letter EX", "Potato Chisps", "Junk Food", "Mystery Key", "Face Steak",
    "Hush Puppy", "Snail Pie", "temy armor",
};
#define NITEMS ((int)(sizeof(ITEMS) / sizeof(*ITEMS)))
_Static_assert(NITEMS == 65, "item list");

typedef struct { int id, power; } Gear;
static const Gear WEAPONS[] = { { 3, 0 }, { 45, 2 }, { 13, 3 }, { 14, 5 }, { 25, 7 }, { 47, 10 }, { 49, 12 }, { 51, 15 }, { 52, 99 } };
static const Gear ARMOR[] = { { 4, 0 }, { 12, 3 }, { 44, 5 }, { 15, 7 }, { 24, 10 }, { 46, 11 }, { 48, 12 }, { 50, 15 }, { 64, 20 }, { 53, 99 } };
#define NWEAPONS ((int)(sizeof(WEAPONS) / sizeof(*WEAPONS)))
#define NARMOR   ((int)(sizeof(ARMOR) / sizeof(*ARMOR)))
static const char *const WEAPON_NAMES[] = { "Stick (AT 0)", "Torn Notebook (AT 2)", "Toy Knife (AT 3)",
    "Tough Glove (AT 5)", "Ballet Shoes (AT 7)", "Burnt Pan (AT 10)", "Empty Gun (AT 12)",
    "Worn Dagger (AT 15)", "Real Knife (AT 99)" };
static const char *const ARMOR_NAMES[] = { "Bandage (DF 0)", "Faded Ribbon (DF 3)", "Cloudy Glasses (DF 5)",
    "Manly Bandanna (DF 7)", "Old Tutu (DF 10)", "Stained Apron (DF 11)", "Cowboy Hat (DF 12)",
    "Heart Locket (DF 15)", "temy armor (DF 20)", "The Locket (DF 99)" };
_Static_assert(sizeof(WEAPON_NAMES) / sizeof(*WEAPON_NAMES) == NWEAPONS, "weapons");
_Static_assert(sizeof(ARMOR_NAMES) / sizeof(*ARMOR_NAMES) == NARMOR, "armor");

typedef struct { int line; const char *name; s64 min, max; bool bulk; } Num;

static const Num STATS[] = {
    { 2, "LV", 1, 20, true },
    { 3, "Max HP", 1, 99, true },
    { 4, "HP", 1, 99, true },
    { 5, "AT (without weapon)", 0, 99, false },
    { 7, "DF (without armor)", 0, 99, false },
    { 10, "EXP", 0, 99999, true },
    { 11, "Gold", 0, 9999, true },
    { 36, "fun", 1, 100, false },
};
static const Num KILLS[] = {
    { 12, "Kills (this area)", 0, 9999, false },
    { 232, "Kills (total)", 0, 9999, false },
    { 233, "Kills in the Ruins", 0, 9999, false },
    { 234, "Kills in Snowdin", 0, 9999, false },
    { 235, "Kills in Waterfall", 0, 9999, false },
    { 236, "Kills in Hotland", 0, 9999, false },
};
#define NSTATS ((int)(sizeof(STATS) / sizeof(*STATS)))
#define NKILLS ((int)(sizeof(KILLS) / sizeof(*KILLS)))

/* ---------- lines ---------- */

/* Finds line k (from 1) in b: its start and length, without the CR LF. */
static bool line_at(const u8 *b, size_t n, int k, size_t *off, size_t *len)
{
    size_t p = 0;
    for (int i = 1; ; i++) {
        size_t e = p;
        while (e + 1 < n && !(b[e] == '\r' && b[e + 1] == '\n')) e++;
        if (e + 1 >= n) e = n; /* last line */
        if (i == k) { *off = p; *len = e - p; return true; }
        if (e >= n) return false;
        p = e + 2;
    }
}

static int count_lines(const u8 *b, size_t n)
{
    int c = 1;
    for (size_t i = 0; i + 1 < n; i++)
        if (b[i] == '\r' && b[i + 1] == '\n') { c++; i++; }
    return c;
}

/* A whole number as the game writes it: optional minus, 1 to 18 digits, then one space or none. */
static bool is_whole(const u8 *s, size_t len, size_t *digits, bool *space)
{
    size_t i = 0;
    if (len && s[0] == '-') i = 1;
    size_t d = i;
    while (d < len && s[d] >= '0' && s[d] <= '9') d++;
    if (d == i || d - i > UT_DIGITS) return false;
    if (d == len) { *digits = d; *space = false; return true; }
    if (d + 1 == len && s[d] == ' ') { *digits = d; *space = true; return true; }
    return false;
}

static s64 parse_num(const u8 *s, size_t len)
{
    s64 v = 0;
    size_t i = len && s[0] == '-' ? 1 : 0;
    for (; i < len && s[i] >= '0' && s[i] <= '9'; i++) v = v * 10 + (s[i] - '0');
    return len && s[0] == '-' ? -v : v;
}

static bool ut_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size < UT_MIN_SIZE || size > UT_MAX_SIZE) {
        snprintf(err, errsz, "This doesn't look like an Undertale save (wrong size).");
        return false;
    }
    for (size_t i = 0; i < size; i++) {
        bool crlf = (b[i] == '\r' && i + 1 < size && b[i + 1] == '\n') || (b[i] == '\n' && i && b[i - 1] == '\r');
        if (b[i] == 0 || ((b[i] == '\r' || b[i] == '\n') && !crlf)) {
            snprintf(err, errsz, "This doesn't look like an Undertale save (unexpected characters).");
            return false;
        }
    }
    if (count_lines(b, size) < UT_LINES) {
        snprintf(err, errsz, "This doesn't look like an Undertale save (too few lines).");
        return false;
    }
    size_t off, len, d;
    bool sp;
    if (!line_at(b, size, 1, &off, &len) || len > 64 ||
        !line_at(b, size, 2, &off, &len) || !is_whole(b + off, len, &d, &sp) ||
        !line_at(b, size, 3, &off, &len) || !is_whole(b + off, len, &d, &sp)) {
        snprintf(err, errsz, "This doesn't look like an Undertale save (the name, LV or HP line is off).");
        return false;
    }
    return true;
}

/* Work copy: every line gets a tag. 'n' lines hold a whole number padded with spaces to UT_W, then
 * 'S' if the file had the trailing space or 'N' if not. 'v' lines hold the line as it was. */
/* Calls back for each line of b in order: start and length without the CR LF. */
static size_t next_line(const u8 *b, size_t n, size_t p, size_t *len)
{
    size_t e = p;
    while (e + 1 < n && !(b[e] == '\r' && b[e + 1] == '\n')) e++;
    if (e + 1 >= n) e = n;
    *len = e - p;
    return e >= n ? n + 1 : e + 2; /* past the end: no more lines */
}

static bool ut_load(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz)
{
    int lines = count_lines(b, size);
    size_t cap = size + (size_t)lines * (UT_W + 3);
    u8 *w = malloc(cap);
    if (!w) { snprintf(err, errsz, "Out of memory."); return false; }
    size_t o = 0;
    int k = 1;
    for (size_t p = 0; p <= size; k++) {
        size_t len, d;
        bool sp;
        size_t next = next_line(b, size, p, &len);
        if (k > 1) { w[o++] = '\r'; w[o++] = '\n'; }
        if (k > 1 && is_whole(b + p, len, &d, &sp)) {
            w[o++] = 'n';
            memcpy(w + o, b + p, d);
            memset(w + o + d, ' ', UT_W - d);
            o += UT_W;
            w[o++] = sp ? 'S' : 'N';
        } else {
            w[o++] = 'v';
            memcpy(w + o, b + p, len);
            o += len;
        }
        p = next;
    }
    *out = w;
    *outn = o;
    return true;
}

/* The digits of an 'n' line's payload s (UT_W + 1 bytes): false if it isn't one. */
static bool padded(const u8 *s, size_t *d)
{
    size_t i = 0;
    while (i < UT_W && s[i] != ' ') i++;
    size_t dd;
    bool sp;
    if (!is_whole(s, i, &dd, &sp) || dd != i || (s[UT_W] != 'S' && s[UT_W] != 'N')) return false;
    for (size_t j = i; j < UT_W; j++) if (s[j] != ' ') return false;
    *d = i;
    return true;
}

static bool ut_build(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    u8 *o = malloc(wn ? wn : 1);
    if (!o) { snprintf(err, errsz, "Out of memory."); return false; }
    size_t n = 0;
    int k = 1;
    for (size_t p = 0; p <= wn; k++) {
        size_t len, d;
        size_t next = next_line(w, wn, p, &len);
        if (len == 0) goto bad;
        if (k > 1) { o[n++] = '\r'; o[n++] = '\n'; }
        const u8 *s = w + p + 1;
        if (w[p] == 'v') {
            memcpy(o + n, s, len - 1);
            n += len - 1;
        } else if (w[p] == 'n' && len == UT_W + 2 && padded(s, &d)) {
            memcpy(o + n, s, d);
            n += d;
            if (s[UT_W] == 'S') o[n++] = ' ';
        } else {
            goto bad;
        }
        p = next;
    }
    *out = o;
    *outn = n;
    return true;
bad:
    free(o);
    snprintf(err, errsz, "The edited save didn't come out right.");
    return false;
}

/* The whole number on line k of the work copy. */
static bool get_num(const u8 *w, size_t wn, int k, s64 *v)
{
    size_t off, len, d;
    if (!line_at(w, wn, k, &off, &len) || len != UT_W + 2 || w[off] != 'n' || !padded(w + off + 1, &d)) return false;
    *v = parse_num(w + off + 1, d);
    return true;
}

static void set_num(u8 *w, size_t wn, int k, s64 v)
{
    size_t off, len;
    if (!line_at(w, wn, k, &off, &len) || len != UT_W + 2 || w[off] != 'n') return;
    char t[32];
    int l = snprintf(t, sizeof(t), "%lld", (long long)v);
    if (l <= 0 || l > UT_DIGITS + 1) return;
    memset(w + off + 1, ' ', UT_W);
    memcpy(w + off + 1, t, (size_t)l);
}

/* ---------- fields ---------- */

static void num_field(Field *f, const u8 *w, size_t wn, const Num *x, int *c)
{
    s64 v;
    if (!get_num(w, wn, x->line, &v)) return;
    char id[16];
    snprintf(id, sizeof(id), "L%d", x->line);
    field_int(&f[*c], x->name, id, v, v < x->min ? v : x->min, v > x->max ? v : x->max, x->bulk);
    (*c)++;
}

static void item_field(Field *f, const u8 *w, size_t wn, int line, const char *label, int *c)
{
    s64 v;
    if (!get_num(w, wn, line, &v)) return;
    char id[16];
    snprintf(id, sizeof(id), "L%d", line);
    if (v >= 0 && v < NITEMS) {
        field_int(&f[*c], label, id, v, 0, NITEMS - 1, false);
        f[*c].choices = ITEMS;
    } else {
        memset(&f[*c], 0, sizeof(Field));
        snprintf(f[*c].label, sizeof(f[*c].label), "%s", label);
        snprintf(f[*c].id, sizeof(f[*c].id), "%s", id);
        f[*c].kind = FIELD_TEXT;
        snprintf(f[*c].text, sizeof(f[*c].text), "Item %lld", (long long)v);
    }
    (*c)++;
}

static int gear_index(const Gear *g, int n, s64 id)
{
    for (int i = 0; i < n; i++) if (g[i].id == id) return i;
    return -1;
}

static void gear_field(Field *f, const u8 *w, size_t wn, int line, const char *label, const Gear *g, int n,
                       const char *const *names, int *c)
{
    s64 v;
    if (!get_num(w, wn, line, &v)) return;
    char id[16];
    snprintf(id, sizeof(id), "G%d", line);
    int i = gear_index(g, n, v);
    if (i >= 0) {
        field_int(&f[*c], label, id, i, 0, n - 1, false);
        f[*c].choices = names;
    } else {
        memset(&f[*c], 0, sizeof(Field));
        snprintf(f[*c].label, sizeof(f[*c].label), "%s", label);
        snprintf(f[*c].id, sizeof(f[*c].id), "%s", id);
        f[*c].kind = FIELD_TEXT;
        snprintf(f[*c].text, sizeof(f[*c].text), "Item %lld", (long long)v);
    }
    (*c)++;
}

static int ut_fields(const u8 *w, size_t wn, int g, Field **out)
{
    *out = NULL;
    if (g < 0 || g >= NGROUPS) return 0;
    Field *f = fields_alloc(24);
    if (!f) return -1;
    int c = 0;
    char label[64];
    switch (g) {
    case G_STATS:
        for (int i = 0; i < NSTATS; i++) num_field(f, w, wn, &STATS[i], &c);
        break;
    case G_KILLS:
        for (int i = 0; i < NKILLS; i++) num_field(f, w, wn, &KILLS[i], &c);
        break;
    case G_ITEMS:
        for (int i = 0; i < 8; i++) {
            snprintf(label, sizeof(label), "Item %d", i + 1);
            item_field(f, w, wn, 13 + 2 * i, label, &c);
        }
        break;
    case G_EQUIP: {
        gear_field(f, w, wn, 29, "Weapon", WEAPONS, NWEAPONS, WEAPON_NAMES, &c);
        gear_field(f, w, wn, 30, "Armor", ARMOR, NARMOR, ARMOR_NAMES, &c);
        static const Num WAT = { 6, "Weapon AT", 0, 99, false }, ADF = { 8, "Armor DF", 0, 99, false };
        num_field(f, w, wn, &WAT, &c);
        num_field(f, w, wn, &ADF, &c);
        break;
    }
    case G_BOXA:
    case G_BOXB:
        for (int i = 0; i < 10; i++) {
            snprintf(label, sizeof(label), "Slot %d", i + 1);
            item_field(f, w, wn, (g == G_BOXA ? 331 : 343) + i, label, &c);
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

static void ut_apply(u8 *w, size_t wn, int g, const Field *f, int n)
{
    if (g < 0 || g >= NGROUPS) return;
    Field *now = NULL;
    int c = ut_fields(w, wn, g, &now);
    if (c <= 0) { free(now); return; }
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind != FIELD_INT) continue;
        const Field *x = find_id(now, c, f[i].id);
        if (!x || x->kind != FIELD_INT || f[i].value < x->min || f[i].value > x->max) continue;
        int line = atoi(f[i].id + 1);
        if (f[i].id[0] == 'L') {
            set_num(w, wn, line, f[i].value);
        } else if (f[i].id[0] == 'G' && (line == 29 || line == 30)) {
            const Gear *gear = line == 29 ? WEAPONS : ARMOR;
            int idx = (int)f[i].value;
            set_num(w, wn, line, gear[idx].id);
            /* The power line follows the new gear, unless it was edited here too. */
            const Field *p = find_id(f, n, line == 29 ? "L6" : "L8");
            if (!p || !p->changed) set_num(w, wn, line == 29 ? 6 : 8, gear[idx].power);
        }
    }
    free(now);
}

static const char *const UT_GROUPS[] = { "Stats", "Items", "Weapon and armor", "Dimensional Box A",
                                         "Dimensional Box B", "Kills" };
_Static_assert(sizeof(UT_GROUPS) / sizeof(*UT_GROUPS) == NGROUPS, "groups");

const GameMod MOD_UNDERTALE = { "Undertale", NGROUPS, UT_GROUPS, ut_check, ut_fields, ut_apply, "Max all",
    "Undertale saves have no checksum. The continue screen shows the old LV and name until you save in the game.",
    ut_load, ut_build };
