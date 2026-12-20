// BYML test tool. "rt IN OUT": parse and write again. "fuzz IN N SEED": parse N mutated copies.
#include "../source/byml.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *load(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(len > 0 ? (size_t)len : 1);
    *n = b ? fread(b, 1, (size_t)len, f) : 0;
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    size_t n;
    u8 *b = load(argv[2], &n);
    if (!b) return 2;
    char err[128] = "";
    if (!strcmp(argv[1], "rt")) {
        BymlDoc d;
        if (!byml_parse(b, n, &d, err, sizeof(err))) { fprintf(stderr, "parse: %s\n", err); return 1; }
        u8 *o;
        size_t on;
        if (!byml_write(&d, &o, &on, err, sizeof(err))) { fprintf(stderr, "write: %s\n", err); return 1; }
        FILE *f = fopen(argv[3], "wb");
        fwrite(o, 1, on, f);
        fclose(f);
        free(o);
        byml_free(&d);
    } else if (!strcmp(argv[1], "fuzz") && argc >= 5) {
        int iters = atoi(argv[3]);
        srand((unsigned)atoi(argv[4]));
        u8 *m = malloc(n);
        int ok = 0;
        for (int i = 0; i < iters; i++) {
            memcpy(m, b, n);
            int flips = 1 + rand() % 8;
            for (int k = 0; k < flips; k++) {
                size_t at = (size_t)rand() % n;
                switch (rand() % 3) {
                    case 0: m[at] = (u8)rand(); break;
                    case 1: m[at] ^= (u8)(1u << (rand() % 8)); break;
                    default: if (at + 4 <= n) { u32 v = (u32)rand() % (u32)(n + 64); memcpy(m + at, &v, 4); } break;
                }
            }
            size_t len = rand() % 4 ? n : (size_t)rand() % (n + 1); /* sometimes cut short */
            BymlDoc d;
            if (byml_parse(m, len, &d, err, sizeof(err))) {
                ok++;
                u8 *o;
                size_t on;
                if (byml_write(&d, &o, &on, err, sizeof(err))) {
                    BymlDoc d2;
                    if (!byml_parse(o, on, &d2, err, sizeof(err))) { fprintf(stderr, "re-parse failed: %s\n", err); return 1; }
                    byml_free(&d2);
                    free(o);
                }
                byml_free(&d);
            }
        }
        printf("fuzz: %d runs, %d parsed, no crashes\n", iters, ok);
        free(m);
    }
    free(b);
    return 0;
}
