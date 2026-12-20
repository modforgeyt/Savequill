#include "lang.h"
#include "plat.h"
#include <stdlib.h>
#include <string.h>

static const char *const CODES[LANG_COUNT] = { "en", "es", "fr", "de", "it", "pt" };
static const char *const NAMES[LANG_COUNT] = { "English", "Español", "Français", "Deutsch", "Italiano", "Português (Brasil)" };
static int s_cur = LANG_EN;

const char *lang_code(int i) { return i >= 0 && i < LANG_COUNT ? CODES[i] : "en"; }
const char *lang_name(int i) { return i >= 0 && i < LANG_COUNT ? NAMES[i] : "English"; }
int lang_current(void) { return s_cur; }

bool lang_code_ok(const char *code)
{
    if (!strcmp(code, "auto")) return true;
    for (int i = 0; i < LANG_COUNT; i++) if (!strcmp(code, CODES[i])) return true;
    return false;
}

void lang_set(const char *code)
{
    if (!code || !strcmp(code, "auto")) code = plat_language();
    s_cur = LANG_EN;
    for (int i = 0; code && i < LANG_COUNT; i++) if (!strcmp(code, CODES[i])) s_cur = i;
}

/* Sorted copy of the table's English words, for a quick search. */
static const LangRow **s_sorted;
static int cmp_row(const void *a, const void *b) { return strcmp((*(const LangRow *const *)a)->en, (*(const LangRow *const *)b)->en); }
static int cmp_key(const void *k, const void *r) { return strcmp((const char *)k, (*(const LangRow *const *)r)->en); }

const char *tr_in(int l, const char *en)
{
    if (!en || l <= LANG_EN || l >= LANG_COUNT) return en;
    if (!s_sorted) {
        const LangRow **v = malloc((size_t)LANG_NROWS * sizeof(*v));
        if (!v) return en;
        for (int i = 0; i < LANG_NROWS; i++) v[i] = &LANG_ROWS[i];
        qsort(v, (size_t)LANG_NROWS, sizeof(*v), cmp_row);
        s_sorted = v;
    }
    const LangRow *const *r = bsearch(en, s_sorted, (size_t)LANG_NROWS, sizeof(*s_sorted), cmp_key);
    return r && (*r)->t[l - 1] && (*r)->t[l - 1][0] ? (*r)->t[l - 1] : en;
}

const char *tr(const char *en) { return tr_in(s_cur, en); }
