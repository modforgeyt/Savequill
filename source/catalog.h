#pragma once
/* The Apps button: a list of the author's own homebrew apps, read from a file in the author's
 * GitHub repository, and the checks each download has to pass before it is installed.
 * The account is fixed when the app is built (CATALOG_OWNER); the list can't point anywhere else:
 * every download address must be a release file on github.com under that same account. */
#include "common.h"

#ifndef CATALOG_OWNER
#define CATALOG_OWNER "GITHUB_USER"   /* replaced with the real account before release */
#endif
#ifndef CATALOG_REPO
#define CATALOG_REPO  "Savequill"    /* the repo name as GitHub spells it: download links keep its case */
#endif
#define CATALOG_URL   "https://raw.githubusercontent.com/" CATALOG_OWNER "/" CATALOG_REPO "/main/apps.json"
#define CATALOG_DL_PREFIX "https://github.com/" CATALOG_OWNER "/"
/* The updater: the newest release of this app on GitHub (drafts and pre-releases are never "latest"). */
#define RELEASE_URL "https://api.github.com/repos/" CATALOG_OWNER "/" CATALOG_REPO "/releases/latest"
#define RELEASE_DL_PREFIX CATALOG_DL_PREFIX CATALOG_REPO "/releases/download/"
#define RELEASE_ASSET "savequill.nro"
#define RELEASE_APP_ID "savequill"     /* sdmc:/switch/savequill/savequill.nro */
#define RELEASE_MAX_BYTES (256 * 1024)

#define CATALOG_MAX_BYTES (64 * 1024)
#define CATALOG_MAX_APPS  64
#define CATALOG_MAX_NRO   (48u * 1024 * 1024)

typedef struct {
    char id[33];          /* folder and file name: sdmc:/switch/<id>/<id>.nro */
    char name[64];
    char version[24];
    char description[300];
    char url[300];
    u8 sha256[32];
    u32 size;
} CatApp;

typedef struct {
    CatApp apps[CATALOG_MAX_APPS];
    int count;
    int skipped;          /* entries that failed a check and were left out */
} Catalog;

/* True once the app was built with the real GitHub account. */
bool catalog_ready(void);
/* Reads the list. Bad entries are skipped (counted), never trusted part way.
 * Returns false (with why) only when the file as a whole can't be read. */
bool catalog_parse(const u8 *b, size_t n, Catalog *out, char *why, size_t whysz);
/* Checks one entry's fields; used by catalog_parse and the unit tests. */
bool catalog_app_ok(const CatApp *a);
/* Reads GitHub's answer for the newest release into one app entry (id "savequill"). The release must
 * have a savequill.nro file from this repository with a SHA-256 (GitHub's "digest"), or it is refused. */
bool catalog_parse_release(const u8 *b, size_t n, CatApp *out, char *why, size_t whysz);
/* -1, 0 or 1 like strcmp, for versions like "1.2.3" or "v0.20.0" (missing parts count as 0). */
int  catalog_vcmp(const char *a, const char *b);
/* The version stored in an .nro file's NACP, or false if it has none (or isn't an .nro). */
bool catalog_nro_version(const char *path, char *out, size_t outsz);
/* Checks a downloaded file: size, SHA-256 and that it is an .nro. Returns NULL or the reason. */
const char *catalog_check_file(const char *path, const CatApp *a);
/* Where an app goes: sdmc:/switch/<id> (dir) and sdmc:/switch/<id>/<id>.nro (file). */
bool catalog_paths(const char *switch_dir, const CatApp *a, char *dir, size_t dsz, char *file, size_t fsz);
