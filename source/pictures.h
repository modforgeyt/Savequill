#pragma once
#include "common.h"

/* Item pictures that the player puts on the SD card themselves, one folder per game:
 *   <app folder>/pictures/<title ID>/<name>.png (or .jpg)
 * <name> is the item's own game name (when the editor knows it) or its label, in lower case, with
 * anything other than a-z, 0-9 and - written as _ ("Korok Seed" -> korok_seed.png). Nothing is bundled
 * with the app. Pictures go through ui_draw_icon as icon numbers from PIC_ID_BASE up. */
#define PIC_ID_BASE   0x10000
#define PIC_FILE_MAX  (512u * 1024u)
#define PIC_DIM_MAX   1024

void pics_open(u64 app_id);              /* start a game: forgets the last game's pictures */
void pics_close(void);
bool pics_any(void);                      /* this game has a pictures folder */
/* Icon number for the item's picture, or -1 when there is none. id may be NULL or empty. */
int  pics_find(const char *id, const char *label);
const u8 *pics_bytes(int icon, size_t *size);
/* The file name (without .png) the item's picture would have. */
void pics_key(const char *in, char *out, size_t outsz);
/* True if b is a PNG or JPEG whose width and height are 1..max (checked before decoding). */
bool pics_dims_ok(const u8 *b, size_t n, int max);
