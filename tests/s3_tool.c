// Command-line checks for the Splatoon 3 code (PC test build only).
//   s3_tool table MAIN                    prints the key table found in main, one hex value a line
//   s3_tool decode TABLE SAVE OUT         writes the plaintext
//   s3_tool encode TABLE PLAIN SEED OUT   writes a save.dat
//   s3_tool get TABLE SAVE a/b/c          prints an integer
//   s3_tool set TABLE IN OUT SEED a/b/c VALUE
// TABLE is a text file of 32 hex numbers.
#include "../source/splat3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(l > 0 ? (size_t)l : 1);
    *n = b && l > 0 ? fread(b, 1, (size_t)l, f) : 0;
    fclose(f);
    return b;
}

static int spit(const char *p, const u8 *b, size_t n)
{
    FILE *f = fopen(p, "wb");
    if (!f || fwrite(b, 1, n, f) != n) { if (f) fclose(f); return 1; }
    return fclose(f) != 0;
}

static bool load_table(const char *p, u32 t[S3_TABLE_N])
{
    FILE *f = fopen(p, "r");
    if (!f) return false;
    int k = 0;
    unsigned v;
    while (k < S3_TABLE_N && fscanf(f, "%x", &v) == 1) t[k++] = v;
    fclose(f);
    return k == S3_TABLE_N;
}

static int split(char *s, const char *out[4])
{
    int n = 0;
    for (char *t = strtok(s, "/"); t && n < 4; t = strtok(NULL, "/")) out[n++] = t;
    return n;
}

int main(int argc, char **argv)
{
    u32 t[S3_TABLE_N];
    size_t n;
    if (argc == 3 && !strcmp(argv[1], "table")) {
        u8 *b = slurp(argv[2], &n);
        char err[300];
        bool ok = b && splat3_table_from_main(b, n, t, err, sizeof(err));
        if (!ok) { fprintf(stderr, "%s\n", b ? err : "read"); free(b); return 1; }
        for (int k = 0; k < S3_TABLE_N; k++) printf("%08x\n", t[k]);
        free(b);
        return 0;
    }
    if (argc < 4 || !load_table(argv[2], t)) { fprintf(stderr, "usage\n"); return 2; }
    u8 *b = slurp(argv[3], &n), *out = NULL;
    size_t on = 0;
    if (!b) return 2;
    int e, rc = 2;
    if (!strcmp(argv[1], "decode") && argc == 5) {
        e = splat3_decode(t, b, n, &out, &on);
        if (e) { fprintf(stderr, "%s\n", splat3_err(e)); rc = 1; }
        else rc = spit(argv[4], out, on);
    } else if (!strcmp(argv[1], "encode") && argc == 6) {
        e = splat3_encode_checked(t, (u32)strtoul(argv[4], NULL, 0), b, n, &out, &on);
        if (e) { fprintf(stderr, "%s\n", splat3_err(e)); rc = 1; }
        else rc = spit(argv[5], out, on);
    } else if (!strcmp(argv[1], "get") && argc == 5) {
        const char *p[4];
        int np = split(argv[4], p);
        e = splat3_decode(t, b, n, &out, &on);
        s64 v;
        if (e) { fprintf(stderr, "%s\n", splat3_err(e)); rc = 1; }
        else if (!splat3_get(out, on, p, np, &v)) { fprintf(stderr, "not found\n"); rc = 1; }
        else { printf("%lld\n", (long long)v); rc = 0; }
    } else if (!strcmp(argv[1], "set") && argc == 8) {
        const char *p[4];
        int np = split(argv[6], p);
        e = splat3_decode(t, b, n, &out, &on);
        if (e) { fprintf(stderr, "%s\n", splat3_err(e)); rc = 1; }
        else {
            S3Work w = { out, on, NULL, 0 };
            u8 *f = NULL;
            size_t fn;
            if (!splat3_set(&w, p, np, strtoll(argv[7], NULL, 0))) { fprintf(stderr, "set failed\n"); rc = 1; }
            else if ((e = splat3_encode_checked(t, (u32)strtoul(argv[5], NULL, 0), w.plain, w.pn, &f, &fn)) != 0) {
                fprintf(stderr, "%s\n", splat3_err(e)); rc = 1;
            } else rc = spit(argv[4], f, fn);
            out = w.plain;
            free(f);
        }
    } else fprintf(stderr, "usage\n");
    free(out);
    free(b);
    return rc;
}
