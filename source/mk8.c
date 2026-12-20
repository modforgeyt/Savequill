#include "mk8.h"
#include "hexedit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int group; const char *label; u32 off; u32 max; } Stat;

/* From EdiZon's MK8 config. Online ratings and online results are left out:
 * they change what other players see. */
static const Stat STATS[] = {
    { MK8_MAIN, "Coins", 0x195C, 99999 },
    { MK8_MAIN, "Drifts", 0x1968, 99999 },
    { MK8_MAIN, "Mini-Turbos", 0x1970, 99999 },
    { MK8_MAIN, "Super Mini-Turbos", 0x1974, 99999 },
    { MK8_MAIN, "Ultra Mini-Turbos", 0x1978, 99999 },
    { MK8_MAIN, "Jump Boosts", 0x1964, 99999 },
    { MK8_WIRELESS, "Racing (All)", 0x1F08, 9999 },
    { MK8_WIRELESS, "Racing (Gold)", 0x1F0C, 9999 },
    { MK8_WIRELESS, "Racing (Silver)", 0x1F10, 9999 },
    { MK8_WIRELESS, "Racing (Bronze)", 0x1F14, 9999 },
    { MK8_WIRELESS, "Balloon Battle (All)", 0x1F18, 9999 },
    { MK8_WIRELESS, "Balloon Battle (Gold)", 0x1F1C, 9999 },
    { MK8_WIRELESS, "Balloon Battle (Silver)", 0x1F20, 9999 },
    { MK8_WIRELESS, "Balloon Battle (Bronze)", 0x1F24, 9999 },
    { MK8_WIRELESS, "Renegade Roundup (All)", 0x1F28, 9999 },
    { MK8_WIRELESS, "Renegade Roundup (Gold)", 0x1F2C, 9999 },
    { MK8_WIRELESS, "Bob-omb Blast (All)", 0x1F38, 9999 },
    { MK8_WIRELESS, "Bob-omb Blast (Gold)", 0x1F3C, 9999 },
    { MK8_WIRELESS, "Bob-omb Blast (Silver)", 0x1F40, 9999 },
    { MK8_WIRELESS, "Bob-omb Blast (Bronze)", 0x1F44, 9999 },
    { MK8_WIRELESS, "Coin Runners (All)", 0x1F48, 9999 },
    { MK8_WIRELESS, "Coin Runners (Gold)", 0x1F4C, 9999 },
    { MK8_WIRELESS, "Coin Runners (Silver)", 0x1F50, 9999 },
    { MK8_WIRELESS, "Coin Runners (Bronze)", 0x1F54, 9999 },
    { MK8_WIRELESS, "Shine Thief (All)", 0x1F58, 9999 },
    { MK8_WIRELESS, "Shine Thief (Gold)", 0x1F5C, 9999 },
    { MK8_WIRELESS, "Shine Thief (Silver)", 0x1F60, 9999 },
    { MK8_WIRELESS, "Shine Thief (Bronze)", 0x1F64, 9999 },
};
#define NSTATS (int)(sizeof(STATS) / sizeof(*STATS))

static u32 rd32le(const u8 *b) { return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24; }
static void wr32le(u8 *b, u32 v) { b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); }

bool mk8_check(const u8 *b, size_t size, char *err, size_t errsz)
{
    if (size < MK8_MIN_SIZE) { snprintf(err, errsz, "The file is too small to be a Mario Kart 8 Deluxe save."); return false; }
    if (memcmp(b, "SUTC", 4) || memcmp(b + 0x48, "SUTC", 4)) {
        snprintf(err, errsz, "The file doesn't start the way a Mario Kart 8 Deluxe save does.");
        return false;
    }
    if (rd32le(b + 0x38) != crc32_calc(b + 0x48, size - 0x48)) {
        snprintf(err, errsz, "The file's checksum doesn't match, so it may be damaged or laid out differently. "
                             "Nothing was changed.");
        return false;
    }
    return true;
}

const char *mk8_group_name(int g) { return g == MK8_MAIN ? "Coins and driving stats" : g == MK8_WIRELESS ? "Local wireless results" : "?"; }

int mk8_fields(const u8 *b, size_t size, int g, Field **out)
{
    *out = NULL;
    int n = 0;
    for (int i = 0; i < NSTATS; i++) n += STATS[i].group == g;
    if (!n) return 0;
    Field *f = calloc((size_t)n, sizeof(*f));
    if (!f) return -1;
    n = 0;
    for (int i = 0; i < NSTATS; i++) {
        if (STATS[i].group != g || STATS[i].off + 4 > size) continue;
        snprintf(f[n].label, sizeof(f[n].label), "%s", STATS[i].label);
        snprintf(f[n].id, sizeof(f[n].id), "0x%X", (unsigned)STATS[i].off);
        f[n].kind = FIELD_INT;
        f[n].value = rd32le(b + STATS[i].off);
        f[n].max = STATS[i].max;
        f[n].bulk = true;
        n++;
    }
    *out = f;
    return n;
}

void mk8_apply(u8 *b, size_t size, int g, const Field *f, int n)
{
    int j = 0;
    for (int i = 0; i < NSTATS && j < n; i++) {
        if (STATS[i].group != g || STATS[i].off + 4 > size) continue;
        if (f[j].changed && f[j].value >= 0 && f[j].value <= STATS[i].max) wr32le(b + STATS[i].off, (u32)f[j].value);
        j++;
    }
}

void mk8_fix_crc(u8 *b, size_t size)
{
    if (size >= MK8_MIN_SIZE) wr32le(b + 0x38, crc32_calc(b + 0x48, size - 0x48));
}
