#pragma once
/* Save downloader: lists and fetches saves from the NX_Saves collection on GitHub
 * (https://github.com/Viren070/NX_Saves), one .zip per save, named with the game's title ID. */
#include "common.h"
#include "unzip.h"

#define NXS_REPO        "Viren070/NX_Saves"
#define NXS_DIR         "nintendo/switch/savegames/"
#define NXS_TREE_URL    "https://api.github.com/repos/" NXS_REPO "/git/trees/main?recursive=1"
#define NXS_RAW_BASE    "https://raw.githubusercontent.com/" NXS_REPO "/main/"
#define NXS_INDEX_MAX   (8u * 1024 * 1024)       /* largest list response accepted */
#define NXS_FILE_MAX    (512ull * 1024 * 1024)   /* largest download accepted */
#define NXS_TOTAL_MAX   (2048ull * 1024 * 1024)  /* largest unpacked save accepted */
#define NXS_FILES_MAX   4096
#define NXS_CACHE_SECS  (24 * 60 * 60)

typedef struct {
    char *path;     /* path in the repo */
    const char *name; /* points into path: the file name */
    u64 size;
    char sha[41];   /* git blob id (SHA-1 of "blob <size>\0" + contents) */
} NxsEntry;

typedef struct {
    NxsEntry *e;
    int count;
    long long fetched;  /* Unix time the list came from GitHub */
} NxsIndex;

void nxs_free(NxsIndex *ix);
/* Parses GitHub's git tree response. Keeps .zip blobs under NXS_DIR. Returns 0 or -1 (err set). */
int  nxs_parse_tree(const char *json, size_t n, NxsIndex *ix, char *err, size_t errsz);
/* Cache file: our own simple text format. */
int  nxs_cache_write(const NxsIndex *ix, const char *path);
int  nxs_cache_read(NxsIndex *ix, const char *path);

/* Does a "[0100XXXXXXXXXXXX]" group in the name match this title? */
bool nxs_name_has_title(const char *name, u64 title);
/* Name for a list row: without ".zip" and without the title ID group. */
void nxs_label(const char *name, char *out, size_t outsz);
/* Download address for an entry, with every unsafe byte percent-encoded. */
bool nxs_raw_url(const NxsEntry *e, char *out, size_t outsz);
/* Checks a downloaded file's size and git blob id. */
bool nxs_check_file(const char *path, const NxsEntry *e, char *err, size_t errsz);

/* Which zip entries go into the save, and where. */
typedef struct {
    int count;            /* entries to write */
    int *idx;             /* zip entry index */
    char **rel;           /* path inside the save ("dir/file"), dirs end without '/' */
    bool *dir;
    u64 total;            /* unpacked bytes */
    int files;
    bool used_user_dir;   /* took the "__user__" (or "__device__") folder of a DBI-style zip */
    int skipped;          /* junk files left out (.DS_Store, EdiZon/DBI notes...) */
} NxsPlan;

int  nxs_plan(const Zip *z, NxsPlan *p, char *err, size_t errsz);
/* device: the save is console-wide, so "__device__" is used instead of "__user__". */
int  nxs_plan_for(const Zip *z, NxsPlan *p, bool device, char *err, size_t errsz);

/* A top-level part of a plan: one folder (slot1, Profile...) or the loose files at the top (name ""). */
#define NXS_PARTS_MAX 32
typedef struct { char name[256]; int files; u64 bytes; } NxsPart;
/* Lists the parts of a plan, at most max. Returns how many there are (may be more than max). */
int  nxs_parts(const Zip *z, const NxsPlan *p, NxsPart *out, int max);
/* Keeps only the entries of one part (name as nxs_parts gave it). 0, or -1 if nothing is left. */
int  nxs_plan_keep(const Zip *z, NxsPlan *p, const char *part);
void nxs_plan_free(NxsPlan *p);
/* Unpacks the plan into dir (which must exist and be empty). */
int  nxs_unpack(Zip *z, const NxsPlan *p, const char *dir, char *err, size_t errsz);
