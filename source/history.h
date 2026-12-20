#pragma once
/* Edit history: one line per change to a save (an edit, a restore, a download put in, a slot
 * loaded), newest last, in history.txt in that game and user's backup folder. Each line names the
 * backup made just before the change, so the change can be undone by restoring it. */
#include "saves.h"

#define HIST_FILE   "history.txt"
#define HIST_KEEP   100
#define HIST_WHAT   160

typedef struct {
    long long when;        /* Unix time */
    char backup[64];       /* the backup folder from before the change, or "" if none was made */
    char what[HIST_WHAT];
} HistEntry;

/* Adds a line. backup_path is the full path of the backup from before (or NULL). 0 or -1. */
int history_add(const SaveEntry *e, const char *what, const char *backup_path);
/* Newest first, at most max. Returns the count (0 when there is no history), or -1. */
int history_list(const SaveEntry *e, HistEntry *out, int max);
/* Plain text with no tabs or line breaks, at most outsz - 1 bytes and never cut inside a letter. */
void history_clean(const char *in, char *out, size_t outsz);
