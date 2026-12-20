#pragma once
/* Save health check, the part that needs no game knowledge: every file in a mounted save is read
 * to its end, so a save that the console can no longer read shows up. */
#include "common.h"

typedef struct {
    int files, bad;       /* files read, and files that couldn't be read to their end */
    u64 bytes;            /* bytes read */
    char first_bad[160];  /* the first file that failed, relative to the root */
    char why[160];
} HealthRead;

/* Walks root (at most 8 folders deep, at most 4096 files). Returns false if root itself can't be opened. */
bool health_read_all(const char *root, HealthRead *out);
/* Adds up the bytes of every file under root (for the free space check before a backup). -1 on error. */
long long health_tree_size(const char *root);
