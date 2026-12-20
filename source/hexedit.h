#pragma once
#include "fsutil.h"
#include "saves.h"
#include "splat.h"

#define HEX_MAX_FILE (64u * 1024u * 1024u)

typedef struct {
    const SaveEntry *save;
    GameKind kind;
    const char *dev;       /* mounted device to commit, e.g. "save" */
    const char *dev_root;  /* e.g. "save:/" */
    bool read_only;        /* view only (encrypted saves) */
    bool backed_up;        /* a backup was made this session */
    bool always_backup;    /* back up before the first write even if Settings turned it off */
    char backup_path[PATH_LEN];
} EditCtx;

/* Opens a file in the editor. Changes are written only when the user saves. */
void hexedit_run(EditCtx *ctx, const char *path);

/* Writes buf[lo, hi) over the same bytes of path: asks first and backs up first if the
 * settings say so, commits in chunks, and shows the result. Returns true when written. */
bool edit_write(EditCtx *ctx, const char *path, const u8 *buf, size_t lo, size_t hi, const char *what);
/* Writes a whole new file of n bytes over one of old_size bytes, growing or shrinking it.
 * Same questions and backup as edit_write. */
bool edit_write_file(EditCtx *ctx, const char *path, const u8 *buf, size_t n, size_t old_size, const char *what);

/* Standard CRC-32 (zlib / IEEE 802.3). */
u32 crc32_calc(const u8 *data, size_t len);
/* Parses user input for a byte (hex), a 32-bit value (decimal, may be negative) or an offset (hex). */
bool parse_byte(const char *s, u8 *out);
bool parse_u32_value(const char *s, u32 *out);
bool parse_offset(const char *s, size_t limit, size_t *out);
