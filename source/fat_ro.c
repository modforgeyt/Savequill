/* A small read-only FAT16/FAT32 reader (see fat_ro.h). It only reads: nothing is ever written. */
#include "fat_ro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FAT_MAX_DIR (4u << 20)   /* a directory bigger than this is treated as damaged */

static u16 rd16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static bool pow2(u32 x) { return x && !(x & (x - 1)); }

bool fat_mount(FatVol *v, FatReadFn read, void *rctx, char *err, size_t errsz)
{
    memset(v, 0, sizeof(*v));
    v->read = read;
    v->rctx = rctx;
    u8 *b = malloc(4096);
    if (!b) { snprintf(err, errsz, "Not enough memory."); return false; }
    if (!read(rctx, 0, b, 512)) { free(b); snprintf(err, errsz, "The partition couldn't be read."); return false; }
    u32 bps = rd16(b + 11), spc = b[13], rsvd = rd16(b + 14), nfats = b[16], rootents = rd16(b + 17);
    u32 tot = rd16(b + 19) ? rd16(b + 19) : rd32(b + 32);
    u32 fatsz = rd16(b + 22) ? rd16(b + 22) : rd32(b + 36);
    u32 rootclus = rd32(b + 44);
    bool sig = b[510] == 0x55 && b[511] == 0xAA;
    free(b);
    if (!sig || bps < 512 || bps > 4096 || !pow2(bps) || !pow2(spc) || spc > 128 || !rsvd || !nfats || nfats > 2 || !fatsz || !tot) {
        snprintf(err, errsz, "The partition isn't FAT formatted.");
        return false;
    }
    u64 rootsec = ((u64)rootents * 32 + bps - 1) / bps;
    u64 meta = (u64)rsvd + (u64)nfats * fatsz + rootsec;
    if (meta >= tot) { snprintf(err, errsz, "The partition's FAT header is damaged."); return false; }
    v->sector = bps;
    v->cluster = bps * spc;
    v->clusters = (u32)((tot - meta) / spc);
    v->fat32 = v->clusters >= 65525;
    if (v->clusters < 4085) { snprintf(err, errsz, "The partition uses FAT12, which isn't supported."); return false; }
    v->fat_off = (u64)rsvd * bps;
    v->root_off = v->fat_off + (u64)nfats * fatsz * bps;
    v->root_size = (u32)(rootsec * bps);
    v->data_off = v->root_off + v->root_size;
    v->root_cluster = rootclus;
    if (v->fat32 && (rootclus < 2 || rootclus >= v->clusters + 2)) {
        snprintf(err, errsz, "The partition's root folder is damaged.");
        return false;
    }
    if (!v->fat32 && !rootents) { snprintf(err, errsz, "The partition's FAT header is damaged."); return false; }
    v->fatbuf = malloc(bps);
    if (!v->fatbuf) { snprintf(err, errsz, "Not enough memory."); return false; }
    return true;
}

void fat_unmount(FatVol *v)
{
    free(v->fatbuf);
    v->fatbuf = NULL;
}

/* The FAT entry for cluster c, or 0xFFFFFFFF if it can't be read. */
static u32 fat_next(FatVol *v, u32 c)
{
    u64 at = v->fat_off + (u64)c * (v->fat32 ? 4 : 2);
    u64 sec = at - at % v->sector;
    if (!v->fatbuf_ok || v->fatbuf_off != sec) {
        v->fatbuf_ok = v->read(v->rctx, sec, v->fatbuf, v->sector);
        v->fatbuf_off = sec;
        if (!v->fatbuf_ok) return 0xFFFFFFFFu;
    }
    const u8 *p = v->fatbuf + (at - sec);
    return v->fat32 ? rd32(p) & 0x0FFFFFFFu : rd16(p);
}

/* The clusters from first on. false if the chain is broken or loops. */
static bool fat_chain(FatVol *v, u32 first, u32 **out, u32 *n)
{
    *out = NULL;
    *n = 0;
    if (first == 0) return true;   /* an empty file */
    u32 eoc = v->fat32 ? 0x0FFFFFF8u : 0xFFF8u, cap = 64, cnt = 0, c = first;
    u32 *ch = malloc(cap * sizeof(u32));
    if (!ch) return false;
    while (true) {
        if (c < 2 || c >= v->clusters + 2 || cnt > v->clusters) { free(ch); return false; }
        if (cnt == cap) {
            u32 *t = realloc(ch, (size_t)cap * 2 * sizeof(u32));
            if (!t) { free(ch); return false; }
            ch = t;
            cap *= 2;
        }
        ch[cnt++] = c;
        u32 nx = fat_next(v, c);
        if (nx == 0xFFFFFFFFu) { free(ch); return false; }
        if (nx >= eoc) break;
        c = nx;
    }
    *out = ch;
    *n = cnt;
    return true;
}

static bool read_clusters(FatVol *v, const u32 *chain, u32 n, u64 off, void *buf, size_t len)
{
    u8 *tmp = NULL;
    u8 *dst = buf;
    while (len > 0) {
        u64 ci = off / v->cluster;
        u32 in = (u32)(off % v->cluster);
        if (ci >= n) { free(tmp); return false; }
        u64 at = v->data_off + (u64)(chain[ci] - 2) * v->cluster;
        size_t take = v->cluster - in;
        if (take > len) take = len;
        if (in == 0 && take == v->cluster) {
            if (!v->read(v->rctx, at, dst, v->cluster)) { free(tmp); return false; }
        } else {
            if (!tmp && !(tmp = malloc(v->cluster))) return false;
            if (!v->read(v->rctx, at, tmp, v->cluster)) { free(tmp); return false; }
            memcpy(dst, tmp + in, take);
        }
        dst += take;
        off += take;
        len -= take;
    }
    free(tmp);
    return true;
}

/* A whole directory: the FAT16 root area, or a cluster chain. */
static u8 *read_dir(FatVol *v, u32 cluster, size_t *n)
{
    *n = 0;
    if (cluster == 0 && !v->fat32) {
        u8 *d = malloc(v->root_size);
        if (!d || !v->read(v->rctx, v->root_off, d, v->root_size)) { free(d); return NULL; }
        *n = v->root_size;
        return d;
    }
    if (cluster == 0) cluster = v->root_cluster;
    u32 *ch, nc;
    if (!fat_chain(v, cluster, &ch, &nc) || !nc) { free(ch); return NULL; }
    if ((u64)nc * v->cluster > FAT_MAX_DIR) { free(ch); return NULL; }
    size_t sz = (size_t)nc * v->cluster;
    u8 *d = malloc(sz);
    if (!d || !read_clusters(v, ch, nc, 0, d, sz)) { free(d); free(ch); return NULL; }
    free(ch);
    *n = sz;
    return d;
}

static u8 sfn_sum(const u8 *e)
{
    u8 s = 0;
    for (int i = 0; i < 11; i++) s = (u8)(((s & 1) << 7) + (s >> 1) + e[i]);
    return s;
}

static char low(char c) { return (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); }

/* Finds name in a directory. The 8.3 name and the long name both count. */
static bool dir_find(const u8 *d, size_t n, const char *name, size_t nlen, u32 *cluster, u32 *size, bool *isdir, bool fat32)
{
    char lfn[256];
    int lfn_sum = -1;
    bool lfn_ok = false;
    for (size_t i = 0; i + 32 <= n; i += 32) {
        const u8 *e = d + i;
        if (e[0] == 0x00) break;
        if (e[0] == 0xE5) { lfn_ok = false; continue; }
        if (e[11] == 0x0F) {   /* a long name part, last part first */
            int seq = e[0] & 0x1F;
            if (seq < 1 || seq > 20) { lfn_ok = false; continue; }
            if (e[0] & 0x40) { memset(lfn, 0, sizeof(lfn)); lfn_sum = e[13]; lfn_ok = true; }
            if (!lfn_ok || e[13] != lfn_sum) { lfn_ok = false; continue; }
            static const u8 at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
            for (int k = 0; k < 13; k++) {
                u16 ch = rd16(e + at[k]);
                int pos = (seq - 1) * 13 + k;
                if (pos >= 255) break;
                lfn[pos] = ch == 0 || ch == 0xFFFF ? '\0' : ch < 0x80 ? (char)ch : '\x01';   /* other letters never match */
            }
            continue;
        }
        if (e[11] & 0x08) { lfn_ok = false; continue; }   /* volume label */
        char sfn[13];
        size_t k = 0;
        for (int j = 0; j < 8 && e[j] != ' '; j++) sfn[k++] = (char)(j == 0 && e[j] == 0x05 ? 0xE5 : e[j]);
        if (e[8] != ' ') {
            sfn[k++] = '.';
            for (int j = 8; j < 11 && e[j] != ' '; j++) sfn[k++] = (char)e[j];
        }
        sfn[k] = '\0';
        const char *cand[2] = { lfn_ok && lfn_sum == sfn_sum(e) ? lfn : NULL, sfn };
        lfn_ok = false;
        for (int c = 0; c < 2; c++) {
            if (!cand[c] || strlen(cand[c]) != nlen) continue;
            bool same = true;
            for (size_t j = 0; j < nlen && same; j++) same = low(cand[c][j]) == low(name[j]);
            if (same) {
                *cluster = (u32)rd16(e + 26) | (fat32 ? (u32)rd16(e + 20) << 16 : 0);
                *size = rd32(e + 28);
                *isdir = (e[11] & 0x10) != 0;
                return true;
            }
        }
    }
    return false;
}

bool fat_open(FatVol *v, const char *path, FatFile *f, char *err, size_t errsz)
{
    memset(f, 0, sizeof(*f));
    u32 cluster = 0, size = 0;   /* 0: the root folder */
    bool isdir = true;
    const char *p = path;
    while (*p == '/') p++;
    while (*p) {
        const char *end = strchr(p, '/');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (!isdir || len == 0 || len > 255) { snprintf(err, errsz, "%s isn't on the partition.", path); return false; }
        size_t dn;
        u8 *d = read_dir(v, cluster, &dn);
        if (!d) { snprintf(err, errsz, "A folder on the partition couldn't be read."); return false; }
        bool ok = dir_find(d, dn, p, len, &cluster, &size, &isdir, v->fat32);
        free(d);
        if (!ok) { snprintf(err, errsz, "%s isn't on the partition.", path); return false; }
        p += len;
        while (*p == '/') p++;
    }
    if (isdir) { snprintf(err, errsz, "%s is a folder.", path); return false; }
    if (!fat_chain(v, cluster, &f->chain, &f->nchain) || (u64)f->nchain * v->cluster < size) {
        free(f->chain);
        f->chain = NULL;
        snprintf(err, errsz, "%s is damaged on the partition.", path);
        return false;
    }
    f->size = size;
    return true;
}

bool fat_read(FatVol *v, const FatFile *f, u64 off, void *buf, size_t n)
{
    if (off > f->size || n > f->size - off) return false;
    if (!n) return true;
    return read_clusters(v, f->chain, f->nchain, off, buf, n);
}

void fat_close(FatFile *f)
{
    free(f->chain);
    memset(f, 0, sizeof(*f));
}
