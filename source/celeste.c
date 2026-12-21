// Celeste 0.celeste to 9.celeste: plain XML written by .NET's XmlSerializer, with no checksum.
// Element names are facts from the EdiZon config and save notes by WerWolv
// (WerWolv/EdiZon_CheatsConfigsAndScripts, Configs/01002B30028F6000.json and
// "Save research/Celeste") and were checked against a save from Viren070/NX_Saves.
// Values are changed in place and the file keeps its size: the indentation between elements,
// which XML readers skip, gives or takes the room.
// Cheat Mode is the game's own way to open every chapter. Crystal hearts and cassettes are on/off
// attributes of each chapter (<AreaStats ID="n" Cassette=...> and its three <AreaModeStats ... HeartGem=...>
// for the A, B and C sides); the finished NX_Saves save has the 8 cassettes and 24 hearts of
// chapters 1 to 7 and Core. Strawberries per chapter are lists of map positions, so they aren't editable.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CE_MIN_SIZE 64
#define CE_MAX_SIZE (4u << 20)

enum { G_STATS, G_ASSIST, G_HEARTS, NGROUPS };

typedef struct { const char *tag, *name; bool is_bool; s64 min, max; bool bulk; } Item;

static const Item STATS[] = {
    { "TotalDeaths", "Deaths", false, 0, 99999999, false },
    { "TotalStrawberries", "Strawberries (total shown)", false, 0, 99999999, false },
    { "TotalGoldenStrawberries", "Golden strawberries (total shown)", false, 0, 99999999, false },
    { "TotalJumps", "Jumps", false, 0, 99999999, false },
    { "TotalWallJumps", "Wall jumps", false, 0, 99999999, false },
    { "TotalDashes", "Dashes", false, 0, 99999999, false },
};

static const Item ASSIST[] = {
    { "CheatMode", "Cheat Mode (opens every chapter)", true, 0, 1, true },
    { "AssistMode", "Assist Mode", true, 0, 1, false },
    { "Invincible", "Invincible (Assist Mode)", true, 0, 1, false },
    { "InfiniteStamina", "Infinite stamina (Assist Mode)", true, 0, 1, false },
    { "GameSpeed", "Game speed, 10 is normal (Assist Mode)", false, 5, 10, false },
};

/* Chapters with a cassette and three crystal hearts, by the save's area ID. */
static const struct { int id; const char *name; } CHAPTERS[] = {
    { 1, "Forsaken City" }, { 2, "Old Site" }, { 3, "Celestial Resort" }, { 4, "Golden Ridge" },
    { 5, "Mirror Temple" }, { 6, "Reflection" }, { 7, "The Summit" }, { 9, "Core" },
};
#define NCHAPTERS ((int)(sizeof(CHAPTERS) / sizeof(*CHAPTERS)))
#define NSTATS  ((int)(sizeof(STATS) / sizeof(*STATS)))
#define NASSIST ((int)(sizeof(ASSIST) / sizeof(*ASSIST)))

static const Item *table(int g, int *n)
{
    if (g == G_STATS) { *n = NSTATS; return STATS; }
    if (g == G_ASSIST) { *n = NASSIST; return ASSIST; }
    *n = 0;
    return NULL;
}

static const u8 *find(const u8 *b, size_t n, const char *s, size_t from)
{
    size_t l = strlen(s);
    if (l == 0 || n < l) return NULL;
    for (size_t i = from; i + l <= n; i++)
        if (b[i] == (u8)s[0] && !memcmp(b + i, s, l)) return b + i;
    return NULL;
}

/* The text of the first <tag>...</tag> inside <SaveData>: offset and length. */
static bool element(const u8 *b, size_t n, const char *tag, size_t *off, size_t *len)
{
    char open[48], close[48];
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    const u8 *root = find(b, n, "<SaveData", 0);
    if (!root) return false;
    const u8 *o = find(b, n, open, (size_t)(root - b));
    if (!o) return false;
    size_t s = (size_t)(o - b) + strlen(open);
    const u8 *c = find(b, n, close, s);
    if (!c || (size_t)(c - b) - s > 32) return false;
    for (size_t i = s; i < (size_t)(c - b); i++) if (b[i] == '<' || b[i] == '>') return false;
    *off = s;
    *len = (size_t)(c - b) - s;
    return true;
}

static bool read_val(const u8 *b, size_t n, const Item *it, s64 *v)
{
    size_t off, len;
    char t[33];
    if (!element(b, n, it->tag, &off, &len) || len == 0 || len >= sizeof(t)) return false;
    memcpy(t, b + off, len);
    t[len] = '\0';
    if (it->is_bool) {
        if (!strcmp(t, "true")) *v = 1;
        else if (!strcmp(t, "false")) *v = 0;
        else return false;
        return true;
    }
    char *end;
    long long x = strtoll(t, &end, 10);
    if (*end || end == t || x < -999999999999LL || x > 999999999999LL) return false;
    *v = x;
    return true;
}

/* The value of attribute name="..." in a chapter's own tag (mode -1) or in its mode-th <AreaModeStats>. */
static bool area_attr(const u8 *b, size_t n, int area, int mode, const char *name, size_t *off, size_t *len)
{
    const u8 *areas = find(b, n, "<Areas>", 0);
    if (!areas) return false;
    const u8 *end = find(b, n, "</Areas>", (size_t)(areas - b));
    if (!end) return false;
    size_t lim = (size_t)(end - b);
    char key[40];
    snprintf(key, sizeof(key), "<AreaStats ID=\"%d\"", area);
    const u8 *a = find(b, lim, key, (size_t)(areas - b));
    if (!a) return false;
    const u8 *a_end = find(b, lim, "</AreaStats>", (size_t)(a - b));
    if (!a_end) return false;
    size_t tag = (size_t)(a - b), tag_lim = (size_t)(a_end - b);
    if (mode >= 0) {
        size_t from = tag;
        for (int m = 0; m <= mode; m++) {
            const u8 *t = find(b, tag_lim, "<AreaModeStats ", from);
            if (!t) return false;
            tag = (size_t)(t - b);
            from = tag + 1;
        }
    }
    size_t close = tag;
    while (close < tag_lim && b[close] != '>') close++;
    if (close >= tag_lim) return false;
    char at[40];
    snprintf(at, sizeof(at), " %s=\"", name);
    const u8 *v = find(b, close, at, tag);
    if (!v) return false;
    size_t s0 = (size_t)(v - b) + strlen(at), e = s0;
    while (e < close && b[e] != '"') e++;
    if (e >= close || e - s0 > 8) return false;
    *off = s0;
    *len = e - s0;
    return true;
}

static bool read_attr_bool(const u8 *b, size_t n, int area, int mode, const char *name, s64 *v)
{
    size_t off, len;
    if (!area_attr(b, n, area, mode, name, &off, &len)) return false;
    if (len == 4 && !memcmp(b + off, "true", 4)) *v = 1;
    else if (len == 5 && !memcmp(b + off, "false", 5)) *v = 0;
    else return false;
    return true;
}

/* A hearts-and-cassettes field id: "cassette:<area>" or "heart:<area>:<side 0 to 2>". */
static bool parse_hid(const char *id, int *area, int *mode)
{
    char tail;
    if (sscanf(id, "cassette:%d%c", area, &tail) == 1) { *mode = -1; return true; }
    return sscanf(id, "heart:%d:%d%c", area, mode, &tail) == 2 && *mode >= 0 && *mode <= 2;
}

static bool chapter_known(int area)
{
    for (int i = 0; i < NCHAPTERS; i++) if (CHAPTERS[i].id == area) return true;
    return false;
}

static bool ce_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    s64 v;
    if (size < CE_MIN_SIZE || size > CE_MAX_SIZE || !find(b, size, "<SaveData", 0) || !read_val(b, size, &STATS[0], &v)) {
        snprintf(err, errsz, "This isn't a Celeste save file (0.celeste to 9.celeste), or its layout is new to the editor.");
        return false;
    }
    return true;
}

static int ce_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (g == G_HEARTS) {
        if (size < CE_MIN_SIZE || size > CE_MAX_SIZE) return 0;
        Field *f = fields_alloc(NCHAPTERS * 4);
        if (!f) return -1;
        int k = 0;
        static const char *const SIDE[3] = { "A-side", "B-side", "C-side" };
        for (int c = 0; c < NCHAPTERS; c++) {
            char label[96], id[32];
            s64 v;
            if (read_attr_bool(b, size, CHAPTERS[c].id, -1, "Cassette", &v)) {
                snprintf(label, sizeof(label), "%s: cassette", CHAPTERS[c].name);
                snprintf(id, sizeof(id), "cassette:%d", CHAPTERS[c].id);
                field_int(&f[k], label, id, v, 0, 1, true);
                f[k++].kind = FIELD_BOOL;
            }
            for (int m = 0; m < 3; m++)
                if (read_attr_bool(b, size, CHAPTERS[c].id, m, "HeartGem", &v)) {
                    snprintf(label, sizeof(label), "%s: crystal heart, %s", CHAPTERS[c].name, SIDE[m]);
                    snprintf(id, sizeof(id), "heart:%d:%d", CHAPTERS[c].id, m);
                    field_int(&f[k], label, id, v, 0, 1, true);
                    f[k++].kind = FIELD_BOOL;
                }
        }
        if (k == 0) { free(f); return 0; }
        *out = f;
        return k;
    }
    int n;
    const Item *t = table(g, &n);
    if (!t || size < CE_MIN_SIZE || size > CE_MAX_SIZE) return 0;
    Field *f = fields_alloc(n);
    if (!f) return -1;
    int k = 0;
    for (int i = 0; i < n; i++) {
        s64 v;
        if (!read_val(b, size, &t[i], &v)) continue;
        Field *x = &f[k++];
        field_int(x, t[i].name, t[i].tag, v, v < t[i].min ? v : t[i].min, v > t[i].max ? v : t[i].max, t[i].bulk);
        if (t[i].is_bool) x->kind = FIELD_BOOL;
    }
    if (k == 0) { free(f); return 0; }
    *out = f;
    return k;
}

/* Whitespace that only indents: between a closing or empty tag (or the start of an element)
 * and another tag, but not the whole text of an element like <Name> </Name>. */
static bool indent_run(const u8 *b, size_t n, size_t i, size_t j)
{
    if (i == 0 || j >= n || b[i - 1] != '>' || b[j] != '<') return false;
    bool next_closes = j + 1 < n && b[j + 1] == '/';
    bool prev_opens = true; /* is the tag before an opening tag? */
    size_t k = i - 1;
    if (k > 0 && (b[k - 1] == '/' || b[k - 1] == '?')) prev_opens = false;
    while (k > 0 && b[k] != '<') k--;
    if (b[k] == '<' && k + 1 < n && (b[k + 1] == '/' || b[k + 1] == '?' || b[k + 1] == '!')) prev_opens = false;
    return !(prev_opens && next_closes);
}

static bool is_ws(u8 c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static void ce_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    int tn;
    const Item *t = table(g, &tn);
    if ((!t && g != G_HEARTS) || size < CE_MIN_SIZE || size > CE_MAX_SIZE) return;
    size_t cap = size + (size_t)n * 40 + 64, len = size, last = 0;
    u8 *w = malloc(cap);
    if (!w) return;
    memcpy(w, b, size);
    bool any = false;
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || x->value < x->min || x->value > x->max) continue;
        if (g == G_HEARTS) {
            int area, mode;
            size_t off, l;
            if (x->value < 0 || x->value > 1 || !parse_hid(x->id, &area, &mode) || !chapter_known(area) ||
                !area_attr(w, len, area, mode, mode < 0 ? "Cassette" : "HeartGem", &off, &l) ||
                !((l == 4 && !memcmp(w + off, "true", 4)) || (l == 5 && !memcmp(w + off, "false", 5))))
                continue;
            const char *text = x->value ? "true" : "false";
            size_t nl = strlen(text);
            if (len - l + nl > cap) continue;
            memmove(w + off + nl, w + off + l, len - off - l);
            memcpy(w + off, text, nl);
            len = len - l + nl;
            last = off + nl;
            any = true;
            continue;
        }
        for (int i = 0; i < tn; i++) {
            if (strcmp(t[i].tag, x->id)) continue;
            size_t off, l;
            if (!element(w, len, t[i].tag, &off, &l)) break;
            char text[32];
            if (t[i].is_bool) snprintf(text, sizeof(text), "%s", x->value ? "true" : "false");
            else snprintf(text, sizeof(text), "%lld", (long long)x->value);
            size_t nl = strlen(text);
            if (len - l + nl > cap) break;
            memmove(w + off + nl, w + off + l, len - off - l);
            memcpy(w + off, text, nl);
            len = len - l + nl;
            last = off + nl;
            any = true;
            break;
        }
    }
    bool ok = any;
    if (ok && len > size) { /* take indentation out, from the start of the file */
        size_t need = len - size;
        size_t r = 0, wr = 0;
        while (r < len) {
            if (is_ws(w[r]) && need) {
                size_t j = r;
                while (j < len && is_ws(w[j])) j++;
                if (indent_run(w, len, r, j)) {
                    size_t keep = j - r, drop = keep < need ? keep : need;
                    need -= drop;
                    r += drop; /* drop from the start of the run */
                    keep -= drop;
                    memmove(w + wr, w + r, keep);
                    wr += keep;
                    r = j;
                    continue;
                }
                memmove(w + wr, w + r, j - r);
                wr += j - r;
                r = j;
                continue;
            }
            w[wr++] = w[r++];
        }
        len = wr;
        ok = need == 0;
    } else if (ok && len < size) { /* widen the next indentation run */
        size_t pad = size - len, p = last;
        while (p < len) {
            if (is_ws(w[p])) {
                size_t j = p;
                while (j < len && is_ws(w[j])) j++;
                if (indent_run(w, len, p, j)) break;
                p = j;
            } else {
                p++;
            }
        }
        if (p >= len) ok = false;
        else {
            memmove(w + p + pad, w + p, len - p);
            memset(w + p, ' ', pad);
            len += pad;
        }
    }
    if (ok && len == size) memcpy(b, w, size);
    free(w);
}

static const char *const CE_GROUPS[] = { "Stats", "Assist and Cheat Mode", "Crystal hearts and cassettes" };
_Static_assert(sizeof(CE_GROUPS) / sizeof(*CE_GROUPS) == NGROUPS, "groups");

const GameMod MOD_CELESTE = { "Celeste", NGROUPS, CE_GROUPS, ce_check, ce_fields, ce_apply, "Turn on",
                              "Celeste saves have no checksum. Cheat Mode marks the file, like turning it on in the game.", NULL, NULL };
