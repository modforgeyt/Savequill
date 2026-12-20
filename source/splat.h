#pragma once
#include "common.h"

typedef enum {
    GAME_OTHER, GAME_SPLATOON2, GAME_SPLATOON3, GAME_SMO, GAME_MK8D,
    GAME_MIITOPIA, GAME_LTD, GAME_BOTW, GAME_TOTK, GAME_BTD5,
    GAME_WONDER, GAME_LM2HD, GAME_LM3,
    GAME_LA, GAME_KIRBYRTDL, GAME_HWDE, GAME_PEACH,
    GAME_PMOK, GAME_SSBU, GAME_CELESTE,
    /* Added later; game_has_collectables() says which of these have editors. */
    GAME_ACNH, GAME_SM3DWBF, GAME_DELTARUNE, GAME_UNDERTALE, GAME_SKYRIM, GAME_WARIOWARE_MI, GAME_SMG2,
    GAME_MPS, GAME_SUIKA, GAME_SNIPPER, GAME_PVZ, GAME_NSS, GAME_MRKB, GAME_UNO, GAME_YOSHICW, GAME_TTYD,
    GAME_MRSOH, GAME_MVDK, GAME_MSTOKYO, GAME_CAPTOAD, GAME_KIRBYFL, GAME_SKDIG,
    GAME_HK, GAME_POKEMON,
    GAME_STARDEW, GAME_CUPHEAD, GAME_ETG, GAME_STS, GAME_LGPE, GAME_HADES, GAME_MOONLIGHTER,
    /* Text saves edited by named.c, in the order of named_list.h. */
#define NV(name, tid, title) GAME_##name,
#include "named_list.h"
#undef NV
    /* Binary saves edited by more.c, in the order of more_list.h. */
#define MG(name, tid, title) GAME_##name,
#include "more_list.h"
#undef MG
    GAME_END_,
    GAME_LAST = GAME_END_ - 1,
} GameKind;

GameKind game_kind(u64 app_id, const char *name);
/* save.dat is encrypted and signed: raw edits break it. */
bool game_save_encrypted(GameKind k);
/* Has a named editor for coins, items and stats. */
bool game_has_collectables(GameKind k);
const char *game_note(GameKind k);

#define BAN_WARNING_TEXT \
    "Don't take edited saves online. Nintendo can ban your console. Test on emuMMC with the console offline."

/* What can be read from a Splatoon 2 save.dat without decrypting it.
 * Layout (wiki.oatmealdome.me/Save): 0x10-byte header (version, dev version, CRC32, pad),
 * AES-128-CBC body, 0x30-byte footer (IV, key seed, AES-CMAC). */
typedef struct {
    u32 version;
    u32 dev_version;
    u32 crc;
    size_t size;
    size_t expected;   /* size this version should have, 0 if unknown */
    bool size_ok;
    bool body_aligned; /* body length is a multiple of the AES block size */
} Splat2Info;

/* Returns false if the buffer is too small to be a Splatoon 2 save. */
bool splat2_parse(const u8 *buf, size_t size, Splat2Info *out);
/* One-paragraph human summary of the info. */
void splat2_describe(const Splat2Info *i, char *out, size_t outsz);
