// Test tool for the named editors in games.h.
//   game_tool GAME FILE                       lists every group and field (id, value, min, max)
//   game_tool GAME IN OUT G ID VALUE [...]    sets fields (by id) in group G and writes OUT
// GAME: miitopia, ltd, botw, totk, splat2 (splat2 works on a decrypted file), wonder, lm2, hwde, pmok, ssbu, celeste, undertale,
//       stardew, cuphead, etg, sts,
//       acnh (FILE is personalHeader.dat followed by personal.dat; OUT is personal.dat alone).
#include "../source/games.h"
#include "../source/acnh.h"
#include "../source/hk.h"
#include "../source/pkmn.h"
#include "../source/jsongames.h"
#include "../source/named.h"
#include "../source/lgpe.h"
#include "../source/hades.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const GameMod *pick(const char *n)
{
    if (!strcmp(n, "miitopia")) return &MOD_MIITOPIA;
    if (!strcmp(n, "ltd")) return &MOD_LTD;
    if (!strcmp(n, "botw")) return &MOD_BOTW;
    if (!strcmp(n, "totk")) return &MOD_TOTK;
    if (!strcmp(n, "splat2")) return &MOD_SPLAT2;
    if (!strcmp(n, "wonder")) return &MOD_WONDER;
    if (!strcmp(n, "lm2")) return &MOD_LM2;
    if (!strcmp(n, "hwde")) return &MOD_HWDE;
    if (!strcmp(n, "pmok")) return &MOD_PMOK;
    if (!strcmp(n, "ssbu")) return &MOD_SSBU;
    if (!strcmp(n, "celeste")) return &MOD_CELESTE;
    if (!strcmp(n, "undertale")) return &MOD_UNDERTALE;
    if (!strcmp(n, "hk")) return &MOD_HK;
    if (!strcmp(n, "pkmn")) return &MOD_PKMN;
    if (!strcmp(n, "acnh")) return &MOD_ACNH;
    if (!strcmp(n, "stardew")) return &MOD_STARDEW;
    if (!strcmp(n, "cuphead")) return &MOD_CUPHEAD;
    if (!strcmp(n, "etg")) return &MOD_ETG;
    if (!strcmp(n, "sts")) return &MOD_STS;
    if (!strcmp(n, "lgpe")) return &MOD_LGPE;
    if (!strcmp(n, "hades")) return &MOD_HADES;
    if (!strcmp(n, "moonlighter")) return &MOD_MOONLIGHTER;
    return named_by_name(n);
}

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
    if (argc < 3) { fprintf(stderr, "usage: see the top of game_tool.c\n"); return 2; }
    const GameMod *m = pick(argv[1]);
    size_t n;
    u8 *b = m ? slurp(argv[2], &n) : NULL;
    if (!b) { fprintf(stderr, "bad game or file\n"); return 2; }
    char err[300];
    u8 *raw = b;
    if (!game_open(m, raw, n, &b, &n, err, sizeof(err))) { printf("CHECK FAILED: %s\n", err); free(raw); return 3; }
    free(raw);
    if (argc == 3) {
        for (int g = 0; g < m->groups; g++) {
            Field *f = NULL;
            int c = m->fields(b, n, g, &f);
            printf("group %d %s: %d\n", g, m->group_names[g], c);
            for (int i = 0; i < c; i++)
                printf("  %s|%s|%s|%" PRId64 "|%" PRId64 "|%" PRId64 "\n", f[i].id, f[i].label,
                       f[i].kind == FIELD_BOOL ? "bool" : f[i].kind == FIELD_TEXT ? "text" : "int", f[i].value, f[i].min, f[i].max);
            free(f);
        }
        free(b);
        return 0;
    }
    if (argc < 7 || (argc - 5) % 2) { fprintf(stderr, "usage\n"); free(b); return 2; }
    int g = atoi(argv[4]);
    Field *f = NULL;
    int c = g >= 0 && g < m->groups ? m->fields(b, n, g, &f) : 0;
    int set = 0;
    for (int a = 5; a + 1 < argc; a += 2) {
        for (int i = 0; i < c; i++) {
            if (strcmp(f[i].id, argv[a])) continue;
            f[i].value = strtoll(argv[a + 1], NULL, 10);
            f[i].changed = true;
            set++;
        }
    }
    int missed = game_apply(m, b, n, g, f, c);
    free(f);
    u8 *outb = NULL;
    size_t outn = 0;
    if (!game_build(m, b, n, &outb, &outn, err, sizeof(err))) { printf("BUILD FAILED: %s\n", err); free(b); return 3; }
    free(b);
    b = outb;
    n = outn;
    FILE *o = fopen(argv[3], "wb");
    if (!o || fwrite(b, 1, n, o) != n) { fprintf(stderr, "write failed\n"); return 2; }
    fclose(o);
    printf("set %d missed %d\n", set, missed);
    free(b);
    return 0;
}
