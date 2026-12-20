#pragma once
// Save slots: up to SLOT_MAX named copies of one game's save for one user, kept until deleted.
// They live in <backup folder>/<game>/<user>/slots/slotNN, with slotNN.txt beside each (its name
// and when it was saved). Backups never touch them, and loading one backs up the save first.
#include "saves.h"
#include <stddef.h>

#define SLOT_MAX  10
#define SLOT_NAME 48

typedef struct {
    bool used;
    char name[SLOT_NAME];
    char when[24];   /* "2026-12-17 02:30", or "" if unknown */
} Slot;

/* Folder holding the slots of this save. */
bool slots_dir(const SaveEntry *e, char *out, size_t outsz);
/* Path of slot n (1..SLOT_MAX). */
bool slot_path(const SaveEntry *e, int n, char *out, size_t outsz);
/* Fills out[0..SLOT_MAX-1] (slot 1 is out[0]). Also finishes a swap that was cut off. Returns used slots. */
int  slots_list(const SaveEntry *e, Slot *out);
/* Cleans a name the user typed: no control characters, at most SLOT_NAME-1 bytes, whole UTF-8 letters,
 * no spaces at either end. An empty result becomes "Slot n". */
void slot_clean_name(const char *in, int n, char *out, size_t outsz);
/* Copies the save at src_root into slot n (replacing what was there only once the copy is complete). */
int  slot_save(const SaveEntry *e, const char *src_root, int n, const char *name);
/* Puts slot n in place of the mounted save (see backup_restore: the save is backed up first). */
int  slot_load(const SaveEntry *e, int n, const char *dev, const char *dev_root, char *safety_out, size_t safety_outsz);
int  slot_rename(const SaveEntry *e, int n, const char *name);
int  slot_delete(const SaveEntry *e, int n);
