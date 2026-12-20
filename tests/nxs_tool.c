/* Test tool for the save downloader core. Used by check_nxs.py. */
#include "../source/nxsaves.h"
#include "../source/sha1.h"
#include "../source/fsutil.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int plat_commit(const char *dev);
int plat_commit(const char *dev) { (void)dev; return 0; } /* not used: nothing here writes a save */

static char *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)l + 1);
    if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f);
    if (b) b[l] = 0;
    *n = (size_t)l;
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    const char *cmd = argv[1];
    char err[400] = "";
    if (!strcmp(cmd, "parts")) {   /* parts ZIP [KEEP]: the plan's parts, or the plan after keeping one */
        Zip z;
        if (zip_open(&z, argv[2]) != ZIP_OK) { printf("ZIPERR\n"); return 0; }
        NxsPlan p;
        if (nxs_plan(&z, &p, err, sizeof(err)) != 0) { printf("PLANERR %s\n", err); zip_close(&z); return 0; }
        if (argc >= 4) {
            int r = nxs_plan_keep(&z, &p, argv[3]);
            printf("KEEP %d %d %llu\n", r, p.files, (unsigned long long)p.total);
            for (int i = 0; i < p.count; i++) printf("%s %s\n", p.dir[i] ? "D" : "F", p.rel[i]);
        } else {
            NxsPart parts[NXS_PARTS_MAX];
            int n = nxs_parts(&z, &p, parts, NXS_PARTS_MAX);
            printf("PARTS %d\n", n);
            for (int i = 0; i < n && i < NXS_PARTS_MAX; i++) printf("%d %llu [%s]\n", parts[i].files, (unsigned long long)parts[i].bytes, parts[i].name);
        }
        nxs_plan_free(&p);
        zip_close(&z);
        return 0;
    }
    if (!strcmp(cmd, "plan") || !strcmp(cmd, "dplan") || !strcmp(cmd, "unpack")) {   /* dplan: for a console-wide save */
        Zip z;
        int r = zip_open(&z, argv[2]);
        if (r != ZIP_OK) { printf("ZIPERR %d %s\n", r, zip_err(r)); return 0; }
        NxsPlan p;
        if (nxs_plan_for(&z, &p, cmd[0] == 'd', err, sizeof(err)) != 0) { printf("PLANERR %s\n", err); zip_close(&z); return 0; }
        if (strcmp(cmd, "unpack") != 0) {
            printf("OK %d %llu %d %d\n", p.files, (unsigned long long)p.total, p.used_user_dir, p.skipped);
            for (int i = 0; i < p.count; i++) printf("%s %s\n", p.dir[i] ? "D" : "F", p.rel[i]);
        } else {
            if (argc < 4) return 2;
            if (nxs_unpack(&z, &p, argv[3], err, sizeof(err)) != 0) printf("UNPACKERR %s\n", err);
            else printf("OK\n");
        }
        nxs_plan_free(&p);
        zip_close(&z);
        return 0;
    }
    if (!strcmp(cmd, "tree")) {
        size_t n;
        char *j = slurp(argv[2], &n);
        if (!j) return 2;
        NxsIndex ix;
        if (nxs_parse_tree(j, n, &ix, err, sizeof(err)) != 0) { printf("ERR %s\n", err); free(j); return 0; }
        printf("OK %d\n", ix.count);
        for (int i = 0; i < ix.count; i++) printf("%llu %s %s\n", (unsigned long long)ix.e[i].size, ix.e[i].sha, ix.e[i].path);
        if (argc >= 4) {   /* round trip through the cache file */
            ix.fetched = 1234567890;
            NxsIndex back;
            if (nxs_cache_write(&ix, argv[3]) != 0 || nxs_cache_read(&back, argv[3]) != 0) printf("CACHEERR\n");
            else {
                bool same = back.count == ix.count && back.fetched == 1234567890;
                for (int i = 0; same && i < ix.count; i++)
                    same = !strcmp(back.e[i].path, ix.e[i].path) && back.e[i].size == ix.e[i].size && !strcmp(back.e[i].sha, ix.e[i].sha);
                printf("CACHE %s\n", same ? "same" : "DIFFERENT");
                nxs_free(&back);
            }
        }
        nxs_free(&ix);
        free(j);
        return 0;
    }
    if (!strcmp(cmd, "cache")) {
        NxsIndex ix;
        printf("%s\n", nxs_cache_read(&ix, argv[2]) == 0 ? "OK" : "ERR");
        if (ix.count) nxs_free(&ix);
        return 0;
    }
    if (!strcmp(cmd, "check") && argc >= 5) {
        NxsEntry e = { 0 };
        char path[1100];
        snprintf(path, sizeof(path), NXS_DIR "x.zip");
        e.path = path;
        e.size = strtoull(argv[3], NULL, 10);
        snprintf(e.sha, sizeof(e.sha), "%s", argv[4]);
        printf("%s %s\n", nxs_check_file(argv[2], &e, err, sizeof(err)) ? "OK" : "BAD", err);
        return 0;
    }
    if (!strcmp(cmd, "label")) {
        char out[160];
        size_t sz = argc >= 4 ? (size_t)atoi(argv[3]) : sizeof(out);
        if (sz > sizeof(out)) sz = sizeof(out);
        nxs_label(argv[2], out, sz);
        printf("%s\n", out);
        return 0;
    }
    if (!strcmp(cmd, "url")) {
        char p[1100], u[2048];
        snprintf(p, sizeof(p), "%s", argv[2]);
        NxsEntry e = { p, p, 1, "" };
        printf("%s\n", nxs_raw_url(&e, u, sizeof(u)) ? u : "ERR");
        return 0;
    }
    if (!strcmp(cmd, "title") && argc >= 4) {
        printf("%d\n", nxs_name_has_title(argv[2], strtoull(argv[3], NULL, 16)));
        return 0;
    }
    if (!strcmp(cmd, "sha1")) {
        size_t n;
        char *b = slurp(argv[2], &n);
        if (!b) return 2;
        Sha1 s;
        sha1_init(&s);
        for (size_t i = 0; i < n;) { size_t k = n - i < 77 ? n - i : 77; sha1_update(&s, b + i, k); i += k; }
        u8 d[20];
        char h[41];
        sha1_final(&s, d);
        sha1_hex(d, h);
        printf("%s\n", h);
        free(b);
        return 0;
    }
    return 2;
}
