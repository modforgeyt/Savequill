#pragma once
/* Reads .zip files (stored and deflate) for the save downloader.
 * Checks the archive's structure, every entry's size and CRC-32, and refuses encrypted entries,
 * symlinks, zip64 and anything that doesn't add up. Names are checked separately by the caller. */
#include "common.h"
#include <stdio.h>

#define ZIP_MAX_ENTRIES 8192
#define ZIP_NAME_MAX    512

typedef struct {
    char name[ZIP_NAME_MAX];
    u64 csize, usize, local_off;
    u32 crc;
    u16 method, flags;
    bool is_dir, is_link;
} ZipEntry;

typedef struct {
    FILE *f;
    u64 fsize, cd_off;
    ZipEntry *e;
    int count;
} Zip;

enum { ZIP_OK, ZIP_IO, ZIP_NOT_ZIP, ZIP_BAD, ZIP_UNSUPPORTED, ZIP_TOO_MANY, ZIP_NOMEM, ZIP_CRC, ZIP_SIZE };

int  zip_open(Zip *z, const char *path);
void zip_close(Zip *z);
const char *zip_err(int e);
/* Writes entry i to dst_path (overwriting), checking its size and CRC-32.
 * The output never grows past the entry's listed size. On failure the file is removed. */
int  zip_extract(Zip *z, int i, const char *dst_path);
/* Reads entry i through and checks its size and CRC-32 without writing it anywhere. */
int  zip_check(Zip *z, int i);
