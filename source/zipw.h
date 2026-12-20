#pragma once
/* Writes a folder (a mounted save) into a new .zip file, then reads the whole file back with the
 * zip reader and checks every entry's name, size and CRC-32 before the file gets its final name.
 * Deflate, no zip64: each file and the whole archive must stay under 4 GB. Links are left out. */
#include "common.h"

typedef bool (*ZipwProgress)(void *ud, u64 done, u64 total);   /* return false to cancel */

typedef struct {
    int files, dirs;
    u64 bytes_in;      /* bytes of the files that went in */
    u64 zip_size;      /* size of the finished .zip */
    bool cancelled;
    char error[300];
} ZipwResult;

/* Test hook: fail after this many bytes written to the .zip (-1: never). */
extern long long zipw_test_fail_after;

/* Zips everything under src_root into zip_path, which must not exist yet. The file is written as
 * zip_path + ".part" and renamed only once it has been checked. Returns 0, or -1 with r->error set
 * (nothing is left behind). */
int zipw_dir(const char *src_root, const char *zip_path, ZipwProgress cb, void *ud, ZipwResult *r);

/* Makes a file name from free text: letters, digits, space, '-', '_', '.' and '(' ')' are kept,
 * anything else becomes '_', runs of '_' are joined, and it never starts with '.' or is empty. */
void zipw_safe_name(const char *in, char *out, size_t outsz);
