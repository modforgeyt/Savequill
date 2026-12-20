// Celeste 0.celeste to 9.celeste: plain XML written by .NET's XmlSerializer, with no checksum.
// Element names are facts from the EdiZon config and save notes by WerWolv
// (WerWolv/EdiZon_CheatsConfigsAndScripts, Configs/01002B30028F6000.json and
// "Save research/Celeste") and were checked against a save from Viren070/NX_Saves.
// Values are changed in place and the file keeps its size: the indentation between elements,
// which XML readers skip, gives or takes the room.
// Cheat Mode is the game's own way to open every chapter. Strawberries, hearts and cassettes per
// chapter are lists of map positions, so they aren't editable.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CE_MIN_SIZE 64
#define CE_MAX_SIZE (4u << 20)

enum { G_STATS, G_ASSIST, NGROUPS };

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
    if (!t || size < CE_MIN_SIZE || size > CE_MAX_SIZE) return;
    size_t cap = size + (size_t)n * 40 + 64, len = size, last = 0;
    u8 *w = malloc(cap);
    if (!w) return;
    memcpy(w, b, size);
    bool any = false;
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || x->value < x->min || x->value > x->max) continue;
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

static const char *const CE_GROUPS[] = { "Stats", "Assist and Cheat Mode" };
_Static_assert(sizeof(CE_GROUPS) / sizeof(*CE_GROUPS) == NGROUPS, "groups");

const GameMod MOD_CELESTE = { "Celeste", NGROUPS, CE_GROUPS, ce_check, ce_fields, ce_apply, "Turn on",
                              "Celeste saves have no checksum. Cheat Mode marks the file, like turning it on in the game.", NULL, NULL };
