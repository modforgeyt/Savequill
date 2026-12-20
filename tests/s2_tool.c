// Host tool for cross-checking the Splatoon 2 codec: s2_tool encode|decode IN OUT [RND_HEX]
#include "../source/splat2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = sz > 0 ? malloc((size_t)sz) : NULL;
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    *n = b ? (size_t)sz : 0;
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    size_t n;
    u8 *in = slurp(argv[2], &n), *out = NULL;
    size_t on = 0;
    if (!in) return 2;
    int err;
    if (!strcmp(argv[1], "encode")) {
        u8 rnd[32];
        if (argc < 5 || strlen(argv[4]) != 64) return 2;
        for (int i = 0; i < 32; i++) {
            unsigned v;
            if (sscanf(argv[4] + 2 * i, "%2x", &v) != 1) return 2;
            rnd[i] = (u8)v;
        }
        err = splat2_encode_checked(in, n, rnd, &out, &on);
    } else {
        err = splat2_decode(in, n, &out, &on);
    }
    if (err) { fprintf(stderr, "%s\n", splat2_err(err)); free(in); return 3; }
    FILE *f = fopen(argv[3], "wb");
    if (!f || fwrite(out, 1, on, f) != on) return 2;
    fclose(f);
    free(in);
    free(out);
    return 0;
}
