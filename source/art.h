#pragma once
/* Item pictures read from the installed game's own files (its RomFS), never shipped with the app.
 * Works only where the game keeps its icons in formats texdec.c reads (BNTX in Yaz0, zstd or SARC). */
#include "common.h"

#define ART_ID_BASE 0x20000
#define ART_PX      128       /* pictures are kept at most this many pixels wide or high */

/* Indexes the icon files of the game. True when the game's files could be read at all. */
bool art_open(u64 app_id);
void art_close(void);
int  art_count(void);                          /* icons found */
/* Picture id for a field id such as "a:Item_Fruit_A" (the part after the last ':'), or -1. */
int  art_find(const char *field_id);
/* The decoded picture (RGBA, w*h*4 bytes), or NULL when it can't be decoded or this frame's
 * decode budget is used up (ask again next frame). The pointer is good until the next call. */
const u8 *art_rgba(int id, int *w, int *h);
void art_new_frame(void);                      /* resets the per-frame decode budget */
