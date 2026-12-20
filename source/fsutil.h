#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

#define PATH_LEN 1024

/* Last error, for showing to the user. */
const char *fs_error(void);
void fs_set_error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Joins a and b with one '/'. Returns false if it doesn't fit. */
bool path_join(char *out, size_t outsz, const char *a, const char *b);
bool fs_is_dir(const char *path);
int  fs_mkdirs(const char *path);

/* Copies a directory tree into dst (created if needed).
 * If commit_dev is not NULL, dst is on that save device and is committed every
 * commit_chunk bytes and after every file, so writes never outgrow the journal. */
int fs_copy_tree(const char *src, const char *dst, const char *commit_dev, size_t commit_chunk);

/* Deletes everything inside dir, but not dir itself. */
int fs_delete_contents(const char *dir);

/* Overwrites len bytes of an existing file at offset, committing after every
 * commit_chunk bytes. The file size never changes. */
int fs_write_range(const char *path, const void *buf, off_t offset, size_t len,
                   const char *commit_dev, size_t commit_chunk);

/* Grows or shrinks an existing file to size bytes, then commits commit_dev (if not NULL). */
int fs_set_size(const char *path, size_t size, const char *commit_dev);

/* Commits a save device, with a readable error on failure. */
int fs_commit(const char *dev);
