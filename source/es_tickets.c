/* Reads the ticket files out of the ES ticket system save on the console's system partition: the
 * partition through fat_ro, the save through nxdumptool's save reader (nxdt_save.c). Only reads. */
#define _GNU_SOURCE
#include "es_tickets.h"
#include "fat_ro.h"
#include "nxdt_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define ES_FILE_MAX (64u << 20)   /* ticket files bigger than this are treated as damaged */

typedef struct { FatVol *v; FatFile f; u64 pos; } Cookie;

static ssize_t ck_read(void *c, char *buf, size_t n)
{
    Cookie *k = c;
    if (k->pos >= k->f.size) return 0;
    if (n > k->f.size - k->pos) n = (size_t)(k->f.size - k->pos);
    if (!fat_read(k->v, &k->f, k->pos, buf, n)) return -1;
    k->pos += n;
    return (ssize_t)n;
}

#ifdef __SWITCH__
typedef off_t ck_off;   /* newlib */
#else
typedef off64_t ck_off;
#endif

static int ck_seek(void *c, ck_off *off, int whence)
{
    Cookie *k = c;
    long long base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long long)k->pos : whence == SEEK_END ? (long long)k->f.size : -1;
    if (base < 0) return -1;
    long long np = base + (long long)*off;
    if (np < 0) return -1;
    k->pos = (u64)np;
    *off = (ck_off)np;
    return 0;
}

static int ck_close(void *c)
{
    Cookie *k = c;
    fat_close(&k->f);
    free(k);
    return 0;
}

/* One file from inside the save, whole. */
static bool save_file(save_ctx_t *sv, const char *path, u8 **out, size_t *n, char *err, size_t errsz)
{
    allocation_table_storage_ctx_t st;
    u64 size = 0;
    *out = NULL;
    *n = 0;
    if (!save_get_fat_storage_from_file_entry_by_path(sv, path, &st, &size)) {
        snprintf(err, errsz, "%s isn't in the system's ticket save.", path + 1);
        return false;
    }
    if (size > ES_FILE_MAX) { snprintf(err, errsz, "%s in the ticket save is too big.", path + 1); return false; }
    u8 *b = malloc(size ? (size_t)size : 1);
    if (!b) { snprintf(err, errsz, "Not enough memory to read %s.", path + 1); return false; }
    u64 got = 0;
    while (got < size) {
        size_t chunk = size - got > 0x100000 ? 0x100000 : (size_t)(size - got);
        if (save_allocation_table_storage_read(&st, b + got, got, chunk) != chunk) {
            free(b);
            snprintf(err, errsz, "%s in the ticket save couldn't be read.", path + 1);
            return false;
        }
        got += chunk;
    }
    *out = b;
    *n = (size_t)size;
    return true;
}

bool es_tickets_load(FatReadFn rd, void *rctx, bool personalized, EsTicketFiles *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof(*out));
    FatVol v;
    if (!fat_mount(&v, rd, rctx, err, errsz)) return false;
    const char *path = personalized ? "/save/80000000000000e2" : "/save/80000000000000e1";
    Cookie *k = calloc(1, sizeof(*k));
    if (!k) { fat_unmount(&v); snprintf(err, errsz, "Not enough memory."); return false; }
    k->v = &v;
    if (!fat_open(&v, path, &k->f, err, errsz)) { free(k); fat_unmount(&v); return false; }
    cookie_io_functions_t io = { ck_read, NULL, ck_seek, ck_close };
    FILE *fp = fopencookie(k, "rb", io);
    if (!fp) { ck_close(k); fat_unmount(&v); snprintf(err, errsz, "The ticket save couldn't be opened."); return false; }
    save_ctx_t *sv = save_open_savefile_fp(fp, 0);   /* closes fp (and so k) on failure */
    if (!sv) { fat_unmount(&v); snprintf(err, errsz, "The system's ticket save couldn't be read."); return false; }
    bool ok = save_file(sv, "/ticket_list.bin", &out->list, &out->list_n, err, errsz) &&
              save_file(sv, "/ticket.bin", &out->tik, &out->tik_n, err, errsz);
    save_close_savefile(&sv);
    fat_unmount(&v);
    if (!ok) es_tickets_free(out);
    return ok;
}

void es_tickets_free(EsTicketFiles *f)
{
    free(f->list);
    free(f->tik);
    memset(f, 0, sizeof(*f));
}
