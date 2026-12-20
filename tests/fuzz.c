// Mutation fuzzer for every parser in the app (built with AddressSanitizer and UBSan by build_host.sh).
//   fuzz SEED_DIR ROUNDS [RANDOM_SEED]
// Every file in SEED_DIR goes through every harness ROUNDS times, each time with random damage
// (flipped bytes, cut short, made longer, magic numbers). A crash, a sanitizer report or a failed
// check stops it with a message. It also checks that a downloaded zip never writes outside its folder.
#include "../source/games.h"
#include "../source/acnh.h"
#include "../source/hk.h"
#include "../source/pkmn.h"
#include "../source/byml.h"
#include "../source/btd5.h"
#include "../source/gdsav.h"
#include "../source/hexedit.h"
#include "../source/mk8.h"
#include "../source/nxsaves.h"
#include "../source/s3items.h"
#include "../source/smo.h"
#include "../source/splat2.h"
#include "../source/splat3.h"
#include "../source/unzip.h"
#include "../source/catalog.h"
#include "../source/texdec.h"
#include "../source/jsongames.h"
#include "../source/named.h"
#include "../source/more.h"
#include "../source/lgpe.h"
#include "../source/hades.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* the input being tried, written to $FUZZ_DUMP (if set) when a check fails, so the failure can be looked at */
static const u8 *cur_in;
static size_t cur_n;
static void dump_cur(void)
{
    const char *p = getenv("FUZZ_DUMP");
    FILE *f = p && cur_in ? fopen(p, "wb") : NULL;
    if (f) { fwrite(cur_in, 1, cur_n, f); fclose(f); }
}
#define FAIL(...) do { fprintf(stderr, "FUZZ FAIL: " __VA_ARGS__); fprintf(stderr, "\n"); dump_cur(); exit(1); } while (0)

static u32 rng = 12345;
static u32 rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static u8 *read_all(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (l < 0) { fclose(f); return NULL; }
    u8 *b = malloc((size_t)l + 1);
    if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f);
    if (b) *n = (size_t)l;
    return b;
}

static void write_all(const char *p, const u8 *b, size_t n)
{
    FILE *f = fopen(p, "wb");
    if (!f) FAIL("can't write %s", p);
    if (n && fwrite(b, 1, n, f) != n) FAIL("short write");
    fclose(f);
}

/* A damaged copy of src. Caller frees. */
static u8 *mutate(const u8 *src, size_t n, size_t *outn)
{
    size_t m = n;
    int kind = (int)(rnd() % 8);
    if (kind == 0 && n) m = rnd() % n;                       /* cut short */
    else if (kind == 1) m = n + 1 + rnd() % 64;              /* longer */
    u8 *b = malloc(m + 1);
    if (!b) FAIL("oom");
    memcpy(b, src, n < m ? n : m);
    for (size_t i = n; i < m; i++) b[i] = (u8)rnd();
    int flips = m ? 1 + (int)(rnd() % (kind == 2 ? 64 : 8)) : 0;
    static const u32 magic[] = { 0, 1, 0x7F, 0x80, 0xFF, 0x7FFF, 0xFFFF, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFEu };
    for (int k = 0; k < flips; k++) {
        size_t at = rnd() % m;
        if (rnd() % 3 == 0 && at + 4 <= m) {
            u32 v = magic[rnd() % (sizeof(magic) / sizeof(*magic))];
            memcpy(b + at, &v, 4);
        } else {
            b[at] = (u8)rnd();
        }
    }
    b[m] = 0;
    *outn = m;
    return b;
}

/* Every editor: check, read every group, max every value, write it back, all on damaged input. */
static void run_mod(const GameMod *m, u8 *b, size_t n)
{
    char err[300];
    m->check(b, n, err, sizeof(err));
    for (int g = -1; g <= m->groups; g++) {
        Field *f = NULL;
        int c = m->fields(b, n, g, &f);
        if (c < 0) continue;
        if (c > 0 && !f) FAIL("%s: %d fields and no list", m->title, c);
        for (int i = 0; i < c; i++) {
            if (f[i].min > f[i].max && f[i].kind == FIELD_INT) FAIL("%s: field %s has min > max", m->title, f[i].id);
            f[i].value = (rnd() & 1) ? f[i].max : f[i].min;
            f[i].changed = true;
        }
        m->apply(b, n, g, f, c);
        free(f);
        f = NULL;
        c = m->fields(b, n, g, &f);
        if (c > 0) { field_bulk(f, c); m->apply(b, n, g, f, c); }
        free(f);
    }
}

static const GameMod *const PLAIN_MODS[] = { &MOD_SPLAT2, &MOD_MIITOPIA, &MOD_LTD, &MOD_BOTW, &MOD_TOTK, &MOD_WONDER, &MOD_LM2, &MOD_HWDE, &MOD_PMOK, &MOD_SSBU, &MOD_CELESTE, &MOD_UNDERTALE, &MOD_ACNH, &MOD_LGPE };

static bool row(const S3Byml *y, size_t d, u32 cnt, void *cx);
static u32 s3table[S3_TABLE_N];
static bool have_s3table;
static char tmpdir[256];
static int unpacks, unpack_ok;

static bool check_tree(const char *dir, size_t base_len, int depth)
{
    /* Everything under dir must stay under it: no symlinks, nothing named .. */
    if (depth > 64) return false;
    DIR *d = opendir(dir);
    if (!d) return false;
    struct dirent *e;
    bool ok = true;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[4096];
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st) != 0 || S_ISLNK(st.st_mode)) { ok = false; break; }
        if (S_ISDIR(st.st_mode) && !check_tree(p, base_len, depth + 1)) { ok = false; break; }
    }
    closedir(d);
    return ok;
}

static void rm_tree(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[4096];
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st) == 0 && S_ISDIR(st.st_mode)) rm_tree(p);
        else unlink(p);
    }
    closedir(d);
    rmdir(dir);
}

/* Game picture formats: Yaz0, SARC, BNTX (with the swizzle and block decoders), shrinking. */
static void pictures(const u8 *b, size_t n, int depth)
{
    u8 *o = NULL;
    size_t on = 0;
    if (yaz0_decode(b, n, &o, &on, 4u << 20)) {
        if (!o || on == 0) FAIL("yaz0 ok with no output");
        if (depth < 2) pictures(o, on, depth + 1);
        free(o);
    } else if (o) FAIL("yaz0 failed but gave output");
    int c = sarc_count(b, n);
    for (int i = 0; i < c && i < 64; i++) {
        char name[64];
        const u8 *d;
        size_t len;
        if (!sarc_entry(b, n, i, name, sizeof(name), &d, &len)) continue;
        if (strlen(name) >= sizeof(name)) FAIL("sarc name not cut");
        if (d < b || d + len > b + n) FAIL("sarc entry outside the file");
        if (depth < 2) pictures(d, len, depth + 1);
    }
    if (sarc_entry(b, n, c, NULL, 0, &(const u8 *){ NULL }, &(size_t){ 0 })) FAIL("sarc entry past the end");
    const char *want[] = { NULL, "Item_Fruit_A", "zz" };
    for (int k = 0; k < 3; k++) {
        u8 *px = NULL;
        int w = -1, h = -1;
        if (bntx_decode(b, n, want[k], &px, &w, &h)) {
            if (!px || w < 1 || h < 1 || w > TEX_DIM_MAX || h > TEX_DIM_MAX) FAIL("bntx bad result");
            volatile u8 last = px[(size_t)w * h * 4 - 1];
            (void)last;
            int sw = w, sh = h;
            u8 *s = tex_shrink(px, &sw, &sh, 1 + (int)(rnd() % 128));
            if (!s || sw > w || sh > h || sw < 1 || sh < 1) FAIL("shrink");
            free(s);
            free(px);
        } else if (px) FAIL("bntx failed but gave pixels");
    }
    /* swizzle with random sizes against the damaged bytes as the source */
    u32 wb = 1 + rnd() % 64, hb = 1 + rnd() % 64, bpp = 1u << (rnd() % 5), bh = rnd() % 7;
    u8 *dst = malloc((size_t)wb * hb * bpp);
    if (dst) { tex_deswizzle(b, n, dst, wb, hb, bpp, bh); free(dst); }
}

static void one(u8 *b, size_t n)
{
    char err[300];
    free((void *)cur_in); /* the previous input */
    u8 *copy = malloc(n ? n : 1);
    if (copy) memcpy(copy, b, n);
    cur_in = copy;
    cur_n = n;

    pictures(b, n, 0);

    for (size_t i = 0; i < sizeof(PLAIN_MODS) / sizeof(*PLAIN_MODS); i++) {
        u8 *c = malloc(n + 1);
        memcpy(c, b, n);
        run_mod(PLAIN_MODS[i], c, n);
        free(c);
    }

    { /* editors with a work copy: open, edit, build, and the result must open and build the same again */
        static const GameMod *const LOADED[] = { &MOD_UNDERTALE, &MOD_HK, &MOD_PKMN, &MOD_STARDEW, &MOD_CUPHEAD,
                                                 &MOD_ETG, &MOD_STS, &MOD_MOONLIGHTER, &MOD_HADES,
#define NV(name, tid, title) &MOD_NV_##name,
#include "../source/named_list.h"
#undef NV
#define MG(name, tid, title) &MOD_MG_##name,
#include "../source/more_list.h"
#undef MG
        };
        for (size_t i = 0; i < sizeof(LOADED) / sizeof(*LOADED); i++) {
            u8 *w = NULL, *o = NULL, *w2 = NULL, *o2 = NULL;
            size_t wn = 0, on = 0, wn2 = 0, on2 = 0;
            if (game_open(LOADED[i], b, n, &w, &wn, err, sizeof(err))) {
                u8 *o0 = NULL;
                size_t on0 = 0;
                if (!game_build(LOADED[i], w, wn, &o0, &on0, err, sizeof(err))) FAIL("%s: build of an unedited copy failed: %s", LOADED[i]->title, err);
                if (on0 != n || memcmp(o0, b, n)) FAIL("%s: unedited round trip changed the file", LOADED[i]->title);
                free(o0);
                run_mod(LOADED[i], w, wn);
                if (game_build(LOADED[i], w, wn, &o, &on, err, sizeof(err))) {
                    if (!game_open(LOADED[i], o, on, &w2, &wn2, err, sizeof(err))) FAIL("%s: our own output doesn't open: %s", LOADED[i]->title, err);
                    if (!game_build(LOADED[i], w2, wn2, &o2, &on2, err, sizeof(err))) FAIL("%s: second build failed", LOADED[i]->title);
                    if (on2 != on || memcmp(o2, o, on)) FAIL("%s: second round trip changed the file", LOADED[i]->title);
                }
            }
            free(w); free(o); free(w2); free(o2);
        }
    }

    { /* Animal Crossing: header + personal.dat in, personal.dat out */
        u8 *w = NULL, *o = NULL, *w2 = NULL, *both = NULL;
        size_t wn = 0, on = 0, wn2 = 0;
        if (game_open(&MOD_ACNH, b, n, &w, &wn, err, sizeof(err))) {
            u8 *o0 = NULL;
            size_t on0 = 0;
            if (!game_build(&MOD_ACNH, w, wn, &o0, &on0, err, sizeof(err))) FAIL("acnh: unedited build failed: %s", err);
            if (on0 != n - ACNH_HDR || memcmp(o0, b + ACNH_HDR, on0)) FAIL("acnh: unedited round trip changed the file");
            free(o0);
            run_mod(&MOD_ACNH, w, wn);
            if (!game_build(&MOD_ACNH, w, wn, &o, &on, err, sizeof(err))) FAIL("acnh: build failed: %s", err);
            both = malloc(ACNH_HDR + on);
            memcpy(both, b, ACNH_HDR);
            memcpy(both + ACNH_HDR, o, on);
            if (!game_open(&MOD_ACNH, both, ACNH_HDR + on, &w2, &wn2, err, sizeof(err))) FAIL("acnh: our own output doesn't open: %s", err);
            if (wn2 != wn || memcmp(w2, w, wn)) FAIL("acnh: reopened copy differs from the edited one");
        }
        free(w); free(o); free(w2); free(both);
    }

    { /* gamedata .sav */
        GdEntry e;
        gd_check(b, n);
        if (gd_find(b, n, rnd(), &e)) { size_t first; u32 cnt; gd_array(b, n, &e, 4, &first, &cnt); }
    }

    { /* BYML: parse, write, parse again */
        BymlDoc doc;
        if (byml_parse(b, n, &doc, err, sizeof(err))) {
            u8 *out = NULL;
            size_t outn = 0;
            if (byml_write(&doc, &out, &outn, err, sizeof(err))) {
                BymlDoc d2;
                if (!byml_parse(out, outn, &d2, err, sizeof(err))) FAIL("byml: our own output doesn't parse: %s", err);
                byml_free(&d2);
            }
            free(out);
            byml_free(&doc);
        }
    }

    { /* Super Mario Odyssey */
        SmoSave s;
        if (smo_load(b, n, &s, err, sizeof(err))) {
            for (int cat = 0; cat < SMO_CAT_COUNT; cat++) {
                Field *f = NULL;
                int c = smo_cat_fields(&s, cat, &f);
                for (int i = 0; i < c; i++) { f[i].value = f[i].max; f[i].changed = true; }
                if (c > 0) smo_cat_apply(&s, cat, f, c);
                free(f);
            }
            u8 *out = NULL;
            if (smo_build(&s, b, &out, err, sizeof(err))) free(out);
            smo_free(&s);
        }
    }

    { /* Mario Kart 8 Deluxe */
        u8 *c = malloc(n + 1);
        memcpy(c, b, n);
        bool ok = mk8_check(c, n, err, sizeof(err));
        for (int g = 0; g < 8; g++) {
            Field *f = NULL;
            int k = mk8_fields(c, n, g, &f);
            for (int i = 0; i < k; i++) { f[i].value = f[i].max; f[i].changed = true; }
            if (k > 0) mk8_apply(c, n, g, f, k);
            free(f);
        }
        if (ok) mk8_fix_crc(c, n);
        free(c);
    }

    { /* Splatoon 2: decode, and the editor on the raw bytes as if decoded */
        u8 *plain = NULL;
        size_t pn = 0;
        if (splat2_decode(b, n, &plain, &pn) == S2_OK) {
            run_mod(&MOD_SPLAT2, plain, pn);
            u8 key[32] = { 0 }, *out = NULL;
            size_t on = 0;
            if (splat2_encode_checked(plain, pn, key, &out, &on) != S2_OK) FAIL("splat2: re-encode of a decoded save failed");
            free(out);
        }
        free(plain);
    }

    if (have_s3table) { /* Splatoon 3 */
        u8 *plain = NULL;
        size_t pn = 0;
        if (splat3_decode(s3table, b, n, &plain, &pn) == 0 && plain) {
            S3Work w = { plain, pn, NULL, 1700000000 };
            run_mod(&MOD_SPLAT3, (u8 *)&w, sizeof(w));
            free(w.plain);
        } else {
            free(plain);
        }
        /* the plain-text parser straight on the bytes */
        u8 *c = malloc(n + 1);
        memcpy(c, b, n);
        if (splat3_parse(c, n)) {
            S3Work w = { c, n, NULL, 1700000000 };
            run_mod(&MOD_SPLAT3, (u8 *)&w, sizeof(w));
            c = w.plain;
        }
        free(c);
        u32 t[S3_TABLE_N];
        splat3_table_from_main(b, n, t, err, sizeof(err));
        char ab[4096];
        splat3_abilities_from_main(b, n, ab, sizeof(ab), err, sizeof(err));
    }

    { /* item list BYML reader */
        S3Byml y;
        if (s3byml_open(&y, b, n)) {
            struct { int rows; } ctx = { 0 };
            s3byml_rows(&y, row, &ctx);
        }
    }

    { /* Bloons TD 5 */
        Btd5Work w;
        if (btd5_decode(b, n, &w) == BTD5_OK) {
            run_mod(&MOD_BTD5, (u8 *)&w, sizeof(w));
            u8 *out = NULL;
            size_t on = 0;
            int e = btd5_encode_checked(w.j, w.n, w.upper_hex, &out, &on);
            if (e != BTD5_OK && e != BTD5_TOO_BIG) FAIL("btd5: re-encode failed: %s", btd5_err(e));
            free(out);
            free(w.j);
        }
        char *j = malloc(n + 1);
        memcpy(j, b, n);
        j[n] = 0;
        if (btd5_json_valid(j, n)) { s64 v; btd5_get_int(j, n, "Items.MonkeyMoney", &v); btd5_get_int(j, n, "a.b.c.d", &v); }
        free(j);
    }

    { /* downloader: the GitHub list and the cache file */
        NxsIndex ix;
        memset(&ix, 0, sizeof(ix));
        if (nxs_parse_tree((const char *)b, n, &ix, err, sizeof(err)) == 0) {
            for (int i = 0; i < ix.count; i++) {
                char url[2048], lab[256];
                if (!ix.e[i].path || !ix.e[i].name) FAIL("nxs: entry without a path");
                if (strstr(ix.e[i].path, "..")) {
                    /* allowed in a name, but the URL must still be encoded */
                }
                if (nxs_raw_url(&ix.e[i], url, sizeof(url))) {
                    for (const char *p = url; *p; p++)
                        if (*p <= ' ' || *p == '"' || *p == '<' || *p == '>' || *p == '\\' || (u8)*p >= 0x7F)
                            FAIL("nxs: unsafe byte 0x%02X in a download address", (u8)*p);
                    if (strncmp(url, NXS_RAW_BASE, strlen(NXS_RAW_BASE))) FAIL("nxs: address outside the repo");
                }
                nxs_label(ix.e[i].name, lab, sizeof(lab));
                nxs_name_has_title(ix.e[i].name, 0x0100000000010000ull);
            }
            char cp[300];
            snprintf(cp, sizeof(cp), "%s/cache.txt", tmpdir);
            if (nxs_cache_write(&ix, cp) == 0) {
                NxsIndex back;
                memset(&back, 0, sizeof(back));
                if (nxs_cache_read(&back, cp) != 0 || back.count != ix.count) FAIL("nxs: cache doesn't read back");
                for (int i = 0; i < ix.count; i++)
                    if (strcmp(back.e[i].path, ix.e[i].path) || back.e[i].size != ix.e[i].size) FAIL("nxs: cache entry %d differs", i);
                nxs_free(&back);
            }
            nxs_free(&ix);
        }
        char cp[300];
        snprintf(cp, sizeof(cp), "%s/cache_raw.txt", tmpdir);
        write_all(cp, b, n);
        memset(&ix, 0, sizeof(ix));
        if (nxs_cache_read(&ix, cp) == 0) nxs_free(&ix);
        char lab[64];
        char *s = malloc(n + 1);
        memcpy(s, b, n);
        s[n] = 0;
        nxs_label(s, lab, sizeof(lab));
        nxs_name_has_title(s, 0x0100ABCDEF000000ull);
        size_t off;
        u8 by;
        u32 v;
        parse_byte(s, &by);
        parse_u32_value(s, &v);
        parse_offset(s, n, &off);
        free(s);
    }

    { /* the Apps list, and an .nro's version */
        static Catalog cat;
        char why[200];
        if (catalog_parse(b, n, &cat, why, sizeof(why))) {
            if (cat.count < 0 || cat.count > CATALOG_MAX_APPS) FAIL("bad app count");
            for (int i = 0; i < cat.count; i++) {
                if (!catalog_app_ok(&cat.apps[i])) FAIL("an app that fails its checks was kept");
                if (strncmp(cat.apps[i].url, CATALOG_DL_PREFIX, strlen(CATALOG_DL_PREFIX))) FAIL("a download from another account");
                if (strstr(cat.apps[i].url, "..") || strchr(cat.apps[i].id, '/')) FAIL("a path escape got through");
            }
        }
        char np[300], ver[24];
        snprintf(np, sizeof(np), "%s/v.nro", tmpdir);
        write_all(np, b, n);
        catalog_nro_version(np, ver, sizeof(ver));
        unlink(np);
    }

    { /* downloader: a zip, planned and unpacked into an empty folder */
        char zp[300], box[300], out[320];
        snprintf(zp, sizeof(zp), "%s/z.zip", tmpdir);
        snprintf(box, sizeof(box), "%s/box", tmpdir);
        snprintf(out, sizeof(out), "%s/out", box);
        write_all(zp, b, n);
        Zip z;
        if (zip_open(&z, zp) == ZIP_OK) {
            NxsPlan p;
            if (nxs_plan_for(&z, &p, (rnd() & 1) != 0, err, sizeof(err)) == 0) {
                rm_tree(box);
                mkdir(box, 0755);
                mkdir(out, 0755);
                unpacks++;
                if (nxs_unpack(&z, &p, out, err, sizeof(err)) == 0) unpack_ok++;
                /* box must hold only out, and out only plain files and folders */
                DIR *d = opendir(box);
                struct dirent *e;
                while (d && (e = readdir(d)))
                    if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && strcmp(e->d_name, "out"))
                        FAIL("zip wrote outside its folder: %s", e->d_name);
                if (d) closedir(d);
                if (!check_tree(out, strlen(out), 0)) FAIL("zip made a link or went too deep");
                rm_tree(box);
                nxs_plan_free(&p);
            }
            for (int i = 0; i < z.count && i < 4; i++) {
                char dst[320];
                snprintf(dst, sizeof(dst), "%s/x.bin", tmpdir);
                zip_extract(&z, i, dst);
                unlink(dst);
            }
            zip_close(&z);
        }
        unlink(zp);
    }
}

static bool row(const S3Byml *y, size_t d, u32 cnt, void *cx)
{
    (void)cx;
    s64 v;
    const char *s;
    size_t l;
    s3byml_int(y, d, cnt, "Id", &v);
    s3byml_str(y, d, cnt, "__RowId", &s, &l);
    return true;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: fuzz SEED_DIR ROUNDS\n"); return 2; }
    int rounds = atoi(argv[2]);
    if (argc > 3) rng = (u32)strtoul(argv[3], NULL, 10) | 1;
    snprintf(tmpdir, sizeof(tmpdir), "/tmp/sse-fuzz-%d", (int)getpid());
    mkdir(tmpdir, 0755);
    char tp[600];
    snprintf(tp, sizeof(tp), "%s/s3_table.bin", argv[1]);
    size_t tn;
    u8 *t = read_all(tp, &tn);
    if (t && tn == sizeof(s3table)) { memcpy(s3table, t, tn); have_s3table = true; }
    free(t);
    DIR *d = opendir(argv[1]);
    if (!d) FAIL("no seed folder");
    struct dirent *e;
    int files = 0;
    while ((e = readdir(d))) {
        char p[600];
        snprintf(p, sizeof(p), "%s/%s", argv[1], e->d_name);
        struct stat st;
        if (stat(p, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > 4 * 1024 * 1024) continue;
        size_t n;
        u8 *b = read_all(p, &n);
        if (!b) continue;
        files++;
        b[n] = 0;
        one(b, n); /* the seed itself */
        for (int r = 0; r < rounds; r++) {
            size_t mn;
            u8 *m = mutate(b, n, &mn);
            one(m, mn);
            free(m);
        }
        fprintf(stderr, "  %-28s ok\n", e->d_name);
        free(b);
    }
    closedir(d);
    rm_tree(tmpdir);
    printf("fuzz: %d seeds x %d rounds, no crashes (%d zips unpacked, %d fully)\n", files, rounds, unpacks, unpack_ok);
    return 0;
}
