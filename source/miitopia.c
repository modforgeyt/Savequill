// Miitopia (Switch) main.sav. Offsets from Brionjv's Miitopia-Save-Editor-Switch-Version
// (MIT License). The file has no checksum.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>

#define MII_OUTINGS 0x2E80
#define MII_MIN_SIZE (MII_OUTINGS + 15)
#define MII_GRUBS 0x3C   /* one byte per grub, 0x3C to 0xFF */
#define MII_NGRUBS 196
#define MII_GRUB_MAX 99

/* Each is a set of bits; Brionjv's editor writes the full value to unlock them all. Which bit is
 * which isn't documented, so they're offered only as "unlock every one". */
static const struct { const char *label; u32 off; int bytes; u32 all; } UNLOCKS[] = {
    { "Every job", 0x144, 2, 0x3FFF },
    { "Every amiibo outfit", 0x2B4, 4, 0xFFFFFFFFu },
    { "Every sprinkle", 0x110, 1, 0xFF },
    { "Every inn option", 0x124F6C, 4, 0xFFFFFFFFu },
};
#define NUNLOCKS ((int)(sizeof(UNLOCKS) / sizeof(*UNLOCKS)))

static const struct { const char *label; u32 off; int bytes; u32 max; } MAIN[] = {
    { "Gold", 0x34, 4, 999999 },
    { "HP Bananas", 0x38, 2, 999 },
    { "MP Candy", 0x3A, 2, 999 },
    { "Game tickets", 0x84A, 2, 999 },
};
#define NMAIN ((int)(sizeof(MAIN) / sizeof(*MAIN)))

static const char *const OUTINGS[15] = {
    "Seaside", "Cafe", "Fishing", "Karaoke", "Museum", "Skygazing", "Park", "Ranch", "Shopping",
    "Cinema", "Library", "Botanical Garden", "Cooking School", "Fitness Studio", "Horse outing",
};

static bool mii_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    (void)b;
    if (size >= MII_MIN_SIZE) return true;
    snprintf(err, errsz, "This main.sav is only %zu bytes, smaller than a Miitopia save.", size);
    return false;
}

static u32 rd(const u8 *b, int i) { return MAIN[i].bytes == 4 ? le32(b + MAIN[i].off) : le16(b + MAIN[i].off); }

static int mii_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (size < MII_MIN_SIZE) return 0;
    Field *f = fields_alloc(MII_NGRUBS);
    if (!f) return -1;
    int n = 0;
    char id[16], label[64];
    if (g == 2) {
        for (int i = 0; i < MII_NGRUBS; i++) {
            u8 v = b[MII_GRUBS + i];
            snprintf(id, sizeof(id), "g%d", i);
            snprintf(label, sizeof(label), "Grub %d", i + 1);
            field_int(&f[n++], label, id, v, 0, v > MII_GRUB_MAX ? v : MII_GRUB_MAX, true);
        }
    } else if (g == 3) {
        for (int i = 0; i < NUNLOCKS; i++) {
            if (size < UNLOCKS[i].off + (u32)UNLOCKS[i].bytes) continue;
            const u8 *q = b + UNLOCKS[i].off;
            u32 v = UNLOCKS[i].bytes == 4 ? le32(q) : UNLOCKS[i].bytes == 2 ? le16(q) : q[0];
            Field *x = &f[n++];
            snprintf(id, sizeof(id), "u%d", i);
            field_int(x, UNLOCKS[i].label, id, 0, 0, 1, true);
            if ((v & UNLOCKS[i].all) == UNLOCKS[i].all) {
                x->kind = FIELD_TEXT;  /* already all unlocked; nothing to turn off */
                x->bulk = false;
                snprintf(x->text, sizeof(x->text), "All unlocked");
            } else {
                x->kind = FIELD_BOOL;
            }
        }
    } else if (g == 0) {
        for (int i = 0; i < NMAIN; i++) {
            u32 v = rd(b, i);
            snprintf(id, sizeof(id), "m%d", i);
            field_int(&f[n++], MAIN[i].label, id, v, 0, v > MAIN[i].max ? v : MAIN[i].max, true);
        }
    } else {
        for (int i = 0; i < 15; i++) {
            snprintf(id, sizeof(id), "o%d", i);
            snprintf(label, sizeof(label), "%s tickets", OUTINGS[i]);
            field_int(&f[n++], label, id, b[MII_OUTINGS + i], 0, 255, true);
        }
    }
    *out = f;
    return n;
}

static void mii_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size < MII_MIN_SIZE) return;
    for (int k = 0; k < n; k++) {
        if (!f[k].changed || f[k].value < f[k].min || f[k].value > f[k].max) continue;
        char *end;
        long i = strtol(f[k].id + 1, &end, 10);
        if (*end) continue;
        if (g == 0 && f[k].id[0] == 'm' && i >= 0 && i < NMAIN) {
            if (MAIN[i].bytes == 4) put32(b + MAIN[i].off, (u32)f[k].value);
            else if (f[k].value <= 0xFFFF) put16(b + MAIN[i].off, (u16)f[k].value);
        } else if (g == 1 && f[k].id[0] == 'o' && i >= 0 && i < 15 && f[k].value <= 255) {
            b[MII_OUTINGS + i] = (u8)f[k].value;
        } else if (g == 2 && f[k].id[0] == 'g' && i >= 0 && i < MII_NGRUBS && f[k].value <= 255) {
            b[MII_GRUBS + i] = (u8)f[k].value;
        } else if (g == 3 && f[k].id[0] == 'u' && i >= 0 && i < NUNLOCKS && f[k].kind == FIELD_BOOL && f[k].value == 1 &&
                   size >= UNLOCKS[i].off + (u32)UNLOCKS[i].bytes) {
            u8 *q = b + UNLOCKS[i].off;
            /* Turn on every bit of the set and keep any other bits the game uses. */
            if (UNLOCKS[i].bytes == 4) put32(q, le32(q) | UNLOCKS[i].all);
            else if (UNLOCKS[i].bytes == 2) put16(q, (u16)(le16(q) | UNLOCKS[i].all));
            else q[0] = (u8)(q[0] | UNLOCKS[i].all);
        }
    }
}

static const char *const MII_GROUPS[] = { "Gold and items", "Outing tickets", "Grubs", "Jobs, outfits and more" };

const GameMod MOD_MIITOPIA = { "Miitopia", 4, MII_GROUPS, mii_check, mii_fields, mii_apply, "Max all", "", NULL, NULL };
