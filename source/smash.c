// Super Smash Bros. Ultimate system_data.bin (5,982,968 bytes, no checksum). Offsets are facts
// shared by Marc Robledo's savegame-editors (MIT, smash-bros-ultimate.js) and the EdiZon config
// by Teren (Configs/01006A800016E000.json), and were checked against a finished save from
// Viren070/NX_Saves, which holds 9,956,586 gold and 1,004,189 SP (so the caps are 9,999,999).
// The EdiZon "all or nothing" unlocks for fighters, cores and spirits write fixed patterns that
// don't match that finished save, so fighters, spirits, music, stages and Mii outfits aren't
// editable: a wrong pattern could break the save.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SSBU_SIZE 5982968u

enum { G_MONEY, G_SUPPORT, NGROUPS };

typedef struct { u32 off; u8 bytes; const char *name; s64 max; } Val;

static const Val MONEY[] = {
    { 0x5506DC, 4, "Gold", 9999999 },
    { 0x4831E4, 4, "Spirit points (SP)", 9999999 },
    { 0x4C40D8, 3, "Skill points", 9999 },
    { 0x5506CC, 1, "Tickets", 99 },
    { 0x555E5C, 1, "Hammers", 9 },
};

static const Val SUPPORT[] = {
    { 0x4831C0, 1, "Shuffle All", 99 },
    { 0x4831C1, 1, "All Primaries", 99 },
    { 0x4831C2, 1, "All Supports", 99 },
    { 0x4831C3, 1, "Filler", 99 },
    { 0x4831C4, 1, "Rematch", 99 },
    { 0x4831C6, 1, "50% Damage", 99 },
    { 0x4831C7, 1, "Slow FS Charging", 99 },
    { 0x4831C8, 1, "Weaken Minions", 99 },
    { 0x4831C9, 1, "Health Drain", 99 },
    { 0x4831CA, 1, "Disable Items", 99 },
    { 0x4831CB, 1, "Shield Spacer", 99 },
    { 0x4831CC, 1, "Sluggish Shield", 99 },
    { 0x4831CE, 2, "Snack (S)", 999 },
    { 0x4831D0, 2, "Snack (M)", 999 },
    { 0x4831D2, 2, "Snack (L)", 999 },
};

#define NMONEY   ((int)(sizeof(MONEY) / sizeof(*MONEY)))
#define NSUPPORT ((int)(sizeof(SUPPORT) / sizeof(*SUPPORT)))

static const Val *table(int g, int *n)
{
    if (g == G_MONEY) { *n = NMONEY; return MONEY; }
    if (g == G_SUPPORT) { *n = NSUPPORT; return SUPPORT; }
    *n = 0;
    return NULL;
}

static u32 rd(const u8 *b, const Val *v)
{
    u32 x = 0;
    for (int i = 0; i < v->bytes; i++) x |= (u32)b[v->off + i] << (8 * i);
    return x;
}

static bool ssbu_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    (void)b;
    if (size != SSBU_SIZE) {
        snprintf(err, errsz, "This system_data.bin isn't the size the editor knows (5,982,968 bytes), so it was left alone.");
        return false;
    }
    return true;
}

static int ssbu_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    int n;
    const Val *t = table(g, &n);
    if (size != SSBU_SIZE || !t) return 0;
    Field *f = fields_alloc(n);
    if (!f) return -1;
    char id[16];
    for (int i = 0; i < n; i++) {
        s64 v = rd(b, &t[i]);
        snprintf(id, sizeof(id), "%06X", (unsigned)t[i].off);
        field_int(&f[i], t[i].name, id, v, 0, v > t[i].max ? v : t[i].max, true);
    }
    *out = f;
    return n;
}

static void ssbu_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    int tn;
    const Val *t = table(g, &tn);
    if (size != SSBU_SIZE || !t) return;
    char id[16];
    for (int k = 0; k < n; k++) {
        const Field *x = &f[k];
        if (!x->changed || x->kind != FIELD_INT || x->value < 0 || x->value > x->max) continue;
        for (int i = 0; i < tn; i++) {
            snprintf(id, sizeof(id), "%06X", (unsigned)t[i].off);
            if (strcmp(id, x->id)) continue;
            u64 lim = t[i].bytes == 4 ? 0xFFFFFFFFull : (1ull << (8 * t[i].bytes)) - 1;
            if ((u64)x->value > lim) break;
            for (int j = 0; j < t[i].bytes; j++) b[t[i].off + j] = (u8)((u64)x->value >> (8 * j));
            break;
        }
    }
}

static const char *const SSBU_GROUPS[] = { "Gold, SP and tickets", "Support items and snacks" };
_Static_assert(sizeof(SSBU_GROUPS) / sizeof(*SSBU_GROUPS) == NGROUPS, "groups");

const GameMod MOD_SSBU = { "Super Smash Bros. Ultimate", NGROUPS, SSBU_GROUPS, ssbu_check, ssbu_fields, ssbu_apply,
                           "Max all",
                           "Smash is played online a lot: never go online with an edited save, or Nintendo can ban "
                           "the console. Fighters, spirits, music and stages can't be unlocked here.", NULL, NULL };
