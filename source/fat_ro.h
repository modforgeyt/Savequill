#pragma once
/* A small read-only FAT16/FAT32 reader over a block read callback, for the console's system
 * partition (which the system won't let apps open as a file system while it's using the file). */
#include "common.h"

typedef bool (*FatReadFn)(void *ctx, u64 offset, void *buf, size_t n);   /* offsets are sector aligned */

typedef struct {
    FatReadFn read;
    void *rctx;
    u32 sector;          /* bytes per sector */
    u32 cluster;         /* bytes per cluster */
    u64 fat_off;         /* first FAT, in bytes */
    u64 data_off;        /* cluster 2, in bytes */
    u64 root_off;        /* FAT16 root directory, in bytes */
    u32 root_size;       /* FAT16 root directory size, in bytes */
    u32 root_cluster;    /* FAT32 root directory cluster */
    u32 clusters;        /* data clusters */
    bool fat32;
    u8 *fatbuf;          /* one FAT sector, cached */
    u64 fatbuf_off;
    bool fatbuf_ok;
} FatVol;

typedef struct {
    u32 *chain;          /* the file's clusters, in order */
    u32 nchain;
    u64 size;
} FatFile;

/* Mounts the volume. false with why. */
bool fat_mount(FatVol *v, FatReadFn read, void *rctx, char *err, size_t errsz);
void fat_unmount(FatVol *v);
/* Opens a file by its path ("/save/80000000000000e1"), names compared without case. */
bool fat_open(FatVol *v, const char *path, FatFile *f, char *err, size_t errsz);
/* Reads n bytes at off; false if past the end or a read fails. */
bool fat_read(FatVol *v, const FatFile *f, u64 off, void *buf, size_t n);
void fat_close(FatFile *f);
