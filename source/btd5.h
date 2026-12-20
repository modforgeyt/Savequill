#pragma once
/* Bloons TD 5 profile saves (Ninja Kiwi's "DGDATA" files).
 *
 * Layout, as described by BloonsCrypt (github.com/hayleyxyz/BloonsCrypt) and by btd5_nx's save tool
 * (github.com/ChanseyIsTheBest/btd5_nx, MIT), which checked it against real Bloons TD 5 4.7 saves:
 *   0   "DGDATA"
 *   6   8 lower-case hex digits: checksum of the plain text
 *   14  JSON text, byte i stored as plain + 21 + (i % 6)
 * The checksum is a reflected CRC-32 (0xEDB88320, start 0, no final XOR) whose bit loop uses an
 * arithmetic shift, so once bit 31 is set it stays set for the rest of that byte.
 *
 * A file only opens if its header, checksum and JSON all check out, so a file in another format is
 * never changed. Values are edited in place: only the bytes of a changed value move. */
#include "common.h"
#include "games.h"

#define BTD5_HDR 14
#define BTD5_MAX_FILE (4u * 1024u * 1024u)
#define BTD5_SLACK (64u * 1024u)   /* room for edits to make the text longer */

enum { BTD5_OK = 0, BTD5_NOT_DGDATA = -1, BTD5_BAD_CHECK = -2, BTD5_NOT_JSON = -3, BTD5_TOO_BIG = -4, BTD5_NOMEM = -5 };

typedef struct {
    char *j;      /* JSON text, NUL-terminated */
    size_t n;     /* its length */
    size_t cap;   /* bytes allocated for j (text + NUL) */
    bool upper_hex; /* the file wrote its checksum in capitals */
} Btd5Work;

u32  btd5_crc(const u8 *d, size_t n);
/* True if the first bytes look like a DGDATA file (magic and 8 hex digits). */
bool btd5_is_dgdata(const u8 *b, size_t n);
/* Decodes and checks a file into w (w->j is malloc'ed). Returns BTD5_OK or an error above. */
int  btd5_decode(const u8 *raw, size_t n, Btd5Work *w);
/* Encodes w->j, then decodes the result again and compares it before handing it back. */
int  btd5_encode_checked(const char *j, size_t n, bool upper, u8 **out, size_t *outn);
const char *btd5_err(int e);

/* JSON helpers, exposed for the tests. */
bool btd5_json_valid(const char *j, size_t n);
/* Reads the whole number at a path like "Items.MonkeyMoney". */
bool btd5_get_int(const char *j, size_t n, const char *path, s64 *out);

extern const GameMod MOD_BTD5;
