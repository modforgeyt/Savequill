/* Test helper (the test machine's Python has no zstd module).
 *   zs_tool IN OUT                 zstd-compresses a file
 *   zs_tool --dict DICT IN OUT     compresses with a dictionary (the frame records the dictionary's id)
 *   zs_tool --mkdict OUT           makes a small trained dictionary from made-up samples */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>
#include <zdict.h>

static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = sz >= 0 ? malloc((size_t)sz + 1) : NULL;
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}

static int spit(const char *path, const void *b, size_t n)
{
    FILE *f = fopen(path, "wb");
    int bad = !f || fwrite(b, 1, n, f) != n;
    if (f && fclose(f) != 0) bad = 1;
    return bad;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--mkdict")) {
        enum { N = 400, SZ = 600 };
        static char samples[N * SZ];
        static size_t sizes[N];
        unsigned seed = 12345;
        for (int i = 0; i < N; i++) {
            char *s = samples + i * SZ;
            int k = snprintf(s, SZ, "BNTX NX BRTI Item_Icon_%d texture swizzle block linear ", i % 37);
            for (; k < SZ; k++) { seed = seed * 1103515245u + 12345u; s[k] = "abcdefgh  BRTI_NX"[(seed >> 16) % 17]; }
            sizes[i] = SZ;
        }
        static char dict[4096];
        size_t d = ZDICT_trainFromBuffer(dict, sizeof(dict), samples, sizes, N);
        if (ZDICT_isError(d)) { fprintf(stderr, "%s\n", ZDICT_getErrorName(d)); return 1; }
        return spit(argv[2], dict, d);
    }
    const char *dictp = NULL, *inp, *outp;
    if (argc == 5 && !strcmp(argv[1], "--dict")) { dictp = argv[2]; inp = argv[3]; outp = argv[4]; }
    else if (argc == 3) { inp = argv[1]; outp = argv[2]; }
    else return 2;
    size_t n, dn = 0;
    char *in = slurp(inp, &n), *dict = dictp ? slurp(dictp, &dn) : NULL;
    if (!in || (dictp && !dict)) return 1;
    char *out = malloc(ZSTD_compressBound(n));
    ZSTD_CCtx *cc = ZSTD_createCCtx();
    if (!out || !cc) return 1;
    size_t c = dict ? ZSTD_compress_usingDict(cc, out, ZSTD_compressBound(n), in, n, dict, dn, 19)
                    : ZSTD_compressCCtx(cc, out, ZSTD_compressBound(n), in, n, 19);
    if (ZSTD_isError(c)) return 1;
    int bad = spit(outp, out, c);
    ZSTD_freeCCtx(cc);
    free(in);
    free(dict);
    free(out);
    return bad;
}
