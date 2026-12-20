#pragma once
#include "common.h"

typedef struct {
    u64 save_data_id;
    u64 app_id;
    u64 uid[2];      /* same layout as libnx AccountUid */
    char game[0x80];
    char user[0x40];
    int icon;        /* index for saves_icon(), or -1 */
    bool device;     /* a console-wide save (Animal Crossing's island, for one), shared by every user */
} SaveEntry;

/* Lists account saves and console-wide (device) saves. Returns the count (>= 0) or -1. Free *out with free(). */
int saves_list(SaveEntry **out, bool use_ns);
/* JPEG bytes of a game icon, or NULL. */
const u8 *saves_icon(int icon, size_t *size);
void saves_free_icons(void);
/* Length of the JPEG at the start of b (up to its last FF D9), or 0 if it isn't one. */
size_t saves_jpeg_size(const u8 *b, size_t n);
/* Bytes to write between commits for this save, based on its journal size. */
size_t saves_commit_chunk(const SaveEntry *e);

/* Copies a name keeping only valid UTF-8 without control characters. */
void saves_copy_name(char *out, size_t outsz, const char *in, size_t inmax);
/* Error text for a result code, e.g. "0x1234 (2002-0001)". */
const char *rc_str(u32 rc);
