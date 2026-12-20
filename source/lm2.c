// Luigi's Mansion 2 HD profile1.txt to profile3.txt (binary, despite the name). Layout, limits and
// checksum from TollyH's LM2_SaveEditor research (README and SaveTools; the repository has no
// license, so only the facts are used, and this code is written from them):
//   0x00 title screen section (0x1A bytes): data CRC, version CRC 0x49270C7B, summary values.
//   0x1A in-game section (0xF2A bytes): data CRC, version CRC 0x3DAAEBA5, save version 3, data.
// Each data CRC covers its section from +4 to the section's end. CRC-32 with the usual table,
// starting at 0 and with no final XOR. The game refuses a profile whose checks don't match, so
// every write here fixes both. The title section is only what the title screen shows; the game
// rebuilds it from the in-game section on its next save.
#include "games.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LM2_SIZE        0xF44
#define LM2_GAME        0x1A
#define LM2_TITLE_VER   0x49270C7Bu
#define LM2_GAME_VER    0x3DAAEBA5u
#define LM2_SAVE_VER    3

/* Absolute offsets in the Switch file. */
#define O_T_TREASURE    0x0B   /* title screen copy of the treasure total */
#define O_M_DONE        0x0826 /* [60] mission cleared */
#define O_M_LOCKED      0x0862 /* [60] mission locked */
#define O_M_GRADE       0x089E /* [60] 0 bronze, 1 silver, 2 gold, 0xFF none yet */
#define O_E_COUNT       0x0C22 /* [29] Evershade ghosts caught */
#define O_T_STATE       0x0D0F /* [45] tower ghost: 2 = caught */
#define O_T_COUNT       0x0D3C /* [45] tower ghosts caught */
#define O_GEMS          0x0E1D /* [78] gem collected */
#define O_HAS_POLTER    0x0EB9
#define O_MARIO_SEEN    0x0EBB
#define O_TREASURE      0x0EBD /* int32 */
#define O_DARKLIGHT     0x0EC9 /* 1 to 3 */
#define O_POLTERGUST    0x0ECB /* 1 to 3 */
#define O_SUPER         0x0ECD
#define O_ENDLESS       0x0F35 /* [4] endless tower unlocked */
#define O_RANDOM        0x0F39 /* random tower unlocked */

#define TREASURE_MAX    999999
#define GHOST_MAX       99

static const char *const MANSION[5] = { "Gloomy Manor", "Haunted Towers", "Old Clockworks", "Secret Mine", "Treacherous Mansion" };

/* Real missions: index into the 60-entry arrays, and its name in the game's letters. */
static const struct { u8 i; const char *name; } MISSIONS[] = {
    { 0, "A-1" }, { 1, "A-2" }, { 2, "A-3" }, { 3, "A-4" }, { 4, "A-5" }, { 5, "A Boss" }, { 7, "A Bonus" },
    { 10, "B-1" }, { 11, "B-2" }, { 12, "B-3" }, { 13, "B-4" }, { 14, "B-5" }, { 15, "B Boss" }, { 18, "B Bonus" },
    { 20, "C-1" }, { 21, "C-2" }, { 22, "C-3" }, { 23, "C-4" }, { 24, "C-5" }, { 25, "C Boss" }, { 27, "C Bonus" },
    { 30, "D-1" }, { 31, "D-2" }, { 32, "D-3" }, { 35, "D Boss" }, { 38, "D Bonus" },
    { 40, "E-1" }, { 41, "E-2" }, { 42, "E-3" }, { 43, "E-4" }, { 44, "E-5" }, { 46, "E Boss" }, { 49, "E Bonus" },
    { 50, "King Boo" },
};
#define NMISSIONS ((int)(sizeof(MISSIONS) / sizeof(*MISSIONS)))

/* Gems in each mansion, in the order the vault shows them (index within the mansion's 13). */
static const u8 GEM_ORDER[13] = { 7, 11, 0, 3, 2, 6, 10, 8, 4, 1, 9, 12, 5 };

static const struct { u8 i; const char *name; } EVERSHADE[] = {
    { 12, "Greenie" }, { 1, "Slammer" }, { 9, "Hider" }, { 24, "Sneaker" }, { 6, "Creeper" },
    { 26, "Sister Melinda" }, { 27, "Sister Belinda" }, { 28, "Sister Herlinda" }, { 7, "Gobber" }, { 15, "Boffin" },
    { 13, "Strong Greenie" }, { 2, "Strong Slammer" }, { 10, "Strong Hider" }, { 25, "Strong Sneaker" },
    { 8, "Strong Gobber" }, { 19, "Grouchy Possessor" }, { 20, "Harsh Possessor" }, { 21, "Overset Possessor" },
    { 22, "Scornful Possessor" }, { 23, "Tough Possessor" }, { 16, "Boffin Elder" }, { 17, "Strong Boffin" },
    { 14, "Gold Greenie" }, { 3, "Polterpup (story)" }, { 4, "Polterpups (tower)" }, { 5, "Big Polterpups" },
    { 18, "The Brain" },
};
#define NEVERSHADE ((int)(sizeof(EVERSHADE) / sizeof(*EVERSHADE)))

static const struct { u8 i; const char *name; } TOWER[] = {
    { 40, "Bomb Brothers" }, { 41, "Scarab Nabber" }, { 42, "Terrible Teleporter" }, { 43, "Primordial Goo" },
    { 44, "Creeper Creator" }, { 0, "Fright Knight" }, { 1, "Snug Thug" }, { 2, "Sleek Sneaker" },
    { 3, "Tether Jacket" }, { 4, "Spectral Sloth" }, { 5, "Blue Pimpernel" }, { 6, "Sunflower" },
    { 7, "Pink Zinnia" }, { 8, "Violet" }, { 9, "Daisy" }, { 10, "Melon-choly" }, { 11, "Aweberry" },
    { 12, "Scorn" }, { 13, "Fright Egg" }, { 14, "Terrorange" }, { 15, "Spooky Spook" }, { 16, "Scars" },
    { 17, "Skoul" }, { 18, "Jack-goo'-lantern" }, { 19, "Blimp Reaper" }, { 20, "Dreadonfly" },
    { 21, "Shadybird" }, { 22, "Terrorfly" }, { 23, "Blobberfly" }, { 24, "Grumble Bee" }, { 25, "Horrorca" },
    { 26, "Clown Fishy" }, { 27, "Shriek Shark" }, { 28, "Pondguin" }, { 29, "Snapper" }, { 30, "Bad-minton" },
    { 31, "American Footbrawl" }, { 32, "Tennis Menace" }, { 33, "Goolf" }, { 34, "Ball Hog" },
    { 35, "Maligator" }, { 36, "Banegal" }, { 37, "Zebrawl" }, { 38, "Leoprank" }, { 39, "Full Moo" },
};
#define NTOWER ((int)(sizeof(TOWER) / sizeof(*TOWER)))

static const char *const TOWER_MODE[4] = { "Hunter", "Rush", "Polterpup", "Surprise" };

/* CRC-32 (reflected, polynomial EDB88320), starting at 0 with no final XOR. */
u32 lm2_crc(const u8 *p, size_t n)
{
    static u32 t[256];
    static bool ready;
    if (!ready) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        ready = true;
    }
    u32 c = 0;
    for (size_t i = 0; i < n; i++) c = t[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}

/* Writes both data CRCs. */
void lm2_fix(u8 *b, size_t size)
{
    if (size != LM2_SIZE) return;
    put32(b, lm2_crc(b + 4, LM2_GAME - 4));
    put32(b + LM2_GAME, lm2_crc(b + LM2_GAME + 4, LM2_SIZE - LM2_GAME - 4));
}

static bool lm2_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size != LM2_SIZE) {
        snprintf(err, errsz, "This file is %zu bytes. A Luigi's Mansion 2 HD profile is %u bytes.", size, LM2_SIZE);
        return false;
    }
    if (le32(b + 4) != LM2_TITLE_VER || le32(b + LM2_GAME + 4) != LM2_GAME_VER || le32(b + LM2_GAME + 8) != LM2_SAVE_VER) {
        snprintf(err, errsz, "This file doesn't start like a Luigi's Mansion 2 HD profile (version 3).");
        return false;
    }
    if (le32(b) != lm2_crc(b + 4, LM2_GAME - 4) || le32(b + LM2_GAME) != lm2_crc(b + LM2_GAME + 4, LM2_SIZE - LM2_GAME - 4)) {
        snprintf(err, errsz, "This profile's checksum doesn't match, so it's damaged or was changed by another tool. "
                             "The game won't load it as it is.");
        return false;
    }
    return true;
}

static s32 treasure(const u8 *b) { return (s32)le32(b + O_TREASURE); }

/* A switch that can only be turned on, or a line saying it already is. */
static void on_only(Field *x, const char *label, const char *id, bool on, const char *on_text)
{
    field_int(x, label, id, 0, 0, 1, true);
    if (on) {
        x->kind = FIELD_TEXT;
        x->bulk = false;
        snprintf(x->text, sizeof(x->text), "%s", on_text);
    } else {
        x->kind = FIELD_BOOL;
    }
}

static void level_field(Field *x, const char *label, const char *id, u8 v)
{
    field_int(x, label, id, v, v < 1 ? v : 1, v > 3 ? v : 3, true);
}

static int lm2_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    if (size != LM2_SIZE) return 0;
    Field *f = fields_alloc(NMISSIONS * 3);
    if (!f) return -1;
    int n = 0;
    char id[16], label[96];
    if (g == 0) {
        s32 t = treasure(b);
        field_int(&f[n++], "Treasure (total)", "t", t, t < 0 ? t : 0, t > TREASURE_MAX ? t : TREASURE_MAX, true);
        level_field(&f[n++], "Poltergust level (1 to 3)", "p", b[O_POLTERGUST]);
        level_field(&f[n++], "Dark-Light level (1 to 3)", "d", b[O_DARKLIGHT]);
        field_int(&f[n], "Super Poltergust", "s", b[O_SUPER] != 0, 0, 1, true);
        f[n++].kind = FIELD_BOOL;
    } else if (g == 1) {
        for (int k = 0; k < NMISSIONS; k++) {
            int i = MISSIONS[k].i;
            const char *m = MANSION[i / 10 < 5 ? i / 10 : 4];
            snprintf(id, sizeof(id), "c%d", k);
            snprintf(label, sizeof(label), "%s %s: cleared", i == 50 ? "" : m, MISSIONS[k].name);
            field_int(&f[n], label[0] == ' ' ? label + 1 : label, id, b[O_M_DONE + i] != 0, 0, 1, true);
            f[n++].kind = FIELD_BOOL;
            snprintf(id, sizeof(id), "u%d", k);
            snprintf(label, sizeof(label), "%s %s: unlocked", i == 50 ? "" : m, MISSIONS[k].name);
            field_int(&f[n], label[0] == ' ' ? label + 1 : label, id, b[O_M_LOCKED + i] == 0, 0, 1, true);
            f[n++].kind = FIELD_BOOL;
            snprintf(id, sizeof(id), "r%d", k);
            snprintf(label, sizeof(label), "%s %s: gold rank", i == 50 ? "" : m, MISSIONS[k].name);
            field_int(&f[n], label[0] == ' ' ? label + 1 : label, id, b[O_M_GRADE + i] == 2, 0, 1, true);
            f[n++].kind = FIELD_BOOL;
        }
    } else if (g == 2) {
        for (int m = 0; m < 5; m++)
            for (int k = 0; k < 13; k++) {
                int i = m * 13 + GEM_ORDER[k];
                snprintf(id, sizeof(id), "g%d", i);
                snprintf(label, sizeof(label), "%s gem %d", MANSION[m], k + 1);
                field_int(&f[n], label, id, b[O_GEMS + i] != 0, 0, 1, true);
                f[n++].kind = FIELD_BOOL;
            }
    } else if (g == 3) {
        for (int k = 0; k < NEVERSHADE; k++) {
            u8 v = b[O_E_COUNT + EVERSHADE[k].i];
            snprintf(id, sizeof(id), "e%d", k);
            field_int(&f[n++], EVERSHADE[k].name, id, v, 0, v > GHOST_MAX ? v : GHOST_MAX, true);
        }
    } else if (g == 4) {
        for (int k = 0; k < NTOWER; k++) {
            snprintf(id, sizeof(id), "w%d", k);
            on_only(&f[n++], TOWER[k].name, id, b[O_T_STATE + TOWER[k].i] == 2, "Caught");
        }
    } else {
        for (int k = 0; k < 4; k++) {
            snprintf(id, sizeof(id), "x%d", k);
            snprintf(label, sizeof(label), "%s endless floors", TOWER_MODE[k]);
            on_only(&f[n++], label, id, b[O_ENDLESS + k] != 0, "Unlocked");
        }
        on_only(&f[n++], "Random tower", "y0", b[O_RANDOM] != 0, "Unlocked");
    }
    *out = f;
    return n;
}

static void lm2_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    if (size != LM2_SIZE) return;
    for (int k = 0; k < n; k++) {
        if (!f[k].changed || f[k].value < f[k].min || f[k].value > f[k].max) continue;
        char *end;
        long i = f[k].id[1] ? strtol(f[k].id + 1, &end, 10) : 0;
        if (f[k].id[1] && *end) continue;
        s64 v = f[k].value;
        bool on = f[k].kind == FIELD_BOOL && v == 1;
        switch (g * 256 + f[k].id[0]) {
            case 0 * 256 + 't':
                if (f[k].kind != FIELD_INT || v < -0x7FFFFFFFLL || v > 0x7FFFFFFFLL) break;
                put32(b + O_TREASURE, (u32)(s32)v);
                put32(b + O_T_TREASURE, (u32)(s32)v);
                break;
            case 0 * 256 + 'p': if (v >= 0 && v <= 255) b[O_POLTERGUST] = (u8)v; break;
            case 0 * 256 + 'd': if (v >= 0 && v <= 255) b[O_DARKLIGHT] = (u8)v; break;
            case 0 * 256 + 's': if (f[k].kind == FIELD_BOOL) b[O_SUPER] = on; break;
            case 1 * 256 + 'c': {
                if (i < 0 || i >= NMISSIONS || f[k].kind != FIELD_BOOL) break;
                int m = MISSIONS[i].i;
                b[O_M_DONE + m] = on;
                if (on) {
                    b[O_M_LOCKED + m] = 0;                       /* a cleared mission is open */
                    if (b[O_M_GRADE + m] > 2) b[O_M_GRADE + m] = 0; /* bronze, the lowest grade */
                    if (m == 0) b[O_HAS_POLTER] = 1;             /* A-1 gives the Poltergust */
                    if (m == 42) b[O_MARIO_SEEN] = 1;            /* E-3 finds Mario */
                }
                break;
            }
            case 1 * 256 + 'u':
                if (i >= 0 && i < NMISSIONS && f[k].kind == FIELD_BOOL) b[O_M_LOCKED + MISSIONS[i].i] = !on;
                break;
            case 1 * 256 + 'r': {
                if (i < 0 || i >= NMISSIONS || f[k].kind != FIELD_BOOL) break;
                u8 *gr = &b[O_M_GRADE + MISSIONS[i].i];
                if (on) *gr = 2;
                else if (*gr == 2) *gr = 1; /* off: down to silver */
                break;
            }
            case 2 * 256 + 'g':
                if (i >= 0 && i < 78 && f[k].kind == FIELD_BOOL) b[O_GEMS + i] = on;
                break;
            case 3 * 256 + 'e':
                if (i >= 0 && i < NEVERSHADE && v >= 0 && v <= 255) b[O_E_COUNT + EVERSHADE[i].i] = (u8)v;
                break;
            case 4 * 256 + 'w':
                if (i >= 0 && i < NTOWER && on) {
                    int t = TOWER[i].i;
                    b[O_T_STATE + t] = 2;
                    if (b[O_T_COUNT + t] == 0) b[O_T_COUNT + t] = 1;
                }
                break;
            case 5 * 256 + 'x': if (i >= 0 && i < 4 && on) b[O_ENDLESS + i] = 1; break;
            case 5 * 256 + 'y': if (on) b[O_RANDOM] = 1; break;
            default: break;
        }
    }
    lm2_fix(b, size);
}

static const char *const LM2_GROUPS[] = { "Treasure and upgrades", "Missions", "Gems", "Evershade ghosts",
                                          "Tower ghosts", "Tower modes" };

const GameMod MOD_LM2 = { "Luigi's Mansion 2 HD", 6, LM2_GROUPS, lm2_check, lm2_fields, lm2_apply, "Max all",
                          "The checksums are fixed before writing.", NULL, NULL };
