// Super Mario Bros. Wonder game_data.sav, a gamedata .sav (see gdsav.h), no checksum. The only
// two fields with a published key are the coin counters: hashes 0x17F0BB21 (coins) and
// 0xF4EE6827 (flower coins), from MemetendoYT's SMBW-SaveGame-Editor. That's one unofficial
// source and the names behind the hashes aren't public, so the save question asks to compare
// both numbers with the game first. Flower coins top out at 999 (Super Mario Wiki); 100 coins
// turn into a life, so the coin counter stays under 100.
#include "games.h"
#include "gdsav.h"
#include <stdio.h>
#include <stdlib.h>

static const struct { const char *label; u32 hash; u32 max; } COINS[] = {
    { "Coins", 0x17F0BB21u, 99 },
    { "Flower coins", 0xF4EE6827u, 999 },
};
#define NCOINS ((int)(sizeof(COINS) / sizeof(*COINS)))

static bool find(const u8 *b, size_t size, int i, GdEntry *e)
{
    return gd_find(b, size, COINS[i].hash, e) && e->type == GD_INT;
}

static bool wonder_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    GdEntry e;
    if (!gd_check(b, size)) {
        snprintf(err, errsz, "This game_data.sav isn't in the format the editor knows.");
        return false;
    }
    for (int i = 0; i < NCOINS; i++)
        if (!find(b, size, i, &e)) {
            snprintf(err, errsz, "This game_data.sav has no %s counter where the editor expects one.", COINS[i].label);
            return false;
        }
    return true;
}

static int wonder_fields(const u8 *b, size_t size, int g, Field **out)
{
    (void)g;
    *out = NULL;
    Field *f = fields_alloc(NCOINS);
    if (!f) return -1;
    int n = 0;
    char id[16];
    for (int i = 0; i < NCOINS; i++) {
        GdEntry e;
        if (!find(b, size, i, &e)) continue;
        s32 v = (s32)gd_u32(b, e.slot);
        snprintf(id, sizeof(id), "c%d", i);
        field_int(&f[n++], COINS[i].label, id, v, v < 0 ? v : 0, v > (s32)COINS[i].max ? v : (s64)COINS[i].max, true);
    }
    if (n == 0) { free(f); return 0; }
    *out = f;
    return n;
}

static void wonder_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    (void)g;
    for (int k = 0; k < n; k++) {
        if (!f[k].changed || f[k].kind != FIELD_INT || f[k].value < f[k].min || f[k].value > f[k].max) continue;
        if (f[k].id[0] != 'c' || f[k].id[1] < '0' || f[k].id[1] >= '0' + NCOINS || f[k].id[2]) continue;
        GdEntry e;
        int i = f[k].id[1] - '0';
        if (f[k].value < -0x7FFFFFFFLL || f[k].value > 0x7FFFFFFFLL || !find(b, size, i, &e)) continue;
        gd_set_u32(b, e.slot, (u32)(s32)f[k].value);
    }
}

static const char *const WONDER_GROUPS[] = { "Coins and flower coins" };

const GameMod MOD_WONDER = { "Super Mario Bros. Wonder", 1, WONDER_GROUPS, wonder_check, wonder_fields, wonder_apply,
                             "Max all",
                             "These two counters come from one unofficial editor. Only save if Coins and Flower coins "
                             "showed the same numbers as the game before you changed them.", NULL, NULL };
