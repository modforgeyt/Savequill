// Shared helpers for the named editors, and the Splatoon 2 entry (codec in splat2.c).
#include "games.h"
#include "splat2.h"
#include <stdio.h>
#include <stdlib.h>

u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
u16 le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
void put16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

Field *fields_alloc(int n) { return calloc((size_t)(n > 0 ? n : 1), sizeof(Field)); }

/* ---------- Splatoon 2 (works on the decrypted save) ---------- */

static bool s2_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (splat2_editable(b, size)) return true;
    snprintf(err, errsz, "This save is version %u. Named editing needs version %d, which the game writes "
             "from update 4.3.1 on. Start the updated game once, then try again.",
             size >= 4 ? (unsigned)le32(b) : 0u, S2_EDIT_VERSION);
    return false;
}

static const char *const S2_GROUP_NAMES[S2_GROUPS] = { "Money, snails and level", "Ability chunks", "Food and drink tickets", "Hero Mode" };

const GameMod MOD_SPLAT2 = {
    "Splatoon 2", S2_GROUPS, S2_GROUP_NAMES, s2_check, splat2_fields, splat2_apply, "Max all",
    "The save is encrypted and signed again for you, and checked by decrypting it once more.", NULL, NULL };

/* ---------- item names for the Zelda games ---------- */
#include "zelda_names.h"
#include <string.h>

static int cmp_zelda(const void *key, const void *el) { return strcmp((const char *)key, ((const ZeldaName *)el)->id); }

const ZeldaName *zelda_name(const ZeldaName *tab, int count, const char *id)
{
    if (!tab || count <= 0 || !id) return NULL;
    return bsearch(id, tab, (size_t)count, sizeof(*tab), cmp_zelda);
}

int game_apply(const GameMod *m, u8 *b, size_t size, int g, const Field *f, int n)
{
    m->apply(b, size, g, f, n);
    Field *now = NULL;
    int c = m->fields(b, size, g, &now);
    if (c < 0) return -1;
    int missed = 0;
    for (int i = 0; i < n; i++) {
        if (!f[i].changed || f[i].kind == FIELD_TEXT || f[i].kind == FIELD_LINK) continue;
        const Field *x = NULL;
        for (int j = 0; j < c && !x; j++)
            if (!strcmp(now[j].id, f[i].id) && !strcmp(now[j].label, f[i].label)) x = &now[j];
        if (!x || x->kind != f[i].kind) continue; /* gone or turned into another kind: it was written */
        if (f[i].kind == FIELD_FLOAT) {
            double d = x->fvalue - f[i].fvalue, a = f[i].fvalue < 0 ? -f[i].fvalue : f[i].fvalue;
            if (d < 0) d = -d;
            if (d > 1e-5 * (a > 1 ? a : 1)) missed++;
        } else if (x->value != f[i].value) {
            missed++;
        }
    }
    free(now);
    return missed;
}

bool game_open(const GameMod *m, const u8 *b, size_t size, u8 **w, size_t *wn, char *err, size_t errsz)
{
    *w = NULL;
    *wn = 0;
    if (!m->check(b, size, err, errsz)) return false;
    if (m->load) {
        if (!m->load(b, size, w, wn, err, errsz)) { *w = NULL; *wn = 0; return false; }
        return true;
    }
    if (!(*w = malloc(size ? size : 1))) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(*w, b, size);
    *wn = size;
    return true;
}

bool game_build(const GameMod *m, u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz)
{
    *out = NULL;
    *outn = 0;
    if (m->build) {
        u8 *o = NULL;
        size_t on = 0;
        if (!m->build(w, wn, &o, &on, err, errsz)) return false;
        if (o == w) {
            if (!(o = malloc(on ? on : 1))) { snprintf(err, errsz, "Out of memory."); return false; }
            memcpy(o, w, on);
        }
        *out = o;
        *outn = on;
        return true;
    }
    if (!(*out = malloc(wn ? wn : 1))) { snprintf(err, errsz, "Out of memory."); return false; }
    memcpy(*out, w, wn);
    *outn = wn;
    return true;
}
