#pragma once
#include "saves.h"
#include <stddef.h>

/* Folder holding all backups for this game + user (under the backup folder setting). */
bool backup_dir_for(const SaveEntry *e, char *out, size_t outsz);

/* Copies the mounted save at src_root to a new timestamped folder (path written to out),
 * with a short note saying why it was made (may be NULL). Then removes the oldest backups
 * beyond the "backups to keep" setting, but never the oldest one of all. Returns 0 or -1. */
int backup_make(const SaveEntry *e, const char *src_root, char *out, size_t outsz, const char *note);
/* Reads the note of a backup. Returns false if it has none. */
bool backup_note(const SaveEntry *e, const char *name, char *out, size_t outsz);

/* Lists backup folder names, newest first. Returns count or -1. Free with backup_free_list(). */
int  backup_list(const SaveEntry *e, char ***names);
void backup_free_list(char **names, int count);

/* Deletes one backup folder by name. */
int backup_delete(const SaveEntry *e, const char *name);

/* Replaces the mounted save's contents with a backup folder, committing as it goes.
 * Always makes a safety backup of the current save first (path written to safety_out).
 * Returns 0, -1 (safety_out empty: nothing changed; else the save may be incomplete), or
 * BACKUP_ROLLED_BACK: copying failed part way and the save from before was put back. */
#define BACKUP_ROLLED_BACK (-2)
int backup_restore(const SaveEntry *e, const char *backup_path, const char *dev, const char *dev_root,
                   char *safety_out, size_t safety_outsz, const char *note);
