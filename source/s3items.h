#pragma once
/* Splatoon 3 item ids, read from the player's own copy of the game: the RomFS tables
 * RSDB/<Name>.Product.<tag>.rstbl.byml.zs (zstd, then BYML v7), and the ability names
 * from the main file. Nothing of the game is in this app. The tables and filters are the
 * ones Kalamar's s3save.py (github.com/CyriacFR/Kalamar, MIT) uses for its unlock_all. */
#include "common.h"

enum { S3I_WEAPON, S3I_BANNER, S3I_ADJECTIVE, S3I_SUBJECT, S3I_EMOTE, S3I_KINDS };
enum { S3G_HEAD, S3G_CLOTHES, S3G_SHOES, S3G_PARTS };

typedef struct { s32 id, rarity, skill; } S3GearInfo;

typedef struct {
    s32 *ids[S3I_KINDS];          /* sorted, no repeats */
    int n[S3I_KINDS];
    S3GearInfo *gear[S3G_PARTS];  /* sorted by id; only gear a player can own */
    int ngear[S3G_PARTS];
    bool gear_ok;                 /* false: the ability names weren't known, so no gear */
    int gear_unknown_skill;       /* left out: its ability isn't in the main file's list */
} S3Items;

#define S3_RSDB_MAX_FILE  (16u << 20)
#define S3_RSDB_MAX_PLAIN (64u << 20)
#define S3_ENUM_MAX       8192

/* The tables this needs, for messages. */
extern const char *const S3_RSDB_TABLES[];
extern const int S3_RSDB_TABLES_N;

/* Reads the tables from dir (a copy of the game's RSDB folder). abilities: the ability
 * enum text from main ("None = -1 , MainInk_Save = 0 , ..."), or NULL to leave gear out.
 * On failure err says why and *out is empty. */
bool s3items_load(const char *dir, const char *abilities, S3Items *out, char *err, size_t errsz);
void s3items_free(S3Items *it);

/* The value of name in an enum text like the one above. */
bool s3_enum_value(const char *text, const char *name, size_t namelen, s32 *value);

/* BYML v7 (as in the RSDB tables), read in place. Exposed for the tests. */
typedef struct {
    const u8 *b;
    size_t n;
    u32 koff, kcount, soff, scount;
} S3Byml;
bool s3byml_open(S3Byml *y, const u8 *b, size_t n);
/* The root array's rows, each a dict: calls fn(y, dict offset, count, ctx). */
bool s3byml_rows(const S3Byml *y, bool (*fn)(const S3Byml *, size_t, u32, void *), void *ctx);
bool s3byml_int(const S3Byml *y, size_t dict, u32 cnt, const char *key, s64 *v);
bool s3byml_str(const S3Byml *y, size_t dict, u32 cnt, const char *key, const char **s, size_t *len);
