#pragma once
// Send to PC: the two folders a PC sees, and the safe file handling both ways of connecting share.
// "From Switch" (XF_OUT) holds zips of saves made for the PC; "To Switch" (XF_IN) receives zips from it.
// The PC can only list, read, add and delete files directly in these two folders, never anything else.
#include "common.h"
#include <stdio.h>
#include <time.h>

enum { XF_OUT, XF_IN, XF_COUNT };
#define XF_NAME      128
#define XF_MAX_FILES 256
#define XF_MAX_BYTES (2ull * 1024 * 1024 * 1024)   /* biggest file taken from the PC */

extern const char *const XF_FOLDER_NAMES[XF_COUNT];

/* Copies a name into an XF_NAME buffer, cutting it if needed (names that passed xf_name_ok always fit). */
void xf_copy_name(char *dst, const char *src);  /* "From Switch", "To Switch" */

typedef struct {
    char name[XF_NAME];
    u64 size;
    time_t mtime;
} XfFile;

/* The folder on the SD card (made if needed). */
bool xf_dir(int which, char *out, size_t outsz);
/* Files in a folder, newest first: only .zip files with safe names. Returns the count (max XF_MAX_FILES). */
int  xf_list(int which, XfFile *out, int max);
/* Is this a name the PC may use: 1..XF_NAME-1 bytes, ends in .zip, no slashes, control characters,
 * leading dot or characters Windows or FAT can't store. */
bool xf_name_ok(const char *name);
/* Full path of an existing file in a folder (the name must pass xf_name_ok). */
bool xf_path(int which, const char *name, char *out, size_t outsz);
int  xf_delete(int which, const char *name);
/* Free bytes on the SD card, or 0 if unknown. Total in *total if not NULL. */
u64  xf_free_space(u64 *total);

/* Receiving a file into To Switch: it is written to a hidden .part file and only gets its name
 * once all of it has arrived. An existing name gets " (2)", " (3)"... added. */
typedef struct {
    FILE *f;
    char part[600];
    char name[XF_NAME];
    u64 size, got;
} XfRecv;
/* why gets a short reason on failure. */
bool xf_recv_begin(XfRecv *r, const char *name, u64 size, char *why, size_t whysz);
bool xf_recv_write(XfRecv *r, const void *buf, size_t n);
/* final_name gets the name it was saved under. False (and nothing left behind) unless all of it arrived. */
bool xf_recv_end(XfRecv *r, char *final_name, size_t fnsz);
void xf_recv_abort(XfRecv *r);
/* Removes .part files left from a transfer that was cut off. */
void xf_clean_parts(void);

/* What a connection reports to the screen (from its own thread). text is a file name or a reason. */
enum { XE_WAITING, XE_CONNECTED, XE_SENDING, XE_SENT, XE_RECEIVING, XE_RECEIVED, XE_REFUSED, XE_ERROR, XE_STOPPED };
typedef void (*XfEvent)(void *ud, int ev, const char *text, u64 done, u64 total);
