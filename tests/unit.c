// Unit tests for the PC build. Run by run_host.sh.
#include "../source/backup.h"
#include "../source/bymlview.h"
#include "../source/fields.h"
#include "../source/mk8.h"
#include "../source/smo.h"
#include "../source/fsutil.h"
#include "../source/hexedit.h"
#include "../source/saves.h"
#include "../source/settings.h"
#include "../source/splat.h"
#include "../source/plat.h"
#include "../source/aes.h"
#include "../source/games.h"
#include "../source/acnh.h"
#include "../source/hk.h"
#include "../source/pkmn.h"
#include "../source/sha256.h"
#include "../source/gdsav.h"
#include "../source/splat2.h"
#include "../source/splat3.h"
#include "../source/s3items.h"
#include "../source/btd5.h"
#include "../source/zelda_names.h"
#include "../source/ltd_lists.h"
#include "../source/jsontext.h"
#include "../source/pictures.h"
#include "../source/layout.h"
#include "../source/art.h"
#include "../source/texdec.h"
#include "../source/ui.h"
#include "../source/skin.h"
#include "../source/lgpe.h"
#include "../source/hades.h"
#include "../source/jsongames.h"
#include "../source/named.h"
#include "../source/more.h"
#include "../source/appdir.h"
#include "../source/zipw.h"
#include "../source/catalog.h"
#include "../source/mask.h"
#include "../source/sound.h"
#include "../source/slots.h"
#include "../source/search.h"
#include "../source/transfer.h"
#include "../source/mtp.h"
#include "../source/web.h"
#include "../source/history.h"
#include "../source/favs.h"
#include "../source/health.h"
#include "../source/lang.h"
#include <fcntl.h>
#include "../source/home.h"
#include "../source/unzip.h"
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

extern int host_commits, host_fail_at, host_fail_seen;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s | %s\n", __LINE__, #c, fs_error()); fails++; } } while (0)

static long fsize(const char *p) { struct stat st; return stat(p, &st) == 0 ? (long)st.st_size : -1; }
static int sh(const char *fmt, const char *a, const char *b)
{
    char cmd[4096];
    snprintf(cmd, sizeof(cmd), fmt, a, b);
    return system(cmd);
}

static void test_parsers(void)
{
    char o[16];
    CHECK(path_join(o, sizeof(o), "a/", "b") && !strcmp(o, "a/b"));
    CHECK(path_join(o, sizeof(o), "save:/", "x") && !strcmp(o, "save:/x"));
    CHECK(!path_join(o, sizeof(o), "aaaaaaaaaa", "bbbbbbbbbb"));
    CHECK(crc32_calc((const u8 *)"123456789", 9) == 0xCBF43926u);
    u8 b; u32 v; size_t off;
    CHECK(parse_byte("ff", &b) && b == 0xFF);
    CHECK(parse_byte("0A", &b) && b == 0x0A);
    CHECK(!parse_byte("100", &b) && !parse_byte("", &b) && !parse_byte("g1", &b) && !parse_byte("-1", &b));
    CHECK(parse_u32_value("4294967295", &v) && v == 0xFFFFFFFFu);
    CHECK(parse_u32_value("-1", &v) && v == 0xFFFFFFFFu);
    CHECK(parse_u32_value("-2147483648", &v) && v == 0x80000000u);
    CHECK(!parse_u32_value("4294967296", &v) && !parse_u32_value("-2147483649", &v));
    CHECK(!parse_u32_value("12x", &v) && !parse_u32_value("", &v) && !parse_u32_value(" ", &v));
    CHECK(parse_offset("0x10", 100, &off) && off == 16);
    CHECK(parse_offset("63", 100, &off) && off == 0x63);
    CHECK(!parse_offset("64", 100, &off) && !parse_offset("0x", 100, &off) && !parse_offset("zz", 100, &off));
    CHECK(!parse_offset("ffffffffffffffffff", 100, &off));
}

static void test_names(void)
{
    char o[32];
    saves_copy_name(o, sizeof(o), "Splatoon\x01 2", 16);
    CHECK(!strcmp(o, "Splatoon 2"));
    saves_copy_name(o, sizeof(o), "\xE3\x82\xB9\xE3\x83\x97", 6); /* Japanese, valid */
    CHECK(!strcmp(o, "\xE3\x82\xB9\xE3\x83\x97"));
    saves_copy_name(o, sizeof(o), "A\xE3\x82" "B", 4); /* cut-off sequence dropped */
    CHECK(!strcmp(o, "AB"));
    saves_copy_name(o, sizeof(o), "\xC0\xAF", 2); /* overlong '/' */
    CHECK(!strcmp(o, "?"));
    saves_copy_name(o, 4, "\xE3\x82\xB9\xE3\x83\x97", 6); /* never splits a character */
    CHECK(!strcmp(o, "\xE3\x82\xB9"));
    saves_copy_name(o, sizeof(o), "abc", 2); /* respects the source size */
    CHECK(!strcmp(o, "ab"));
}

static void test_settings(const char *root)
{
    char p[600], bad[700];
    settings_defaults(&g_set);
    CHECK(g_set.backup_before_write && g_set.confirm_writes && !g_set.allow_encrypted_edit && g_set.max_backups == 0);
    CHECK(g_set.game_menus);   /* game menus are on to start with */
    snprintf(p, sizeof(p), "%s/sd/my backups", root);
    CHECK(settings_check_root(p) == NULL);
    snprintf(bad, sizeof(bad), "%s/sd/../etc", root);
    CHECK(settings_check_root(bad) != NULL);
    snprintf(bad, sizeof(bad), "%s/sd//x", root);
    CHECK(settings_check_root(bad) != NULL);
    snprintf(bad, sizeof(bad), "%s/sd/a;b", root);
    CHECK(settings_check_root(bad) != NULL);
    CHECK(settings_check_root("/etc/x") != NULL);
    CHECK(settings_check_root("") != NULL);

    g_set.dark_theme = false; g_set.max_backups = 5; g_set.value_view = true; g_set.game_menus = false;
    snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%.199s", p);
    CHECK(settings_save() == 0);
    settings_defaults(&g_set);
    settings_load();
    CHECK(!g_set.dark_theme && g_set.max_backups == 5 && g_set.value_view && !g_set.game_menus && !strcmp(g_set.backup_root, p));

    /* A hand-edited file with bad values keeps the defaults for those. */
    char ini[700];
    snprintf(ini, sizeof(ini), "%s/settings.ini", plat_app_dir());
    FILE *f = fopen(ini, "w");
    fprintf(f, "max_backups=7\nbackup_root=/etc\nconfirm_writes=maybe\nallow_encrypted_edit=1\ngame_menus=2\nbogus\n=\n");
    fclose(f);
    settings_defaults(&g_set);
    settings_load();
    CHECK(g_set.max_backups == 0 && g_set.confirm_writes && g_set.allow_encrypted_edit && g_set.game_menus);
    char def[700];
    snprintf(def, sizeof(def), "%s/backups", plat_app_dir());
    CHECK(!strcmp(g_set.backup_root, def));
    settings_defaults(&g_set);
}

static void test_splat2(void)
{
    static u8 buf[0x88D90];
    Splat2Info i;
    char text[1024];
    CHECK(!splat2_parse(buf, 0x40, &i));
    CHECK(!splat2_parse(NULL, 100, &i));
    buf[0] = 8;
    CHECK(splat2_parse(buf, sizeof(buf), &i) && i.version == 8 && i.size_ok && i.body_aligned);
    splat2_describe(&i, text, sizeof(text));
    CHECK(strstr(text, "version: 8") && strstr(text, "ban"));
    CHECK(splat2_parse(buf, sizeof(buf) - 1, &i) && !i.size_ok && !i.body_aligned);
    buf[0] = 0;
    CHECK(splat2_parse(buf, 0x483B0, &i) && i.size_ok);
    buf[0] = 99;
    CHECK(splat2_parse(buf, sizeof(buf), &i) && i.expected == 0 && !i.size_ok);
    splat2_describe(&i, text, 10); /* truncates safely */
    CHECK(strlen(text) == 9);
    CHECK(game_kind(0x01003BC0000A0000ull, "x") == GAME_SPLATOON2);
    CHECK(game_kind(0x0100C2500FC20000ull, "x") == GAME_SPLATOON3);
    CHECK(game_kind(0x0100000000010000ull, "x") == GAME_SMO);
    CHECK(game_kind(0x0100000000000001ull, "Splatoon 2") == GAME_SPLATOON2);
    CHECK(game_save_encrypted(GAME_SPLATOON2) && game_save_encrypted(GAME_SPLATOON3) && !game_save_encrypted(GAME_SMO));
}

static void test_files(const char *root)
{
    char d[600], src[700], dst[700], file[800];
    snprintf(d, sizeof(d), "%s/files", root);
    snprintf(src, sizeof(src), "%s/src", d);
    snprintf(dst, sizeof(dst), "%s/dst", d);
    sh("rm -rf '%s' && mkdir -p '%s/sub/deeper'", d, src);
    sh("head -c 100000 /dev/urandom > '%s/sub/deeper/big.bin' && echo hi > '%s/a.txt'", src, src);
    host_commits = 0;
    CHECK(fs_copy_tree(src, dst, "save", 16 * 1024) == 0);
    CHECK(host_commits >= 7); /* 100000 / 16384 rounds up to 7, plus per-file commits */
    CHECK(sh("diff -r '%s' '%s'", src, dst) == 0);

    snprintf(file, sizeof(file), "%s/a.txt", dst);
    CHECK(fs_write_range(file, "HO", 0, 2, "save", 16 * 1024) == 0);
    CHECK(fsize(file) == 3);
    CHECK(fs_write_range(file, "XX", 2, 2, NULL, 0) != 0); /* past the end: refused */
    CHECK(fsize(file) == 3);

    CHECK(fs_delete_contents(dst) == 0);
    CHECK(fs_is_dir(dst));
    CHECK(sh("test -z \"$(ls -A '%s')\"%s", dst, "") == 0);

    setenv("HOST_FAIL_COMMIT", "1", 1);
    CHECK(fs_copy_tree(src, dst, "save", 16 * 1024) != 0);
    CHECK(strstr(fs_error(), "failed") != NULL);
    unsetenv("HOST_FAIL_COMMIT");
}

static void test_backups(const char *root)
{
    char save[600], b1[PATH_LEN], b2[PATH_LEN], safety[PATH_LEN], dir[PATH_LEN], tmp[PATH_LEN];
    snprintf(save, sizeof(save), "%s/bsave", root);
    sh("rm -rf '%s' && mkdir -p '%s/d'", save, save);
    sh("echo one > '%s/save.dat' && head -c 70000 /dev/urandom > '%s/d/big.bin'", save, save);
    SaveEntry e;
    memset(&e, 0, sizeof(e));
    e.app_id = 0x01003BC0000A0000ull;
    e.uid[0] = 1;
    e.uid[1] = 2;
    snprintf(e.game, sizeof(e.game), "Splatoon 2");
    snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s/bk", root);

    CHECK(backup_make(&e, save, b1, sizeof(b1), "first") == 0);
    CHECK(backup_make(&e, save, b2, sizeof(b2), NULL) == 0);
    CHECK(strcmp(b1, b2) != 0);
    {   /* the note sits next to the backup, not in it, so a restore can't copy it into the save */
        char note[128];
        const char *n1 = strrchr(b1, '/') + 1, *n2 = strrchr(b2, '/') + 1;
        CHECK(backup_note(&e, n1, note, sizeof(note)) && !strcmp(note, "first"));
        CHECK(!backup_note(&e, n2, note, sizeof(note)) && note[0] == 0);
        CHECK(!backup_note(&e, "../x", note, sizeof(note)));
        CHECK(sh("test -f '%s.txt' && ! test -e '%s/first'", b1, b1) == 0);
        CHECK(backup_note(&e, n1, note, 4) && !strcmp(note, "fir"));
    }
    CHECK(sh("diff -r '%s' '%s'", save, b1) == 0);
    CHECK(backup_dir_for(&e, dir, sizeof(dir)));
    CHECK(sh("grep -q 'Splatoon 2' '%s/01003BC0000A0000/game.txt'%s", g_set.backup_root, "") == 0);

    /* Folders that aren't backups are never listed or deleted. */
    if (!path_join(tmp, sizeof(tmp), dir, "notes")) fails++;
    fs_mkdirs(tmp);
    char **names;
    int n = backup_list(&e, &names);
    CHECK(n == 2);
    if (n == 2) CHECK(strcmp(names[0], names[1]) > 0);
    backup_free_list(names, n);
    CHECK(backup_delete(&e, "notes") != 0);
    CHECK(backup_delete(&e, "../bk") != 0);
    CHECK(fs_is_dir(tmp));

    /* Restore puts the old save back, with a safety backup of the current one. */
    sh("echo two > '%s/save.dat' && echo junk > '%s/extra.txt'", save, save);
    host_commits = 0;
    CHECK(backup_restore(&e, b1, "save", save, safety, sizeof(safety), "before restore") == 0);
    CHECK(host_commits >= 5);
    CHECK(sh("diff -r '%s' '%s'", save, b1) == 0);
    CHECK(sh("grep -q two '%s/save.dat' && test -f '%s/extra.txt'", safety, safety) == 0);
    CHECK(backup_restore(&e, "/nonexistent", "save", save, safety, sizeof(safety), "before restore") != 0);
    CHECK(sh("diff -r '%s' '%s'", save, b1) == 0); /* a failed restore changed nothing */
    {   /* a restore that fails part way puts the save from before back */
        char other[PATH_LEN];
        sh("echo three > '%s/save.dat'%s", save, "");
        CHECK(backup_make(&e, save, other, sizeof(other), NULL) == 0);
        sh("echo four > '%s/save.dat' && echo more > '%s/more.txt'", save, save);
        host_fail_seen = 0, host_fail_at = 2;        /* the first commit inside the copy */
        CHECK(backup_restore(&e, other, "save", save, safety, sizeof(safety), "before restore") == BACKUP_ROLLED_BACK);
        host_fail_at = 0;
        CHECK(safety[0] && sh("grep -q four '%s/save.dat' && test -f '%s/more.txt'", save, save) == 0);
        CHECK(sh("diff -r '%s' '%s'", save, safety) == 0);
        host_fail_seen = 0, host_fail_at = 1;        /* the commit after clearing */
        CHECK(backup_restore(&e, other, "save", save, safety, sizeof(safety), "before restore") == BACKUP_ROLLED_BACK);
        host_fail_at = 0;
        CHECK(sh("grep -q four '%s/save.dat'%s", save, "") == 0);
        /* put the state the rest of this test expects back */
        CHECK(backup_restore(&e, b1, "save", save, safety, sizeof(safety), "before restore") == 0);
        CHECK(sh("diff -r '%s' '%s'", save, b1) == 0);
    }
    {   /* when the safety backup can't be made, nothing changes and no folder is named */
        char keep[sizeof(g_set.backup_root)];
        snprintf(keep, sizeof(keep), "%s", g_set.backup_root);
        snprintf(g_set.backup_root, sizeof(g_set.backup_root), "/proc/no-such-place");
        snprintf(safety, sizeof(safety), "x");
        CHECK(backup_restore(&e, b1, "save", save, safety, sizeof(safety), "before restore") == -1 && safety[0] == 0);
        snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s", keep);
        CHECK(sh("diff -r '%s' '%s'", save, b1) == 0);
    }

    /* Pruning keeps the newest N, and never the one being restored from. */
    g_set.max_backups = 3;
    for (int i = 0; i < 4; i++) CHECK(backup_make(&e, save, b2, sizeof(b2), NULL) == 0);
    n = backup_list(&e, &names);
    CHECK(n == 3);
    if (n == 3) CHECK(strstr(b2, names[0]) != NULL); /* the newest backup is the one just made */
    if (n == 3) CHECK(strstr(b1, names[2]) != NULL); /* the oldest of all is never pruned */
    backup_free_list(names, n);
    n = backup_list(&e, &names);
    if (n == 3) {
        char oldest[PATH_LEN];
        CHECK(path_join(oldest, sizeof(oldest), dir, names[2]));
        CHECK(backup_restore(&e, oldest, "save", save, safety, sizeof(safety), "before restore") == 0);
        CHECK(fs_is_dir(oldest)); /* kept although it is the oldest */
        backup_free_list(names, n);
        n = backup_list(&e, &names);
        CHECK(n == 3);
        if (n == 3) CHECK(strstr(safety, names[0]) != NULL); /* the safety backup survives pruning */
        char note[128];
        if (n == 3) CHECK(backup_note(&e, names[0], note, sizeof(note)) && !strcmp(note, "before restore"));
    }
    backup_free_list(names, n);
    g_set.max_backups = 0;
    snprintf(tmp, sizeof(tmp), "%s", b2);
    char *slash = strrchr(tmp, '/');
    CHECK(slash && backup_delete(&e, slash + 1) == 0 && !fs_is_dir(b2));
    slash = strrchr(b1, '/');
    CHECK(slash && backup_delete(&e, slash + 1) == 0 && sh("! test -e '%s.txt'%s", b1, "") == 0); /* note goes too */
}


static u8 *load_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc((size_t)len);
    *n = b ? fread(b, 1, (size_t)len, f) : 0;
    fclose(f);
    return b;
}


static void test_fields(void)
{
    char why[128];
    Field f = { .kind = FIELD_INT, .value = 5, .min = 0, .max = 9999 };
    CHECK(field_parse(&f, " 9999 ", why, sizeof(why)) && f.value == 9999 && f.changed);
    CHECK(!field_parse(&f, "10000", why, sizeof(why)) && f.value == 9999);
    CHECK(!field_parse(&f, "-1", why, sizeof(why)) && !field_parse(&f, "12a", why, sizeof(why)) && !field_parse(&f, "", why, sizeof(why)));
    CHECK(!field_parse(&f, "99999999999999999999999", why, sizeof(why)));
    Field g = { .kind = FIELD_FLOAT, .float32 = true };
    CHECK(field_parse(&g, "1.5", why, sizeof(why)) && g.fvalue == 1.5);
    CHECK(!field_parse(&g, "1e39", why, sizeof(why)) && !field_parse(&g, "nan", why, sizeof(why)) && !field_parse(&g, "inf", why, sizeof(why)));
    Field t = { .kind = FIELD_TEXT };
    CHECK(!field_parse(&t, "1", why, sizeof(why)));
    Field list[3] = { { .kind = FIELD_BOOL, .bulk = true }, { .kind = FIELD_INT, .max = 50, .bulk = true }, { .kind = FIELD_INT, .max = 7 } };
    CHECK(field_bulk_count(list, 3) == 2 && field_bulk(list, 3) == 2 && list[0].value == 1 && list[1].value == 50 && list[2].value == 0);
    CHECK(field_bulk(list, 3) == 0);
    char v[64];
    field_value_text(&list[0], v, sizeof(v));
    CHECK(!strcmp(v, "On"));
}

static int find_field(const Field *f, int n, const char *id)
{
    for (int i = 0; f && i < n; i++)
        if (!strcmp(f[i].id, id) || !strcmp(f[i].label, id)) return i;
    return -1;
}

static void test_smo(const char *root)
{
    CHECK(smo_is_save_name("File0.bin") && smo_is_save_name("File12.bin"));
    CHECK(!smo_is_save_name("File.bin") && !smo_is_save_name("File0.bin.bak") && !smo_is_save_name("common.bin") && !smo_is_save_name("Filex.bin"));

    char path[PATH_LEN], err[160];
    size_t n;
    path_join(path, sizeof(path), root, "smo.bin");
    u8 *orig = load_file(path, &n);
    CHECK(orig && n == 0x20000C);
    if (!orig) return;
    SmoSave s;
    CHECK(smo_load(orig, n, &s, err, sizeof(err)) && s.crc_ok && s.size == n);
    for (int c = 0; c < SMO_CAT_COUNT; c++) CHECK(smo_cat_present(&s, c));

    Field *f;
    int fc = smo_cat_fields(&s, SMO_COINS, &f);
    CHECK(fc == 1 && f[0].value == 345 && f[0].max == 9999);
    field_bulk(f, fc);
    CHECK(smo_cat_apply(&s, SMO_COINS, f, fc) == 0);
    free(f);

    fc = smo_cat_fields(&s, SMO_OUTFITS, &f);
    CHECK(fc == 42);
    int aloha = find_field(f, fc, "MarioAloha"), m64 = find_field(f, fc, "Mario64");
    CHECK(aloha >= 0 && f[aloha].value == 1 && m64 >= 0 && f[m64].value == 0);
    CHECK(field_bulk(f, fc) == 39);
    CHECK(smo_cat_apply(&s, SMO_OUTFITS, f, fc) == 0);
    free(f);

    fc = smo_cat_fields(&s, SMO_CAPS, &f); /* 40 known + one name the list doesn't know */
    int fut = find_field(f, fc, "MarioFuture");
    CHECK(fc == 41 && fut >= 0 && f[fut].value == 1 && !f[fut].bulk);
    int caloha = find_field(f, fc, "MarioAloha");
    field_toggle(&f[caloha]); /* remove one */
    CHECK(smo_cat_apply(&s, SMO_CAPS, f, fc) == 0);
    free(f);

    /* every other value: flip one moon in the tree view */
    Field *tf;
    int tn = bymlview_fields(&s.doc.root, &tf);
    int shine = find_field(tf, tn, "ShineData"), seed = find_field(tf, tn, "Seed"), cam = find_field(tf, tn, "CameraSpeed");
    CHECK(tn == 16 && shine >= 0 && tf[shine].kind == FIELD_LINK && seed >= 0 && tf[seed].kind == FIELD_TEXT &&
          !strcmp(tf[seed].text, "18446744073709551615") && cam >= 0 && tf[cam].kind == FIELD_FLOAT && tf[cam].fvalue == 1.5);
    BymlNode *moons = &s.doc.root.kids[shine];
    free(tf);
    tn = bymlview_fields(&moons->kids[1], &tf);
    int got = find_field(tf, tn, "IsGot");
    CHECK(got >= 0 && tf[got].value == 0);
    field_toggle(&tf[got]);
    bymlview_apply(&moons->kids[1], tf, tn);
    free(tf);
    tn = bymlview_fields(moons, &tf);
    CHECK(tn == 40 && !strncmp(tf[2].label, "#3  Shine_002", 13));
    free(tf);

    u8 *now;
    CHECK(smo_build(&s, orig, &now, err, sizeof(err)));
    smo_free(&s);
    CHECK(le32(now) == crc32_calc(now + 4, n - 4) && le32(now + 4) == 1 && le32(now + 8) == n);
    SmoSave t;
    CHECK(smo_load(now, n, &t, err, sizeof(err)) && t.crc_ok);
    const BymlNode *r = &t.doc.root;
    CHECK(byml_dict_get(r, "CoinNum")->v.i == 9999 && byml_dict_get(r, "TotalCoinNum")->v.i == 3450);
    const BymlNode *cl = byml_dict_get(r, "ItemCloth"), *cap = byml_dict_get(r, "ItemCap");
    CHECK(cl->count == 50 && cap->count == 50 && !strcmp(cl->kids[41].str, "MarioUnderwear") && !cl->kids[42].str[0]);
    bool has_aloha = false;
    for (u32 i = 0; i < cap->count; i++) has_aloha |= !strcmp(cap->kids[i].str, "MarioAloha");
    CHECK(!has_aloha && !strcmp(cap->kids[1].str, "MarioFuture") && !cap->kids[49].str[0]);
    const BymlNode *mn = byml_dict_get(r, "ShineData");
    CHECK(mn->count == 40 && byml_dict_get(&mn->kids[1], "IsGot")->v.b && !byml_dict_get(&mn->kids[2], "IsGot")->v.b);
    CHECK(byml_dict_get(r, "Seed")->v.u64 == UINT64_MAX && byml_double(byml_dict_get(r, "PlayTime")) == 3600.5);
    CHECK(byml_dict_get(byml_dict_get(r, "HackDictionary"), "Frog")->v.b);
    CHECK(!strcmp(byml_dict_get(r, "CurrentClothName")->str, "MarioAloha"));
    smo_free(&t);

    /* too small for the new data */
    CHECK(smo_load(now, n, &t, err, sizeof(err)));
    t.size = SMO_HDR + 64;
    u8 *bad;
    CHECK(!smo_build(&t, now, &bad, err, sizeof(err)) && strstr(err, "too big"));
    smo_free(&t);

    /* damaged files */
    now[0] ^= 1;
    CHECK(smo_load(now, n, &t, err, sizeof(err)) && !t.crc_ok);
    smo_free(&t);
    u8 hdr = now[0xF];
    now[0xF] = 0x7F; /* BYML size bigger than the file */
    CHECK(!smo_load(now, n, &t, err, sizeof(err)));
    now[0xF] = hdr;
    now[0x10] = 'X';
    CHECK(!smo_load(now, n, &t, err, sizeof(err)));
    CHECK(!smo_load(now, 16, &t, err, sizeof(err)));
    free(now);
    free(orig);

    /* a list with no free slots */
    path_join(path, sizeof(path), root, "smo_full.bin");
    orig = load_file(path, &n);
    CHECK(orig && smo_load(orig, n, &s, err, sizeof(err)));
    if (!orig) return;
    fc = smo_cat_fields(&s, SMO_STICKERS, &f);
    int lava = find_field(f, fc, "StickerLava"), city = find_field(f, fc, "StickerCity");
    field_toggle(&f[lava]);
    CHECK(smo_cat_apply(&s, SMO_STICKERS, f, fc) == 1);
    free(f);
    fc = smo_cat_fields(&s, SMO_STICKERS, &f);
    field_toggle(&f[city]);
    field_toggle(&f[lava]);
    CHECK(smo_cat_apply(&s, SMO_STICKERS, f, fc) == 0);
    free(f);
    const BymlNode *st = byml_dict_get(&s.doc.root, "ItemSticker");
    CHECK(st->count == 5 && !strcmp(st->kids[4].str, "StickerLava") && !strcmp(st->kids[1].str, "StickerClash"));
    smo_free(&s);
    free(orig);
}

static void test_mk8(void)
{
    size_t n = 0x10000;
    u8 *b = calloc(1, n);
    memcpy(b, "SUTC", 4);
    memcpy(b + 0x48, "SUTC", 4);
    b[0x195C] = 0xD2; b[0x195D] = 0x04; /* 1234 coins */
    char err[200];
    CHECK(!mk8_check(b, n, err, sizeof(err))); /* checksum not set yet */
    mk8_fix_crc(b, n);
    CHECK(mk8_check(b, n, err, sizeof(err)));
    CHECK(!mk8_check(b, 0x100, err, sizeof(err)));
    Field *f;
    int fc = mk8_fields(b, n, MK8_MAIN, &f);
    CHECK(fc == 6 && !strcmp(f[0].label, "Coins") && f[0].value == 1234 && f[0].max == 99999);
    char why[128];
    CHECK(field_parse(&f[0], "99999", why, sizeof(why)) && !field_parse(&f[0], "100000", why, sizeof(why)));
    mk8_apply(b, n, MK8_MAIN, f, fc);
    free(f);
    CHECK(le32(b + 0x195C) == 99999 && !mk8_check(b, n, err, sizeof(err)));
    mk8_fix_crc(b, n);
    CHECK(mk8_check(b, n, err, sizeof(err)));
    fc = mk8_fields(b, n, MK8_WIRELESS, &f);
    CHECK(fc == 22 && f[0].max == 9999);
    free(f);
    b[0x48] = 'X';
    mk8_fix_crc(b, n);
    CHECK(!mk8_check(b, n, err, sizeof(err)));
    free(b);
}

/* ---------- crypto and the named game editors ---------- */

static void hex2(const char *h, u8 *out) { for (size_t i = 0; h[2 * i]; i++) sscanf(h + 2 * i, "%2hhx", &out[i]); }

static void test_aes(void)
{
    Aes128 a;
    u8 key[16], pt[16], ct[16], out[16], want[16];
    hex2("000102030405060708090a0b0c0d0e0f", key);
    hex2("00112233445566778899aabbccddeeff", pt);
    hex2("69c4e0d86a7b0430d8cdb78070b4c55a", want);
    aes128_init(&a, key);
    aes128_encrypt_block(&a, pt, ct);
    CHECK(!memcmp(ct, want, 16));
    aes128_decrypt_block(&a, ct, out);
    CHECK(!memcmp(out, pt, 16));
    /* RFC 4493 */
    u8 msg[64], mac[16];
    hex2("2b7e151628aed2a6abf7158809cf4f3c", key);
    hex2("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710", msg);
    const struct { size_t n; const char *mac; } V[] = {
        { 0, "bb1d6929e95937287fa37d129b756746" }, { 16, "070a16b46b4d4144f79bdd9dd04a287c" },
        { 40, "dfa66747de9ae63030ca32611497c827" }, { 64, "51f0bebf7e3b9d92fc49741779363cfe" },
    };
    for (size_t i = 0; i < 4; i++) {
        aes128_cmac(key, msg, V[i].n, mac);
        hex2(V[i].mac, want);
        CHECK(!memcmp(mac, want, 16));
    }
}

static u8 *load(const char *root, const char *name, size_t *n)
{
    char p[700];
    snprintf(p, sizeof(p), "%s/%s", root, name);
    FILE *f = fopen(p, "rb");
    *n = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc((size_t)sz);
    if (b && fread(b, 1, (size_t)sz, f) == (size_t)sz) *n = (size_t)sz;
    fclose(f);
    return b;
}

/* Sets field id in group g to v, applies it, and returns how many bytes changed. */
static int set_field(const GameMod *m, u8 *b, size_t n, int g, const char *id, s64 v)
{
    if (!b) return -1;
    u8 *before = malloc(n);
    memcpy(before, b, n);
    Field *f = NULL;
    int c = m->fields(b, n, g, &f);
    for (int i = 0; i < c; i++)
        if (!strcmp(f[i].id, id)) { f[i].value = v; f[i].changed = true; }
    m->apply(b, n, g, f, c);
    free(f);
    int d = 0;
    for (size_t i = 0; i < n; i++) d += before[i] != b[i];
    free(before);
    return d;
}

static s64 get_field(const GameMod *m, const u8 *b, size_t n, int g, const char *id)
{
    Field *f = NULL;
    int c = b ? m->fields(b, n, g, &f) : 0;
    s64 v = -999;
    for (int i = 0; i < c; i++) if (!strcmp(f[i].id, id)) v = f[i].value;
    free(f);
    return v;
}

/* Flips random bytes many times; fields and apply must never read or write out of bounds. */
static void fuzz(const GameMod *m, const u8 *src, size_t n, int rounds)
{
    if (!src || n < 2) return;
    u8 *b = malloc(n);
    char err[300];
    srand(7);
    for (int r = 0; r < rounds; r++) {
        memcpy(b, src, n);
        for (int k = 0; k < 20; k++) b[(size_t)rand() % n] = (u8)rand();
        size_t len = r % 3 == 0 ? (size_t)rand() % n : n;
        m->check(b, len, err, sizeof(err));
        for (int g = 0; g < m->groups; g++) {
            Field *f = NULL;
            int c = m->fields(b, len, g, &f);
            for (int i = 0; i < c; i++) { f[i].value = f[i].max; f[i].changed = true; }
            m->apply(b, len, g, f, c);
            free(f);
        }
    }
    free(b);
}

/* The id of the first field in group g whose label starts with label ("" if none), and its kind. */
static const char *id_of(const GameMod *m, const u8 *b, size_t n, int g, const char *label, FieldKind *kind)
{
    static char id[64];
    id[0] = 0;
    Field *f = NULL;
    int c = m->fields(b, n, g, &f);
    for (int i = 0; i < c; i++)
        if (!strncmp(f[i].label, label, strlen(label))) {
            snprintf(id, sizeof(id), "%s", f[i].id);
            if (kind) *kind = f[i].kind;
            break;
        }
    free(f);
    return id;
}

static int count_fields(const GameMod *m, const u8 *b, size_t n, int g)
{
    Field *f = NULL;
    int c = m->fields(b, n, g, &f);
    free(f);
    return c;
}

static void test_splat2_codec(const char *root)
{
    size_t n, pn = 0, n2 = 0, pn2 = 0;
    u8 *file = load(root, "splat2.dat", &n), *plain = NULL, *again = NULL, *plain2 = NULL;
    CHECK(file && n == 0x88D90);
    if (!file) return;
    CHECK(splat2_decode(file, n, &plain, &pn) == S2_OK && pn == 0x10 + 0x88D50);
    char err[300];
    CHECK(MOD_SPLAT2.check(plain, pn, err, sizeof(err)));
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 0, "0x25788") == 123456);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 0, "0x2B220") == 30);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 0, "0x25788", 9999999) > 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 0, "0x25788", 10000000) == 0); /* over the limit */
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 0, "0x2B220", 99) > 0 && le32(plain + 0x2B220) == 98);
    /* ability chunks: every ability by name; owned ones stay at 1 or more, new ones go in the first free slot */
    CHECK(count_fields(&MOD_SPLAT2, plain, pn, 1) == 14);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 1, "chunk:1") == 5 && get_field(&MOD_SPLAT2, plain, pn, 1, "chunk:0") == 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:1", 999) > 0 && le32(plain + 0x2504C) == 999);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:1", 0) == 0);      /* a chunk you have can't be emptied */
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:13", 1000) == 0);  /* over the limit */
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:4", 30) > 0 && le32(plain + 0x25048 + 24) == 4 && le32(plain + 0x25048 + 28) == 30);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 1, "chunk:4") == 30);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:0", 0) == 0);      /* 0 for one you don't have adds nothing */
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:14", 5) == 0 && set_field(&MOD_SPLAT2, plain, pn, 1, "chunk:-1", 5) == 0);
    {   /* Max all fills all 14, in slots without gaps */
        Field *cf = NULL;
        int cn = MOD_SPLAT2.fields(plain, pn, 1, &cf);
        for (int i = 0; i < cn; i++) { cf[i].value = cf[i].max; cf[i].changed = true; }
        MOD_SPLAT2.apply(plain, pn, 1, cf, cn);
        free(cf);
        int filled = 0;
        for (int i = 0; i < 0x40; i++) if (le32(plain + 0x25048 + 8 * i + 4)) filled = i + 1;
        CHECK(filled == 14);
        for (int a = 0; a < 14; a++) {
            char cid[24];
            snprintf(cid, sizeof(cid), "chunk:%d", a);
            CHECK(get_field(&MOD_SPLAT2, plain, pn, 1, cid) == 999);
        }
        CHECK(le32(plain + 0x25048 + 8 * 14) == 0xFFFFFFFFu && le32(plain + 0x25048 + 8 * 14 + 4) == 0);
    }
    /* Hero Mode */
    CHECK(count_fields(&MOD_SPLAT2, plain, pn, 3) == 2);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC4") == 1234 && get_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC8") == 7);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC4", 9999) > 0 && le32(plain + 0x3CBC4) == 9999);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC4", 10000) == 0 && set_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC8", 100) == 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 3, "0x3CBC8", 0) > 0 && le32(plain + 0x3CBC8) == 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 3, "0x25788", 5) == 0);   /* another group's value isn't written from here */
    /* food and drink tickets: 6 foods and 14 drinks, up to 99 */
    CHECK(count_fields(&MOD_SPLAT2, plain, pn, 2) == 20);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 2, "ticket:0:-1") == 5 && get_field(&MOD_SPLAT2, plain, pn, 2, "ticket:4:3") == 2);
    CHECK(get_field(&MOD_SPLAT2, plain, pn, 2, "ticket:6:-1") == 99 && get_field(&MOD_SPLAT2, plain, pn, 2, "ticket:1:-1") == 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:4:3", 99) > 0 && le32(plain + 0x25248 + 12 + 8) == 99);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:4:3", 100) == 0 && set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:0:-1", 0) == 0);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:1:-1", 7) > 0 && le32(plain + 0x25248 + 36) == 1 &&
          le32(plain + 0x25248 + 40) == 0xFFFFFFFFu && le32(plain + 0x25248 + 44) == 7);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:4:13", 3) > 0 && le32(plain + 0x25248 + 48) == 4 && le32(plain + 0x25248 + 52) == 13);
    CHECK(set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:7:-1", 3) == 0 && set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:4:-1", 3) == 0 &&
          set_field(&MOD_SPLAT2, plain, pn, 2, "ticket:0:2", 3) == 0);   /* not a real kind of ticket */
    u8 rnd[32];
    CHECK(plat_random(rnd, 32));
    CHECK(splat2_encode_checked(plain, pn, rnd, &again, &n2) == S2_OK && n2 == n);
    CHECK(splat2_decode(again, n2, &plain2, &pn2) == S2_OK && pn2 == pn && !memcmp(plain, plain2, pn));
    CHECK(get_field(&MOD_SPLAT2, plain2, pn2, 0, "0x25788") == 9999999);
    free(plain2);
    plain2 = NULL;
    again[0x5000] ^= 1; /* any changed byte must be caught by the signature */
    CHECK(splat2_decode(again, n2, &plain2, &pn2) == S2_BAD_MAC && !plain2);
    CHECK(splat2_decode(file, n - 1, &plain2, &pn2) == S2_BAD_SIZE);
    put32(file, 6);
    CHECK(splat2_decode(file, n, &plain2, &pn2) != S2_OK);
    CHECK(!MOD_SPLAT2.check(plain, 100, err, sizeof(err)));
    fuzz(&MOD_SPLAT2, plain, pn, 30);
    free(again);
    free(plain);
    free(file);
}

static void hexbytes(const char *h, u8 *out)
{
    for (size_t i = 0; h[2 * i]; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = (u8)v; }
}

static void test_aes256_murmur(void)
{
    /* FIPS-197 appendix C.3 */
    u8 key[32], pt[16], ct[16], want[16];
    for (int i = 0; i < 32; i++) key[i] = (u8)i;
    hexbytes("00112233445566778899aabbccddeeff", pt);
    hexbytes("8ea2b7ca516745bfeafc49904b496089", want);
    Aes256 a;
    aes256_init(&a, key);
    aes256_encrypt_block(&a, pt, ct);
    CHECK(!memcmp(ct, want, 16));
    /* NIST SP 800-38A F.5.5, CTR-AES256, all four blocks (checks the counter step too) */
    u8 k2[32], ctr[16], p4[64], c4[64], w4[64];
    hexbytes("603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", k2);
    hexbytes("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", ctr);
    hexbytes("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51"
             "30c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710", p4);
    hexbytes("601ec313775789a5b7a7f504bbf3d228f443e3ca4d62b59aca84e990cacaf5c5"
             "2b0930daa23de94ce87017ba2d84988ddfc9c58db67aada613c2dd08457941a6", w4);
    aes256_ctr(k2, ctr, p4, c4, 64);
    CHECK(!memcmp(c4, w4, 64));
    aes256_ctr(k2, ctr, p4, c4, 37); /* a partial last block */
    CHECK(!memcmp(c4, w4, 37));
    u8 ff[16];
    memset(ff, 0xFF, 16); /* the counter wraps around without going out of bounds */
    aes256_ctr(k2, ff, p4, c4, 64);
    CHECK(murmur3_32("", 0, 1) == 0x514E28B7u && murmur3_32("", 0, 0xFFFFFFFFu) == 0x81F16F39u);
    CHECK(murmur3_32("Hello, world!", 13, 0x9747B28Cu) == 0x24884CBAu && murmur3_32("aaaa", 4, 0x9747B28Cu) == 0x5A97808Au);
    CHECK(murmur3_32("abc", 3, 0) == 0xB3DD93FAu);
}

static bool s3_table_load(const char *root, u32 t[S3_TABLE_N])
{
    size_t n;
    u8 *b = load(root, "s3_table.bin", &n);
    bool ok = b && n == 4 * S3_TABLE_N;
    for (int i = 0; ok && i < S3_TABLE_N; i++) t[i] = le32(b + 4 * i);
    free(b);
    return ok;
}

static s64 s3_field(S3Work *w, int g, const char *id)
{
    return get_field(&MOD_SPLAT3, (const u8 *)w, sizeof(*w), g, id);
}

static int s3_set_field(S3Work *w, int g, const char *id, s64 v)
{
    return set_field(&MOD_SPLAT3, (u8 *)w, sizeof(*w), g, id, v);
}

static void test_splat3(const char *root)
{
    u32 t[S3_TABLE_N], bad[S3_TABLE_N], got[S3_TABLE_N];
    CHECK(s3_table_load(root, t));
    size_t n, pn = 0, n2 = 0, pn2 = 0;
    u8 *file = load(root, "splat3.dat", &n), *plain = NULL, *again = NULL, *plain2 = NULL;
    CHECK(file && n > 17);
    if (!file) return;
    CHECK(splat3_decode(t, file, n, &plain, &pn) == S3_OK && pn == n - 8);
    CHECK(splat3_version(plain) == 0x000C0001u);
    char err[300];
    S3Work w = { plain, pn, NULL, 0 };
    CHECK(MOD_SPLAT3.check((const u8 *)&w, sizeof(w), err, sizeof(err)));
    CHECK(!MOD_SPLAT3.check((const u8 *)&w, sizeof(w) - 1, err, sizeof(err)));
    CHECK(s3_field(&w, 0, "Money") == 1234567 && s3_field(&w, 0, "Shell") == 12 && s3_field(&w, 0, "PlayerRank") == 42);
    CHECK(s3_field(&w, 1, "JemNumInner") == 250 && s3_field(&w, 1, "CoinLockerKeyNumInner") == 4);
    CHECK(s3_set_field(&w, 0, "Money", 10000000) == 0);       /* over the limit */
    CHECK(s3_set_field(&w, 0, "PlayerRank", 0) == 0);         /* level starts at 1 */
    CHECK(s3_set_field(&w, 0, "Shell", 999) > 0 && w.pn == pn + 2); /* fixint grows to 3 bytes */
    CHECK(s3_set_field(&w, 0, "PlayerRank", 999) > 0);
    CHECK(s3_set_field(&w, 1, "CoinLockerKeyNumInner", 99) > 0);
    CHECK(s3_field(&w, 0, "Shell") == 999 && s3_field(&w, 0, "PlayerRank") == 999 && s3_field(&w, 0, "Money") == 1234567);
    const char *pr[] = { "PlayerRank" }, *sh[] = { "Shell" }, *ofs[] = { "Options", "Offset" }, *nm[] = { "UserName" };
    s64 v;
    CHECK(splat3_get(w.plain, w.pn, pr, 1, &v) && v == 998);
    CHECK(splat3_get(w.plain, w.pn, ofs, 2, &v) && v == -5);
    CHECK(!splat3_get(w.plain, w.pn, nm, 1, &v));             /* a string is not a number */
    CHECK(splat3_set(&w, sh, 1, 3) && splat3_get(w.plain, w.pn, sh, 1, &v) && v == 3); /* shrinks again */
    CHECK(splat3_set(&w, sh, 1, 999));
    CHECK(splat3_set(&w, ofs, 2, -70000) && splat3_get(w.plain, w.pn, ofs, 2, &v) && v == -70000);
    CHECK(splat3_set(&w, ofs, 2, -5));
    CHECK(splat3_parse(w.plain, w.pn));
    CHECK(splat3_encode_checked(t, 0xCAFEF00Du, w.plain, w.pn, &again, &n2) == S3_OK && n2 == w.pn + 8 && le32(again) == 0xCAFEF00Du);
    CHECK(splat3_decode(t, again, n2, &plain2, &pn2) == S3_OK && pn2 == w.pn && !memcmp(plain2, w.plain, pn2));
    free(plain2);
    plain2 = NULL;
    for (size_t at = 0; at < n2; at += 37) { /* any changed byte, header or body, is caught */
        again[at] ^= 0x10;
        CHECK(splat3_decode(t, again, n2, &plain2, &pn2) != S3_OK && !plain2);
        again[at] ^= 0x10;
    }
    CHECK(splat3_decode(t, again, n2 - 1, &plain2, &pn2) != S3_OK && !plain2);
    CHECK(splat3_decode(t, again, 16, &plain2, &pn2) == S3_SHORT);
    CHECK(splat3_decode(t, again, 0, &plain2, &pn2) == S3_SHORT);
    memcpy(bad, t, sizeof(bad));
    for (int i = 0; i < S3_TABLE_N; i++) bad[i] ^= 1;          /* a wrong table never decodes */
    CHECK(splat3_decode(bad, file, n, &plain2, &pn2) == S3_BAD_CHECK && !plain2);
    CHECK(splat3_encode_checked(t, 1, (const u8 *)"MS\0\4\0\0\0\1", 8, &plain2, &pn2) != S3_OK && !plain2); /* no roots */
    CHECK(splat3_parse((const u8 *)"MS\0\4\0\0\0\1\x80\x80\x80", 11));   /* any number of roots, like Kalamar */
    CHECK(!splat3_parse((const u8 *)"MS\0\4\0\0\0\1\x80\x81", 10));     /* a cut-off root */
    CHECK(splat3_parse((const u8 *)"MS\0\4\0\0\0\1\x80\x80", 10));
    CHECK(!splat3_parse((const u8 *)"MS\0\4\0\0\0\1\x81\x01", 10));
    CHECK(!splat3_parse((const u8 *)"MS\0\4\0\0\0\1\xdf\xff\xff\xff\xff\x80", 14)); /* huge map count */
    {   /* deep nesting stops at the depth limit, no stack overflow */
        u8 deep[4096];
        memcpy(deep, "MS\0\4\0\0\0\1", 8);
        for (size_t i = 8; i < sizeof(deep); i++) deep[i] = 0x91;
        CHECK(!splat3_parse(deep, sizeof(deep)));
    }
    free(again);

    /* the same field in both roots is never edited, since the right one isn't known */
    u8 *dup = load(root, "splat3_dup.dat", &n2), *dp = NULL;
    const char *mo[] = { "Money" };
    CHECK(dup && splat3_decode(t, dup, n2, &dp, &pn2) == S3_OK);
    S3Work dw = { dp, pn2, NULL, 0 };
    CHECK(dp && !splat3_get(dp, pn2, mo, 1, &v) && !splat3_set(&dw, mo, 1, 5) && s3_field(&dw, 0, "Money") == -999);
    CHECK(s3_field(&dw, 0, "Shell") == 12);
    free(dw.plain);
    free(dup);

    /* random damage to the plaintext: the editor must stay in bounds */
    srand(11);
    for (int r = 0; r < 400; r++) {
        S3Work fw = { malloc(w.pn), w.pn, NULL, 0 };
        if (!fw.plain) break;
        memcpy(fw.plain, w.plain, w.pn);
        for (int k = 0; k < 1 + r % 6; k++) fw.plain[(size_t)rand() % fw.pn] = (u8)rand();
        if (r % 4 == 0) fw.pn = (size_t)rand() % fw.pn;
        MOD_SPLAT3.check((const u8 *)&fw, sizeof(fw), err, sizeof(err));
        for (int g = 0; g < 2; g++) {
            Field *f = NULL;
            int c = MOD_SPLAT3.fields((const u8 *)&fw, sizeof(fw), g, &f);
            for (int i = 0; i < c; i++) { f[i].value = f[i].max; f[i].changed = true; }
            MOD_SPLAT3.apply((u8 *)&fw, sizeof(fw), g, f, c);
            free(f);
        }
        free(fw.plain);
    }
    free(w.plain);
    free(file);

    /* the key table read from a made-up main file */
    static const char *const ok_mains[] = { "s3_main.nso", "s3_main_raw.nso" };
    for (int k = 0; k < 2; k++) {
        u8 *m = load(root, ok_mains[k], &n);
        memset(got, 0, sizeof(got));
        CHECK(m && splat3_table_from_main(m, n, got, err, sizeof(err)) && !memcmp(got, t, sizeof(got)));
        if (m && k == 0) {
            for (size_t cut = 0; cut < n; cut += 7) { /* a cut file fails, or still gives the right table */
                memset(got, 0, sizeof(got));
                CHECK(!splat3_table_from_main(m, cut, got, err, sizeof(err)) || !memcmp(got, t, sizeof(got)));
            }
            u8 *c = malloc(n);
            for (int r = 0; c && r < 300; r++) { /* damaged files: no crash or out-of-bounds read */
                memcpy(c, m, n);
                for (int j = 0; j < 1 + r % 4; j++) c[(size_t)rand() % n] = (u8)rand();
                (void)splat3_table_from_main(c, n, got, err, sizeof(err)); /* a wrong table is caught later by the save checksum */
            }
            free(c);
        }
        free(m);
    }
    u8 *m2 = load(root, "s3_main_two.nso", &n);
    CHECK(m2 && !splat3_table_from_main(m2, n, got, err, sizeof(err)) && strstr(err, "more than one"));
    free(m2);
    m2 = load(root, "s3_main_none.nso", &n);
    CHECK(m2 && !splat3_table_from_main(m2, n, got, err, sizeof(err)) && strstr(err, "wasn't found"));
    free(m2);
    CHECK(!splat3_table_from_main((const u8 *)"NSO0", 4, got, err, sizeof(err)));
    CHECK(!splat3_table_from_main(NULL, 0, got, err, sizeof(err)));

    /* the same from main as laid out in a running game's memory (made from the uncompressed file) */
    u8 *raw = load(root, "s3_main_raw.nso", &n);
    CHECK(raw != NULL);
    if (raw) {
        u32 fo[3], off[3], sz[3];
        for (int k = 0; k < 3; k++) { fo[k] = le32(raw + 0x10 + 0x10 * k); off[k] = le32(raw + 0x14 + 0x10 * k); sz[k] = le32(raw + 0x18 + 0x10 * k); }
        size_t in = (size_t)off[2] + sz[2];
        u8 *img = calloc(1, in);
        for (int k = 0; img && k < 3; k++) memcpy(img + off[k], raw + fo[k], sz[k]);
        memset(got, 0, sizeof(got));
        CHECK(img && splat3_table_from_image(img, in, off, sz, got, err, sizeof(err)) && !memcmp(got, t, sizeof(got)));
        char *ab = malloc(9000);
        CHECK(ab && img && splat3_abilities_from_image(img, in, off, sz, ab, 9000, err, sizeof(err)) &&
              !strncmp(ab, "None = -1 , MainInk_Save = 0", 28));
        CHECK(!img || !splat3_abilities_from_image(img, in, off, sz, ab, 20, err, sizeof(err)));   /* too small */
        /* bad layouts: segments outside the image, out of order, empty */
        u32 o2[3] = { off[0], off[1], off[2] }, s2[3] = { sz[0], sz[1], sz[2] };
        s2[2] = sz[2] + 1;
        CHECK(!splat3_table_from_image(img, in, o2, s2, got, err, sizeof(err)));
        s2[2] = sz[2]; o2[1] = off[2]; o2[2] = off[1];
        CHECK(!splat3_table_from_image(img, in, o2, s2, got, err, sizeof(err)));
        o2[1] = off[1]; o2[2] = off[2]; s2[0] = 0;
        CHECK(!splat3_table_from_image(img, in, o2, s2, got, err, sizeof(err)));
        CHECK(!splat3_table_from_image(NULL, in, off, sz, got, err, sizeof(err)));
        CHECK(!splat3_table_from_image(img, 0, off, sz, got, err, sizeof(err)));
        u8 *c = img ? malloc(in) : NULL;
        for (int r = 0; c && r < 300; r++) {   /* damaged memory: no crash or out-of-bounds read */
            memcpy(c, img, in);
            for (int j = 0; j < 1 + r % 4; j++) c[(size_t)rand() % in] = (u8)rand();
            (void)splat3_table_from_image(c, in, off, sz, got, err, sizeof(err));
            (void)splat3_abilities_from_image(c, in, off, sz, ab, 9000, err, sizeof(err));
        }
        free(c);
        free(ab);
        free(img);
        free(raw);
    }
}

/* The CRC-32 at the end of an Origami King save, as 8 lowercase hex digits. */
static bool pmok_crc_ok(const u8 *b, size_t n)
{
    char want[9];
    if (!b || n < 9) return false;
    snprintf(want, sizeof(want), "%08x", (unsigned)crc32_calc(b, n - 8));
    return !memcmp(b + n - 8, want, 8);
}

static int unlock_all(const GameMod *m, u8 *b, size_t n)
{
    int missed = 0;
    for (int g = 0; g < m->groups; g++) {
        Field *f = NULL;
        int c = m->fields(b, n, g, &f);
        if (c > 0 && field_bulk(f, c) > 0) missed += game_apply(m, b, n, g, f, c);
        free(f);
    }
    return missed;
}

static int apply_one(const GameMod *m, u8 *b, size_t n, int g, const char *id, s64 v)
{
    Field *f = NULL;
    int c = b ? m->fields(b, n, g, &f) : 0, hit = 0;
    for (int i = 0; i < c; i++) if (!strcmp(f[i].id, id)) { f[i].value = v; f[i].changed = true; hit++; }
    int missed = hit ? game_apply(m, b, n, g, f, c) : -5;
    free(f);
    return missed;
}

/* Opens a save through its editor's work copy, or NULL. */
static u8 *open_work(const GameMod *m, const u8 *b, size_t n, size_t *wn)
{
    char err[200];
    u8 *w = NULL;
    return b && game_open(m, b, n, &w, wn, err, sizeof(err)) ? w : NULL;
}

/* Builds the file from a work copy; NULL if it fails. */
static u8 *build_work(const GameMod *m, u8 *w, size_t wn, size_t *on)
{
    char err[200];
    u8 *o = NULL;
    return w && game_build(m, w, wn, &o, on, err, sizeof(err)) ? o : NULL;
}

/* Line k (from 1) of a CR LF text file, copied into out. */
static bool text_line(const u8 *b, size_t n, int k, char *out, size_t outsz)
{
    size_t p = 0;
    for (int i = 1; i < k; i++) {
        const u8 *e = b && p < n ? memmem(b + p, n - p, "\r\n", 2) : NULL;
        if (!e) return false;
        p = (size_t)(e - b) + 2;
    }
    const u8 *e = p <= n ? memmem(b + p, n - p, "\r\n", 2) : NULL;
    size_t l = (e ? (size_t)(e - b) : n) - p;
    if (l >= outsz) return false;
    memcpy(out, b + p, l);
    out[l] = 0;
    return true;
}

static void test_undertale(const char *root)
{
    char err[200], t[64];
    size_t n, wn, on;
    const GameMod *m = &MOD_UNDERTALE;
    u8 *b = load(root, "undertale0", &n);
    CHECK(b && m->check(b, n, err, sizeof(err)));
    u8 *w = open_work(m, b, n, &wn);
    u8 *o = build_work(m, w, wn, &on);
    CHECK(o && on == n && !memcmp(o, b, n));   /* unedited: the same bytes */
    free(o);
    CHECK(get_field(m, w, wn, 0, "L2") == 4 && get_field(m, w, wn, 0, "L11") == 79);
    CHECK(apply_one(m, w, wn, 0, "L11", 9999) == 0 && apply_one(m, w, wn, 0, "L10", 5) == 0);
    CHECK(apply_one(m, w, wn, 0, "L2", 21) == 1);            /* LV stops at 20 */
    CHECK(apply_one(m, w, wn, 2, "G29", 8) == 0);            /* Real Knife: AT 99 too */
    CHECK(apply_one(m, w, wn, 1, "L13", 64) == 0 && apply_one(m, w, wn, 1, "L13", 65) == 1);
    o = build_work(m, w, wn, &on);
    CHECK(o && on == n + 2);   /* 79 to 9999 (+2), 100 to 5 (-1), AT 3 to 99 (+1), item 1 to 64 (+1), 13 to 52 (0) */
    CHECK(o && text_line(o, on, 11, t, sizeof(t)) && !strcmp(t, "9999 "));
    CHECK(o && text_line(o, on, 10, t, sizeof(t)) && !strcmp(t, "5 "));
    CHECK(o && text_line(o, on, 29, t, sizeof(t)) && !strcmp(t, "52 "));
    CHECK(o && text_line(o, on, 6, t, sizeof(t)) && !strcmp(t, "99 "));
    CHECK(o && text_line(o, on, 13, t, sizeof(t)) && !strcmp(t, "64 "));
    CHECK(o && text_line(o, on, 549, t, sizeof(t)) && !strcmp(t, "2.41612e+006 "));   /* decimals untouched */
    CHECK(o && text_line(o, on, 1, t, sizeof(t)) && !strcmp(t, "Frisk"));
    /* only the edited lines changed */
    int diff = 0;
    for (int k = 1; k <= 549; k++) {
        char a[64], c[64];
        if (!text_line(b, n, k, a, sizeof(a)) || !text_line(o, on, k, c, sizeof(c))) { diff = -1000; break; }
        diff += strcmp(a, c) != 0;
    }
    CHECK(diff == 5);
    free(w);
    w = open_work(m, o, on, &wn);
    CHECK(w && get_field(m, w, wn, 2, "G29") == 8 && get_field(m, w, wn, 2, "L6") == 99);
    /* weapon and its AT edited together: the typed AT wins */
    Field *f = NULL;
    int c = w ? m->fields(w, wn, 2, &f) : 0;
    for (int i = 0; i < c; i++) {
        if (!strcmp(f[i].id, "G29")) { f[i].value = 0; f[i].changed = true; }
        if (!strcmp(f[i].id, "L6")) { f[i].value = 50; f[i].changed = true; }
    }
    CHECK(c == 4 && f[0].choices && game_apply(m, w, wn, 2, f, c) == 0);
    free(f);
    CHECK(get_field(m, w, wn, 2, "L6") == 50 && get_field(m, w, wn, 2, "G29") == 0);
    CHECK(unlock_all(m, w, wn) == 0 && get_field(m, w, wn, 0, "L2") == 20 && get_field(m, w, wn, 0, "L11") == 9999 &&
          get_field(m, w, wn, 0, "L36") == 13);              /* fun isn't touched by Unlock all */
    free(w);
    free(o);
    free(b);

    /* written without the trailing spaces, ending in CR LF: kept that way */
    b = load(root, "undertale_nospace", &n);
    w = open_work(m, b, n, &wn);
    CHECK(w && apply_one(m, w, wn, 0, "L11", 123) == 0);
    o = build_work(m, w, wn, &on);
    CHECK(o && on == n + 1 && text_line(o, on, 11, t, sizeof(t)) && !strcmp(t, "123") && o[on - 1] == '\n');
    free(w);
    free(o);

    /* bad files */
    CHECK(!m->check(b, 500, err, sizeof(err)));
    u8 *x = b ? malloc(n) : NULL;
    if (x) {
        memcpy(x, b, n);
        x[20] = '\n';                                       /* a lone LF */
        CHECK(!m->check(x, n, err, sizeof(err)));
        memcpy(x, b, n);
        memcpy(x + 7, "xx", 2);                             /* LV line isn't a number */
        CHECK(!m->check(x, n, err, sizeof(err)));
        /* a broken work copy doesn't build */
        w = open_work(m, b, n, &wn);
        if (w) { w[wn / 2] = 'Z'; w[wn / 2 + 1] = '9'; }
        size_t on2;
        u8 *o2 = build_work(m, w, wn, &on2);
        CHECK(w && !o2);
        free(o2);
        free(w);
    }
    free(x);
    free(b);

    /* real saves from NX_Saves, if they're here: open and build back byte for byte */
    static const char *const REAL[] = { "/tmp/samp/ut/file0", "/tmp/samp/ut/file9", "/tmp/samp/ut_Pacifist47TheEpilogue/file0",
        "/tmp/samp/ut_Pacifist47TheEpilogue/file8", "/tmp/samp/ut_SecretHackersEnding/file0" };
    for (size_t i = 0; i < sizeof(REAL) / sizeof(*REAL); i++) {
        u8 *r = load_file(REAL[i], &n);
        if (!r) continue;
        w = open_work(m, r, n, &wn);
        o = build_work(m, w, wn, &on);
        CHECK(o && on == n && !memcmp(o, r, n));
        free(o); free(w); free(r);
    }

    CHECK(game_kind(0x010080B00AD66000ull, "Undertale") == GAME_UNDERTALE && game_has_collectables(GAME_UNDERTALE));
}

static void test_acnh(const char *root)
{
    char err[200];
    size_t n, wn, on;
    const GameMod *m = &MOD_ACNH;
    /* Murmur3 x86_32 of "abcd", seed 0 (the cipher is checked against tests/acnh_ref.py and real saves) */
    CHECK(acnh_murmur3((const u8 *)"abcd", 4) == 0x43ED676Au);
    static const char *const FX[] = { "acnh20.bin", "acnh30.bin" };
    for (int v = 0; v < 2; v++) {
        u8 *b = load(root, FX[v], &n);
        CHECK(b && m->check(b, n, err, sizeof(err)));
        u8 *w = b ? open_work(m, b, n, &wn) : NULL;
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n - ACNH_HDR && !memcmp(o, b + ACNH_HDR, on));   /* unedited: the same bytes */
        free(o);
        Field *f = NULL;
        int c = w ? m->fields(w, wn, 0, &f) : 0;
        CHECK(c == 6 && f && f[0].kind == FIELD_TEXT && !strcmp(f[0].text, "Greg") && !strcmp(f[1].text, v ? "3.0" : "2.0"));
        free(f);
        CHECK(get_field(m, w, wn, 0, "wallet") == 1234 && get_field(m, w, wn, 0, "bank") == 56789 &&
              get_field(m, w, wn, 0, "miles") == 4321 && get_field(m, w, wn, 0, "miles_total") == 99999);
        CHECK(get_field(m, w, wn, 1, "r006") == 1 && get_field(m, w, wn, 1, "r00A") == 0);
        CHECK(get_field(m, w, wn, 1, "r1CA") == -999);   /* construction kits aren't listed */
        CHECK(apply_one(m, w, wn, 0, "wallet", 100000) == 1);   /* over 99,999 */
        CHECK(apply_one(m, w, wn, 0, "wallet", 54321) == 0 && apply_one(m, w, wn, 1, "r00A", 1) == 0 &&
              apply_one(m, w, wn, 1, "r006", 0) == 0);
        o = build_work(m, w, wn, &on);
        if (o) {
            char name[64];
            snprintf(name, sizeof(name), "%s/acnh_edited%d.dat", root, v ? 30 : 20);
            FILE *fo = fopen(name, "wb");
            CHECK(fo && fwrite(o, 1, on, fo) == on);
            if (fo) fclose(fo);
            /* reopens with the header, with the new values */
            u8 *both = malloc(ACNH_HDR + on);
            memcpy(both, b, ACNH_HDR);
            memcpy(both + ACNH_HDR, o, on);
            CHECK(m->check(both, ACNH_HDR + on, err, sizeof(err)));
            u8 *w2 = open_work(m, both, ACNH_HDR + on, &wn);
            CHECK(get_field(m, w2, wn, 0, "wallet") == 54321 && get_field(m, w2, wn, 1, "r00A") == 1 &&
                  get_field(m, w2, wn, 1, "r006") == 0);
            /* Unlock all: money to the top, every recipe of this version, total miles left alone */
            CHECK(unlock_all(m, w2, wn) == 0 && get_field(m, w2, wn, 0, "wallet") == 99999 &&
                  get_field(m, w2, wn, 0, "bank") == 999999999 && get_field(m, w2, wn, 0, "miles") == 9999999 &&
                  get_field(m, w2, wn, 0, "miles_total") == 99999 && get_field(m, w2, wn, 1, "r430") == 1);
            u8 *o2 = build_work(m, w2, wn, &on);
            if (o2) {
                snprintf(name, sizeof(name), "%s/acnh_unlocked%d.dat", root, v ? 30 : 20);
                fo = fopen(name, "wb");
                CHECK(fo && fwrite(o2, 1, on, fo) == on);
                if (fo) fclose(fo);
            }
            free(o2); free(w2); free(both);
        }
        CHECK(o != NULL);
        free(o); free(w); free(b);
    }
    /* bad files */
    u8 *b = load(root, "acnh_badhash.bin", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)) && strstr(err, "checks"));
    CHECK(b && !m->check(b, n - 16, err, sizeof(err)) && strstr(err, "bytes"));
    CHECK(b && !m->check(b, 100, err, sizeof(err)));
    free(b);
    b = load(root, "acnh_badver.bin", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)) && strstr(err, "version"));
    free(b);

    /* real saves from NX_Saves (versions 1.2, 1.5 and 1.6), if they're here: valid, unedited round trip
     * byte for byte, and an edit keeps them valid */
    static const char *const REAL[] = { "/tmp/acx/c1", "/tmp/acx/c2", "/tmp/acx/c3" };
    for (size_t i = 0; i < sizeof(REAL) / sizeof(*REAL); i++) {
        u8 *r = load_file(REAL[i], &n);
        if (!r) continue;
        CHECK(m->check(r, n, err, sizeof(err)));
        u8 *w = open_work(m, r, n, &wn);
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n - ACNH_HDR && !memcmp(o, r + ACNH_HDR, on));
        free(o);
        CHECK(unlock_all(m, w, wn) == 0);
        o = build_work(m, w, wn, &on);
        if (o) {
            memcpy(r + ACNH_HDR, o, on);
            CHECK(m->check(r, n, err, sizeof(err)));
        }
        free(o); free(w); free(r);
    }
    CHECK(game_kind(0x01006F8002326000ull, "Animal Crossing") == GAME_ACNH && game_has_collectables(GAME_ACNH));
}

static void write_out(const char *root, const char *name, const u8 *b, size_t n)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    FILE *fo = fopen(path, "wb");
    CHECK(fo && fwrite(b, 1, n, fo) == n);
    if (fo) fclose(fo);
}

static void test_hk(const char *root)
{
    char err[200], name[64];
    size_t n, wn, on;
    const GameMod *m = &MOD_HK;
    static const char *const KINDS[] = { "plain", "bom", "enc" };
    for (int k = 0; k < 3; k++) {
        snprintf(name, sizeof(name), "hk_%s.dat", KINDS[k]);
        u8 *b = load(root, name, &n);
        CHECK(b && m->check(b, n, err, sizeof(err)));
        u8 *w = b ? open_work(m, b, n, &wn) : NULL;
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n && !memcmp(o, b, n));   /* unedited: the same bytes, BOM and trailing spaces too */
        free(o);
        CHECK(get_field(m, w, wn, 0, "geo") == 1234 && get_field(m, w, wn, 0, "maxHealthBase") == 5 &&
              get_field(m, w, wn, 0, "MPReserveMax") == 1 && get_field(m, w, wn, 1, "fireballLevel") == 1 &&
              get_field(m, w, wn, 1, "hasDash") == 1 && get_field(m, w, wn, 1, "hasShadowDash") == 0 &&
              get_field(m, w, wn, 2, "gotCharm_2") == 1 && get_field(m, w, wn, 2, "gotCharm_36") == 0);
        CHECK(count_fields(m, w, wn, 0) == 13 && count_fields(m, w, wn, 1) == 18 && count_fields(m, w, wn, 2) == 40);
        CHECK(apply_one(m, w, wn, 0, "maxHealthBase", 10) == 1);   /* over 9 */
        CHECK(apply_one(m, w, wn, 0, "geo", 54321) == 0 && apply_one(m, w, wn, 0, "maxHealthBase", 7) == 0 &&
              apply_one(m, w, wn, 0, "MPReserveMax", 2) == 0 && apply_one(m, w, wn, 0, "nailSmithUpgrades", 2) == 0);
        CHECK(apply_one(m, w, wn, 1, "hasShadowDash", 1) == 0);
        CHECK(apply_one(m, w, wn, 1, "hasDash", 0) == 1);          /* Shade Cloak keeps the Mothwing Cloak */
        CHECK(apply_one(m, w, wn, 2, "gotCharm_36", 1) == 0 && apply_one(m, w, wn, 2, "gotCharm_1", 0) == 0);
        CHECK(apply_one(m, w, wn, 2, "gotCharm_2", 0) == 1);       /* equipped: left as it is */
        o = build_work(m, w, wn, &on);
        CHECK(o != NULL);
        if (o) {
            snprintf(name, sizeof(name), "hk_edited_%s.dat", KINDS[k]);
            write_out(root, name, o, on);
            CHECK(m->check(o, on, err, sizeof(err)));
            u8 *w2 = open_work(m, o, on, &wn);
            CHECK(get_field(m, w2, wn, 0, "geo") == 54321 && get_field(m, w2, wn, 2, "gotCharm_36") == 1);
            if (k == 2) {
                CHECK(unlock_all(m, w2, wn) == 0 && get_field(m, w2, wn, 0, "geo") == 999999 &&
                      get_field(m, w2, wn, 2, "gotCharm_40") == 1);
                size_t on2;
                u8 *o2 = build_work(m, w2, wn, &on2);
                CHECK(o2 != NULL);
                if (o2) write_out(root, "hk_unlocked_enc.dat", o2, on2);
                free(o2);
            }
            free(w2);
        }
        if (k == 0) fuzz(m, b, n, 2000);
        free(o); free(w); free(b);
    }
    /* bad files */
    u8 *b = load(root, "hk_badpad.dat", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)));
    CHECK(b && !m->check(b, n - 1, err, sizeof(err)) && strstr(err, "decrypted"));   /* length doesn't match */
    free(b);
    b = load(root, "hk_notsave.dat", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)) && strstr(err, "playerData"));
    free(b);
    b = load(root, "hk_enc.dat", &n);
    if (b) {   /* a length written the long way, which the game never does */
        u8 *x = malloc(n + 1);
        memcpy(x, b, 22);
        size_t len = 0, p = 22;
        int sh = 0;
        while (b[p] & 0x80) { len |= (size_t)(b[p] & 0x7F) << sh; sh += 7; p++; }
        len |= (size_t)b[p] << sh;
        CHECK(len < (1u << 14) * 128);
        memcpy(x + 22, b + 22, p - 22);
        x[p] = (u8)(b[p] | 0x80);
        x[p + 1] = 0;
        memcpy(x + p + 2, b + p + 1, n - p - 1);
        CHECK(!m->check(x, n + 1, err, sizeof(err)));
        free(x);
    }
    free(b);

    /* real saves from NX_Saves (plain 1.4.2.4 and encrypted 1.4.3.2), if they're here: unedited round
     * trip byte for byte, and Max all keeps them readable */
    static const char *const REAL[] = {
        "/tmp/samphk/HollowKnight119percentclearESP0100633007D48000002/user1.dat",
        "/tmp/samphk/HollowKnight105PercentPreDLCESP0100633007D48000001/user2.dat",
        "/tmp/samphk/HollowKnight105PercentPreDLCESP0100633007D48000001/user1_1.4.3.2.dat",
    };
    for (size_t i = 0; i < sizeof(REAL) / sizeof(*REAL); i++) {
        u8 *r = load_file(REAL[i], &n);
        if (!r) continue;
        CHECK(m->check(r, n, err, sizeof(err)));
        u8 *w = open_work(m, r, n, &wn);
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n && !memcmp(o, r, n));
        free(o);
        CHECK(unlock_all(m, w, wn) >= 0);
        o = build_work(m, w, wn, &on);
        CHECK(o && m->check(o, on, err, sizeof(err)));
        free(o); free(w); free(r);
    }
    CHECK(game_kind(0x0100633007D48000ull, "Hollow Knight") == GAME_HK && game_has_collectables(GAME_HK));
}

static void test_pkmn(const char *root)
{
    char err[200], name[64];
    size_t n, wn, on;
    const GameMod *m = &MOD_PKMN;

    /* SHA-256 against FIPS 180-4's examples, fed in odd pieces */
    {
        static const char *const IN[] = { "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" };
        static const char *const OUT[] = { "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                                           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" };
        for (int i = 0; i < 2; i++) {
            Sha256 s;
            u8 h[32];
            char hex[65];
            sha256_init(&s);
            size_t len = strlen(IN[i]);
            for (size_t o = 0; o < len; o += 3) sha256_update(&s, IN[i] + o, len - o < 3 ? len - o : 3);
            sha256_final(&s, h);
            for (int j = 0; j < 32; j++) snprintf(hex + 2 * j, 3, "%02x", h[j]);
            CHECK(!strcmp(hex, OUT[i]));
        }
    }

    static const struct { const char *file, *id; s64 v; int count; } G[] = {
        { "pk_swsh.main", "swsh_money", 123456, 3 }, { "pk_sv.main", "sv_money", 2000, 3 }, { "pk_la.main", "la_money", 3000, 1 },
    };
    for (int k = 0; k < 3; k++) {
        u8 *b = load(root, G[k].file, &n);
        CHECK(b && m->check(b, n, err, sizeof(err)));
        u8 *w = b ? open_work(m, b, n, &wn) : NULL;
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n && !memcmp(o, b, n));
        free(o);
        CHECK(count_fields(m, w, wn, 0) == G[k].count && get_field(m, w, wn, 0, G[k].id) == G[k].v);
        CHECK(apply_one(m, w, wn, 0, G[k].id, 10000000) == 1);   /* over the most the game allows */
        CHECK(apply_one(m, w, wn, 0, G[k].id, 765432) == 0);
        if (k == 0) {
            CHECK(get_field(m, w, wn, 0, "swsh_bp") == 77 && get_field(m, w, wn, 0, "swsh_watts") == 4321);
            CHECK(apply_one(m, w, wn, 0, "swsh_bp", 10000) == 1 && apply_one(m, w, wn, 0, "swsh_bp", 1234) == 0);
        }
        if (k == 1) {
            CHECK(get_field(m, w, wn, 0, "sv_lp") == 150 && get_field(m, w, wn, 0, "sv_bbp") == 30);
            CHECK(apply_one(m, w, wn, 0, "sv_lp", 98765) == 0);
        }
        o = build_work(m, w, wn, &on);
        CHECK(o && on == n);
        if (o) {
            snprintf(name, sizeof(name), "pk_edited_%d.main", k);
            write_out(root, name, o, on);
            CHECK(m->check(o, on, err, sizeof(err)));
            u8 *w2 = open_work(m, o, on, &wn);
            CHECK(get_field(m, w2, wn, 0, G[k].id) == 765432);
            CHECK(unlock_all(m, w2, wn) == 0 && get_field(m, w2, wn, 0, G[k].id) == 9999999);
            if (k == 1) CHECK(get_field(m, w2, wn, 0, "sv_lp") == 98765);   /* not part of Max all */
            size_t on2;
            u8 *o2 = build_work(m, w2, wn, &on2);
            CHECK(o2 && m->check(o2, on2, err, sizeof(err)));
            if (o2) {
                snprintf(name, sizeof(name), "pk_unlocked_%d.main", k);
                write_out(root, name, o2, on2);
            }
            free(o2); free(w2);
        }
        free(o); free(w);
        if (k == 1 && b) {   /* random damage with a good hash, so it reaches the block reader */
            u8 *c = malloc(n);
            srand(11);
            for (int r = 0; r < 3000; r++) {
                memcpy(c, b, n);
                for (int j = 0; j < 1 + r % 4; j++) c[(size_t)rand() % (n - 32)] = (u8)rand();
                size_t len = r % 5 == 0 ? 33 + (size_t)rand() % (n - 33) : n;
                pkmn_fix_hash(c, len);
                u8 *cw = NULL;
                size_t cwn = 0;
                if (game_open(m, c, len, &cw, &cwn, err, sizeof(err))) {
                    Field *f = NULL;
                    int cnt = m->fields(cw, cwn, 0, &f);
                    for (int i = 0; i < cnt; i++) { f[i].value = f[i].max; f[i].changed = true; }
                    m->apply(cw, cwn, 0, f, cnt);
                    free(f);
                    u8 *co = NULL;
                    size_t con = 0;
                    CHECK(game_build(m, cw, cwn, &co, &con, err, sizeof(err)) && con == len && m->check(co, con, err, sizeof(err)));
                    free(co);
                }
                free(cw);
            }
            free(c);
            fuzz(m, b, n, 500);
        }
        free(b);
    }
    u8 *b = load(root, "pk_badhash.main", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)) && strstr(err, "hash"));
    free(b);
    b = load(root, "pk_short.main", &n);
    CHECK(b && !m->check(b, n, err, sizeof(err)) && strstr(err, "blocks"));
    free(b);
    b = load(root, "pk_none.main", &n);
    if (b) {
        u8 *w = open_work(m, b, n, &wn);
        CHECK(w && count_fields(m, w, wn, 0) == 0);
        free(w);
    }
    free(b);
    CHECK(!m->check((const u8 *)"tiny", 4, err, sizeof(err)));

    /* real saves from NX_Saves, if they're here: byte-for-byte round trip, the values seen in them,
     * and Max all keeps them valid */
    static const struct { const char *path, *id; s64 v; } REAL[] = {
        { "/tmp/sampkm/s1/main", "sv_money", 276272 },     /* Scarlet */
        { "/tmp/sampkm/s2/main", "swsh_bp", 9999 },        /* Sword */
        { "/tmp/sampkm/s3/main", "swsh_watts", 9999999 },  /* Shield */
        { "/tmp/sampkm/s4/main", "la_money", 3000 },       /* Legends: Arceus */
    };
    for (size_t i = 0; i < sizeof(REAL) / sizeof(*REAL); i++) {
        u8 *r = load_file(REAL[i].path, &n);
        if (!r) continue;
        CHECK(m->check(r, n, err, sizeof(err)));
        u8 *w = open_work(m, r, n, &wn);
        u8 *o = build_work(m, w, wn, &on);
        CHECK(o && on == n && !memcmp(o, r, n));
        free(o);
        CHECK(get_field(m, w, wn, 0, REAL[i].id) == REAL[i].v);
        CHECK(unlock_all(m, w, wn) == 0);
        o = build_work(m, w, wn, &on);
        CHECK(o && m->check(o, on, err, sizeof(err)));
        free(o); free(w); free(r);
    }
    CHECK(game_kind(0x0100A3D008C5C000ull, "Pokemon Scarlet") == GAME_POKEMON && game_kind(0x01008F6008C5E000ull, "") == GAME_POKEMON &&
          game_kind(0x0100ABF008968000ull, "") == GAME_POKEMON && game_kind(0x01008DB008C2C000ull, "") == GAME_POKEMON &&
          game_kind(0x01001F5010DFA000ull, "") == GAME_POKEMON && game_has_collectables(GAME_POKEMON));
}

static void test_pmok_ssbu_celeste(const char *root)
{
    char err[200];
    size_t n;

    /* jsontext on its own */
    {
        static const char J[] = "{ \"a\" : { \"b\" : [1, {\"c\": \"x\\\"}\"}], \"d\": 12.0 }, \"e\": -3 }";
        const u8 *b = (const u8 *)J;
        size_t jn = sizeof(J) - 1;
        JtTok t;
        s64 v;
        CHECK(jt_find(b, jn, "a/d", &t) && jt_int(b, &t, &v) && v == 12);
        CHECK(jt_find(b, jn, "e", &t) && jt_int(b, &t, &v) && v == -3);
        CHECK(!jt_find(b, jn, "a/c", &t) && !jt_find(b, jn, "a/b/c", &t));
        CHECK(!jt_find(b, jn - 3, "e", &t) || !jt_int(b, &t, &v));   /* cut short */
        JtEdit e;
        CHECK(jt_edit_begin(&e, b, jn, 64) && jt_edit_set(&e, "e", "123456") && jt_edit_finish(&e));
        CHECK(e.len == jn && jt_find(e.buf, e.len, "e", &t) && jt_int(e.buf, &t, &v) && v == 123456);
        CHECK(jt_find(e.buf, e.len, "a/b", &t) && memmem(e.buf, e.len, "\"x\\\"}\"", 6)); /* strings untouched */
        jt_edit_free(&e);
        static const char K[] = "{\"e\":1}";   /* no spaces to take out */
        CHECK(jt_edit_begin(&e, (const u8 *)K, 7, 16) && jt_edit_set(&e, "e", "22") && !jt_edit_finish(&e));
        jt_edit_free(&e);
    }

    /* Paper Mario: The Origami King */
    u8 *b = load(root, "pmok.bin", &n);
    CHECK(b && pmok_crc_ok(b, n) && MOD_PMOK.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_PMOK, b, n, 0, "Pouch/coin") == 1234 && get_field(&MOD_PMOK, b, n, 0, "Pouch/confetti_paper") == 123);
    CHECK(apply_one(&MOD_PMOK, b, n, 0, "Pouch/coin", 999999) == 0 && pmok_crc_ok(b, n));
    CHECK(get_field(&MOD_PMOK, b, n, 0, "Pouch/coin") == 999999);
    CHECK(apply_one(&MOD_PMOK, b, n, 0, "Pouch/coin", 7) == 0 && pmok_crc_ok(b, n) && get_field(&MOD_PMOK, b, n, 0, "Pouch/coin") == 7);
    CHECK(apply_one(&MOD_PMOK, b, n, 0, "Pouch/hp", 999) == 1 && get_field(&MOD_PMOK, b, n, 0, "Pouch/hp") == 50); /* HP <= Max HP */
    CHECK(apply_one(&MOD_PMOK, b, n, 0, "Pouch/confetti_paper", 4567) == 0 && b && memmem(b, n, "4567.0", 6));
    CHECK(get_field(&MOD_PMOK, b, n, 1, "Pouch/equipment/bag/1/stackCount") == 3 && count_fields(&MOD_PMOK, b, n, 1) == 2);
    CHECK(get_field(&MOD_PMOK, b, n, 2, "Pouch/equipment/bag/0/usedEndurance") == 120);
    CHECK(apply_one(&MOD_PMOK, b, n, 2, "Pouch/equipment/bag/0/usedEndurance", 0) == 0 && pmok_crc_ok(b, n));
    FieldKind k;
    CHECK(id_of(&MOD_PMOK, b, n, 3, "Earth Bibliofold", &k)[0] && k == FIELD_TEXT);
    CHECK(id_of(&MOD_PMOK, b, n, 3, "Fire Bibliofold", &k)[0] && k == FIELD_BOOL);
    CHECK(apply_one(&MOD_PMOK, b, n, 3, "Pouch/equipment/magic/2", 1) == 0 && b && memmem(b, n, "\"O_BOOK_FIRE\"", 13));
    CHECK(id_of(&MOD_PMOK, b, n, 3, "Fire Bibliofold", &k)[0] && k == FIELD_TEXT && pmok_crc_ok(b, n));
    CHECK(unlock_all(&MOD_PMOK, b, n) == 0 && pmok_crc_ok(b, n) && MOD_PMOK.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_PMOK, b, n, 0, "Pouch/hp") == 999 && get_field(&MOD_PMOK, b, n, 0, "Pouch/hp_max") == 999);
    CHECK(get_field(&MOD_PMOK, b, n, 1, "Pouch/equipment/bag/4/stackCount") == 99 && b && memmem(b, n, "\"O_BOOK_ICE\"", 12));
    CHECK(get_field(&MOD_PMOK, b, n, 2, "Pouch/equipment/bag/2/usedEndurance") == 7);   /* wear isn't part of it */
    fuzz(&MOD_PMOK, b, n, 3000);
    if (b) b[n - 1] = b[n - 1] == '0' ? '1' : '0';
    CHECK(!MOD_PMOK.check(b, n, err, sizeof(err)));                                   /* bad CRC */
    free(b);

    /* Smash Ultimate */
    b = load(root, "ssbu.bin", &n);
    CHECK(b && MOD_SSBU.check(b, n, err, sizeof(err)) && !MOD_SSBU.check(b, n - 1, err, sizeof(err)));
    CHECK(get_field(&MOD_SSBU, b, n, 0, "5506DC") == 5000 && get_field(&MOD_SSBU, b, n, 0, "4C40D8") == 12);
    CHECK(set_field(&MOD_SSBU, b, n, 0, "5506DC", 10000000) == 0 && set_field(&MOD_SSBU, b, n, 0, "5506DC", 9999999) > 0);
    CHECK(b && le32(b + 0x5506DC) == 9999999 && set_field(&MOD_SSBU, b, n, 0, "4C40D8", 9999) > 0 && b[0x4C40DA] == 0);
    CHECK(b && b[0x4C40D8] == 0x0F && b[0x4C40D9] == 0x27);
    CHECK(unlock_all(&MOD_SSBU, b, n) == 0 && b && b[0x4831C0] == 99 && b[0x4831C5] == 0 && le16(b + 0x4831CE) == 999);
    CHECK(b && b[0x5506CC] == 99 && b[0x555E5C] == 9 && le32(b + 0x4831E4) == 9999999);
    fuzz(&MOD_SSBU, b, n, 300);
    free(b);

    /* Celeste */
    b = load(root, "celeste.xml", &n);
    CHECK(b && MOD_CELESTE.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_CELESTE, b, n, 0, "TotalDeaths") == 41 && get_field(&MOD_CELESTE, b, n, 1, "Invincible") == 1);
    CHECK(apply_one(&MOD_CELESTE, b, n, 0, "TotalDeaths", 123456789 / 10) == 0 && get_field(&MOD_CELESTE, b, n, 0, "TotalDeaths") == 12345678);
    CHECK(apply_one(&MOD_CELESTE, b, n, 1, "Invincible", 0) == 0 && get_field(&MOD_CELESTE, b, n, 1, "Invincible") == 0);
    CHECK(apply_one(&MOD_CELESTE, b, n, 0, "TotalDeaths", 0) == 0 && get_field(&MOD_CELESTE, b, n, 0, "TotalJumps") == 900);
    /* crystal hearts and cassettes: only chapters in the save, and the file keeps its size */
    CHECK(count_fields(&MOD_CELESTE, b, n, 2) == 8);
    CHECK(get_field(&MOD_CELESTE, b, n, 2, "cassette:1") == 1 && get_field(&MOD_CELESTE, b, n, 2, "heart:1:0") == 1 &&
          get_field(&MOD_CELESTE, b, n, 2, "heart:1:1") == 0 && get_field(&MOD_CELESTE, b, n, 2, "cassette:9") == 0);
    CHECK(get_field(&MOD_CELESTE, b, n, 2, "cassette:0") == -999);   /* the prologue has none */
    CHECK(apply_one(&MOD_CELESTE, b, n, 2, "heart:9:2", 1) == 0 && get_field(&MOD_CELESTE, b, n, 2, "heart:9:2") == 1 &&
          get_field(&MOD_CELESTE, b, n, 2, "heart:9:1") == 0);
    CHECK(apply_one(&MOD_CELESTE, b, n, 2, "cassette:1", 0) == 0 && get_field(&MOD_CELESTE, b, n, 2, "cassette:1") == 0 &&
          get_field(&MOD_CELESTE, b, n, 2, "heart:1:0") == 1);
    CHECK(get_field(&MOD_CELESTE, b, n, 0, "TotalDeaths") == 0 && memmem(b, n, "<Name>Madeline</Name>", 21));
    CHECK(unlock_all(&MOD_CELESTE, b, n) == 0 && get_field(&MOD_CELESTE, b, n, 1, "CheatMode") == 1);
    CHECK(get_field(&MOD_CELESTE, b, n, 2, "cassette:1") == 1 && get_field(&MOD_CELESTE, b, n, 2, "cassette:9") == 1 &&
          get_field(&MOD_CELESTE, b, n, 2, "heart:9:0") == 1 && get_field(&MOD_CELESTE, b, n, 2, "heart:1:2") == 1);
    CHECK(b && memmem(b, n, "<Name>Madeline</Name>", 21) && memmem(b, n, "</SaveData>", 11) && MOD_CELESTE.check(b, n, err, sizeof(err)));
    fuzz(&MOD_CELESTE, b, n, 3000);
    free(b);
    b = load(root, "celeste_compact.xml", &n);   /* no spaces anywhere: longer text can't fit */
    CHECK(b && MOD_CELESTE.check(b, n, err, sizeof(err)));
    CHECK(apply_one(&MOD_CELESTE, b, n, 1, "Invincible", 0) == 1 && get_field(&MOD_CELESTE, b, n, 1, "Invincible") == 1);
    CHECK(apply_one(&MOD_CELESTE, b, n, 0, "TotalDeaths", 99) == 0);   /* same length is fine */
    CHECK(apply_one(&MOD_CELESTE, b, n, 0, "TotalDeaths", 9) == 1 && get_field(&MOD_CELESTE, b, n, 0, "TotalDeaths") == 99);
    free(b);

    /* names on the downloader and in lists */
    CHECK(game_kind(0, "Super Smash Bros.\xE2\x84\xA2 Ultimate") == GAME_SSBU && game_kind(0, "UNO") == GAME_UNO);
    CHECK(game_kind(0, "Mario vs. Donkey Kong") == GAME_MVDK && game_kind(0x0100A3900C3E2000ull, "x") == GAME_PMOK);
    CHECK(game_kind(0x01002B30028F6000ull, "x") == GAME_CELESTE && game_kind(0, "") != GAME_SSBU);
    CHECK(game_has_collectables(GAME_PMOK) && game_has_collectables(GAME_SSBU) && game_has_collectables(GAME_CELESTE));
    CHECK(game_has_collectables(GAME_ACNH) && !game_has_collectables(GAME_KIRBYFL) && !game_has_collectables(GAME_SKDIG));
}

static void test_games(const char *root)
{
    char err[300];
    size_t n;
    u8 *b;
    CHECK(gd_hash("PlayerStatus.MaxLife") == 0xfbe01da1 && gd_hash("HorseInnMemberPoint") == 0x15ec5858 && gd_hash("") == 0);
    const ZeldaName *z = zelda_name(BOTW_NAMES, BOTW_NAMES_COUNT, "NormalArrow");
    CHECK(z && !strcmp(z->name, "Arrow"));
    CHECK(!zelda_name(TOTK_NAMES, TOTK_NAMES_COUNT, "Nope") && zelda_name(TOTK_NAMES, TOTK_NAMES_COUNT, "Obj_KorokNuts"));
    for (int i = 1; i < BOTW_NAMES_COUNT; i++) if (strcmp(BOTW_NAMES[i - 1].id, BOTW_NAMES[i].id) >= 0) { CHECK(!"BotW names sorted"); break; }
    for (int i = 1; i < TOTK_NAMES_COUNT; i++) if (strcmp(TOTK_NAMES[i - 1].id, TOTK_NAMES[i].id) >= 0) { CHECK(!"TotK names sorted"); break; }

    /* Miitopia */
    b = load(root, "miitopia.sav", &n);
    CHECK(b && MOD_MIITOPIA.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_MIITOPIA, b, n, 0, "m0") == 5000);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 0, "m0", 999999) == 3 && le32(b + 0x34) == 999999);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 0, "m1", 999) == 2 && le16(b + 0x38) == 999 && le16(b + 0x3A) == 34);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 0, "m1", 1000) == 0);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 1, "o14", 255) == 1 && b[0x2E8E] == 255);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 1, "o15", 9) == 0);
    CHECK(get_field(&MOD_MIITOPIA, b, n, 2, "g0") == 0 && get_field(&MOD_MIITOPIA, b, n, 2, "g195") == 195 % 50);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 2, "g195", 99) == 1 && b[0x3C + 195] == 99);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 2, "g195", 100) == 0);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 2, "g196", 1) == 0);
    CHECK(get_field(&MOD_MIITOPIA, b, n, 2, "g5") == 150);  /* a value over 99 is kept, not cut */
    CHECK(set_field(&MOD_MIITOPIA, b, n, 3, "u0", 1) == 2 && le16(b + 0x144) == 0x3FFF);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 3, "u1", 1) == 0);  /* already all: shown as text */
    CHECK(set_field(&MOD_MIITOPIA, b, n, 3, "u2", 1) == 1 && b[0x110] == 0xFF);
    CHECK(set_field(&MOD_MIITOPIA, b, n, 3, "u3", 1) == 4 && le32(b + 0x124F6C) == 0xFFFFFFFFu);
    {   /* a smaller file than the inn options: that switch is left out */
        Field *f = NULL;
        int c = MOD_MIITOPIA.fields(b, 0x30000, 3, &f);
        CHECK(c == 3);
        free(f);
    }
    {   /* Max all on grubs and unlocks */
        size_t n2;
        u8 *b2 = load(root, "miitopia.sav", &n2);
        Field *f = NULL;
        int c = MOD_MIITOPIA.fields(b2, n2, 2, &f);
        CHECK(c == 196 && field_bulk(f, c) == 195);
        MOD_MIITOPIA.apply(b2, n2, 2, f, c);
        free(f);
        CHECK(b2[0x3C] == 99 && b2[0x3C + 5] == 150 && b2[0x3C + 195] == 99 && b2[0x3B] == b[0x3B] && b2[0x100] == b[0x100]);
        c = MOD_MIITOPIA.fields(b2, n2, 3, &f);
        CHECK(c == 4 && field_bulk(f, c) == 3);
        MOD_MIITOPIA.apply(b2, n2, 3, f, c);
        free(f);
        CHECK(le16(b2 + 0x144) == 0x3FFF && b2[0x110] == 0xFF && le32(b2 + 0x124F6C) == 0xFFFFFFFFu);
        free(b2);
    }
    CHECK(!MOD_MIITOPIA.check(b, 0x2E8E, err, sizeof(err)));
    fuzz(&MOD_MIITOPIA, b, n, 50);
    free(b);

    /* Tomodachi Life */
    b = load(root, "ltd.sav", &n);
    CHECK(b && MOD_LTD.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_LTD, b, n, 0, "Player.Money") == 123456);
    CHECK(set_field(&MOD_LTD, b, n, 0, "Player.Money", 99999999) > 0 && get_field(&MOD_LTD, b, n, 0, "Player.Money") == 99999999);
    CHECK(set_field(&MOD_LTD, b, n, 0, "Player.Money", 100000000) == 0);
    {
        const u32 OBT = gd_hash("Obtained"), LOCK = gd_hash("Lock");
        GdEntry fs, fq, cs, cq, ts, tq, rs, rq, rn, rm;
        size_t fsa, fqa, csa, cqa;
        u32 cnt;
        CHECK(gd_hash("Player.FoodInfo.OwnNum") == 0x23582e78u && gd_hash("Player.ClothInfo.OwnInfoArray.State") == 0xd273ad77u);
        CHECK(gd_find(b, n, gd_hash("Player.FoodInfo.State"), &fs) && gd_array(b, n, &fs, 4, &fsa, &cnt));
        CHECK(gd_find(b, n, gd_hash("Player.FoodInfo.OwnNum"), &fq) && gd_array(b, n, &fq, 4, &fqa, &cnt));
        CHECK(gd_find(b, n, gd_hash("Player.ClothInfo.OwnInfoArray.State"), &cs) && gd_array(b, n, &cs, 4, &csa, &cnt));
        CHECK(gd_find(b, n, gd_hash("Player.ClothInfo.OwnInfoArray.OwnNum"), &cq) && gd_array(b, n, &cq, 4, &cqa, &cnt));
        CHECK(gd_find(b, n, gd_hash("Player.GoodsInfo2.9VDryBattery.State"), &ts) && gd_find(b, n, gd_hash("Player.GoodsInfo2.9VDryBattery.OwnNum"), &tq));
        CHECK(gd_find(b, n, gd_hash("Player.InteriorRoomStyleInfo.Game00.State"), &rs) && gd_find(b, n, gd_hash("Player.InteriorRoomStyleInfo.Game00.OwnNum"), &rq));
        CHECK(gd_find(b, n, gd_hash("Player.InteriorRoomStyleInfo.Game00.IsNewlyOwned"), &rn) && gd_find(b, n, 0x9E24E1F0u, &rm));
        /* Food: quantity, and "Obtained" the first time */
        char id[64];
        snprintf(id, sizeof(id), "%s", id_of(&MOD_LTD, b, n, 1, "Anpan", NULL));
        CHECK(id[0] == 'f' && get_field(&MOD_LTD, b, n, 1, id) == 3);
        CHECK(set_field(&MOD_LTD, b, n, 1, id, 99) == 1 && gd_u32(b, fqa + 4 * 4) == 99 && gd_u32(b, fsa + 4 * 4) == LOCK);
        CHECK(set_field(&MOD_LTD, b, n, 1, id, 100) == 0);
        snprintf(id, sizeof(id), "%s", id_of(&MOD_LTD, b, n, 1, "Apple", NULL));
        CHECK(get_field(&MOD_LTD, b, n, 1, id) == 0);
        CHECK(set_field(&MOD_LTD, b, n, 1, id, 5) > 0 && gd_u32(b, fqa + 126 * 4) == 5 && gd_u32(b, fsa + 126 * 4) == OBT);
        CHECK(count_fields(&MOD_LTD, b, n, 1) == LTD_FOODS_COUNT);
        /* Clothes: every colour */
        FieldKind k = FIELD_INT;
        snprintf(id, sizeof(id), "%s", id_of(&MOD_LTD, b, n, 3, "5-panel cap (1 of 6 colours)", &k));
        CHECK(id[0] == 'c' && k == FIELD_BOOL);
        CHECK(set_field(&MOD_LTD, b, n, 3, id, 1) > 0);
        for (int j = 0; j < 6; j++) CHECK(gd_u32(b, cqa + 4 * (685 * 16 + j)) == 1 && gd_u32(b, csa + 4 * (685 * 16 + j)) == (j == 1 ? LOCK : OBT));
        CHECK(gd_u32(b, cqa + 4 * (685 * 16 + 6)) == 0);   /* the slot after its 6 colours is left alone */
        id_of(&MOD_LTD, b, n, 3, "5-panel cap", &k);
        CHECK(k == FIELD_TEXT);
        id_of(&MOD_LTD, b, n, 3, "ABC sweatshirt", &k);
        CHECK(k == FIELD_TEXT);
        CHECK(count_fields(&MOD_LTD, b, n, 4) == LTD_SETS_COUNT);
        /* Treasures and interiors */
        snprintf(id, sizeof(id), "%s", id_of(&MOD_LTD, b, n, 2, "9-volt battery", NULL));
        CHECK(count_fields(&MOD_LTD, b, n, 2) == 1 && id[0] == 't');
        CHECK(set_field(&MOD_LTD, b, n, 2, id, 7) > 0 && gd_u32(b, tq.slot) == 7 && gd_u32(b, ts.slot) == OBT);
        CHECK(count_fields(&MOD_LTD, b, n, 5) == 2);
        snprintf(id, sizeof(id), "%s", id_of(&MOD_LTD, b, n, 5, "8-Bit set #1", &k));
        CHECK(k == FIELD_BOOL && set_field(&MOD_LTD, b, n, 5, id, 1) > 0);
        CHECK(gd_u32(b, rq.slot) == 1 && gd_u32(b, rs.slot) == OBT && gd_u32(b, rn.slot) == 0 && gd_u32(b, rm.slot) == 1);
        id_of(&MOD_LTD, b, n, 5, "8-Bit set #2", &k);
        CHECK(k == FIELD_TEXT);
        /* Unlock all on clothes turns every listed item on and stays inside the arrays */
        Field *f = NULL;
        int c = MOD_LTD.fields(b, n, 3, &f);
        CHECK(c == LTD_CLOTHES_COUNT && field_bulk(f, c) == c - 2);
        MOD_LTD.apply(b, n, 3, f, c);
        free(f);
        int bad = 0;
        for (int i = 0; i < LTD_CLOTHES_COUNT; i++)
            for (int j = 0; j < LTD_CLOTHES[i].colors; j++) bad += (s32)gd_u32(b, cqa + 4 * ((size_t)LTD_CLOTHES[i].index * 16 + (size_t)j)) <= 0;
        CHECK(bad == 0);
    }
    fuzz(&MOD_LTD, b, n, 300);
    free(b);
    b = load(root, "ltd_badtype.sav", &n);
    CHECK(b && !MOD_LTD.check(b, n, err, sizeof(err)));
    free(b);

    /* Tears of the Kingdom */
    b = load(root, "totk.sav", &n);
    CHECK(b && MOD_TOTK.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_TOTK, b, n, 0, "hearts") == 37 && get_field(&MOD_TOTK, b, n, 0, "energy") == 39);
    CHECK(set_field(&MOD_TOTK, b, n, 0, "hearts", 40) > 0 && get_field(&MOD_TOTK, b, n, 0, "hearts") == 40);
    CHECK(set_field(&MOD_TOTK, b, n, 0, "stamina", 15) > 0 && get_field(&MOD_TOTK, b, n, 0, "stamina") == 15);
    CHECK(set_field(&MOD_TOTK, b, n, 0, "energy", 48) > 0 && get_field(&MOD_TOTK, b, n, 0, "energy") == 48);
    CHECK(set_field(&MOD_TOTK, b, n, 1, "1:BombFruit", 999) > 0 && get_field(&MOD_TOTK, b, n, 1, "1:BombFruit") == 999);
    CHECK(set_field(&MOD_TOTK, b, n, 1, "1:BombFruit", 1000) == 0);
    CHECK(set_field(&MOD_TOTK, b, n, 1, "0:BombFruit", 5) == 0); /* name doesn't match the slot */
    CHECK(get_field(&MOD_TOTK, b, n, 2, "0:Item_Cook_C_17") == -999); /* meals aren't listed */
    CHECK(get_field(&MOD_TOTK, b, n, 5, "0:Obj_SageSoulPlus_Rito") == -999); /* no count */
    CHECK(set_field(&MOD_TOTK, b, n, 5, "1:Obj_WarpDLC", 4) == 0);
    CHECK(set_field(&MOD_TOTK, b, n, 5, "2:Obj_KorokNuts", 1000) > 0);
    {   /* adding items that aren't in the pouch yet */
        FieldKind k;
        id_of(&MOD_TOTK, b, n, 6, "Free slots", &k);
        CHECK(k == FIELD_TEXT && count_fields(&MOD_TOTK, b, n, 6) > 200);
        CHECK(get_field(&MOD_TOTK, b, n, 6, "a:BombFruit") == -999);      /* already there */
        CHECK(get_field(&MOD_TOTK, b, n, 6, "a:Item_Fruit_A") == 0);
        CHECK(set_field(&MOD_TOTK, b, n, 6, "a:Item_Fruit_A", 1000) == 0); /* over 999 */
        CHECK(set_field(&MOD_TOTK, b, n, 6, "a:Item_Fruit_A", 25) > 0);
        CHECK(get_field(&MOD_TOTK, b, n, 1, "2:Item_Fruit_A") == 25 && get_field(&MOD_TOTK, b, n, 6, "a:Item_Fruit_A") == -999);
        GdEntry e;
        size_t first;
        u32 cnt;
        CHECK(gd_find(b, n, gd_hash("Pouch.Material.Content.GetOrder"), &e) && gd_array(b, n, &e, 4, &first, &cnt) && cnt == 4);
        CHECK(gd_u32(b, first + 8) == 0 && gd_u32(b, first + 12) == 7 && gd_u32(b, first) == 1);
        /* Max all on the add list fills the one free slot and nothing past the pouch */
        Field *f = NULL;
        int c = MOD_TOTK.fields(b, n, 6, &f);
        CHECK(field_bulk(f, c) == c - 1);
        MOD_TOTK.apply(b, n, 6, f, c);
        free(f);
        CHECK(count_fields(&MOD_TOTK, b, n, 6) == 0 && count_fields(&MOD_TOTK, b, n, 1) == 4);
        CHECK(get_field(&MOD_TOTK, b, n, 7, "a:NormalArrow") == -999);   /* has arrows already */
        CHECK(count_fields(&MOD_TOTK, b, n, 8) == 0);                     /* devices pouch is full */
    }
    fuzz(&MOD_TOTK, b, n, 2000);
    if (b) b[0] = 0;
    CHECK(!MOD_TOTK.check(b, n, err, sizeof(err)));
    free(b);

    /* Breath of the Wild */
    b = load(root, "botw.sav", &n);
    CHECK(b && MOD_BOTW.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_BOTW, b, n, 0, "hearts") == 27 && get_field(&MOD_BOTW, b, n, 0, "stamina") == 15);
    CHECK(set_field(&MOD_BOTW, b, n, 0, "hearts", 30) == 1 && le32(b + 0x0C + 2 * 8 + 4) == 120);
    CHECK(set_field(&MOD_BOTW, b, n, 0, "stamina", 5) > 0 && get_field(&MOD_BOTW, b, n, 0, "stamina") == 5);
    CHECK(set_field(&MOD_BOTW, b, n, 0, "h0", 999999) > 0 && get_field(&MOD_BOTW, b, n, 0, "h0") == 999999);
    CHECK(get_field(&MOD_BOTW, b, n, 1, "0:Weapon_Sword_070") == -999); /* durability isn't a count */
    CHECK(get_field(&MOD_BOTW, b, n, 1, "3:Item_Cook_A_01") == -999);
    CHECK(get_field(&MOD_BOTW, b, n, 1, "5:Armor_001_Head") == -999);
    CHECK(set_field(&MOD_BOTW, b, n, 1, "4:Obj_KorokNuts", 900) > 0 && set_field(&MOD_BOTW, b, n, 1, "4:Obj_KorokNuts", 901) == 0);
    CHECK(set_field(&MOD_BOTW, b, n, 1, "1:NormalArrow", 999) > 0);
    CHECK(set_field(&MOD_BOTW, b, n, 1, "2:NormalArrow", 5) == 0);
    {   /* adding items */
        FieldKind k;
        id_of(&MOD_BOTW, b, n, 2, "Free slots", &k);
        CHECK(k == FIELD_TEXT && count_fields(&MOD_BOTW, b, n, 2) > 200);
        CHECK(get_field(&MOD_BOTW, b, n, 2, "a:Item_Fruit_A") == -999 && get_field(&MOD_BOTW, b, n, 2, "a:Item_Cook_A_01") == -999);
        CHECK(get_field(&MOD_BOTW, b, n, 2, "a:Weapon_Sword_001") == -999 && get_field(&MOD_BOTW, b, n, 2, "a:FireArrow") == 0);
        CHECK(set_field(&MOD_BOTW, b, n, 2, "a:Item_Fruit_B", 10) == 13);  /* 12 name bytes + count */
        CHECK(get_field(&MOD_BOTW, b, n, 1, "6:Item_Fruit_B") == 10 && get_field(&MOD_BOTW, b, n, 2, "a:Item_Fruit_B") == -999);
        CHECK(set_field(&MOD_BOTW, b, n, 2, "a:FireArrow", 999) > 0 && get_field(&MOD_BOTW, b, n, 1, "7:FireArrow") == 999);
        Field *f = NULL;
        int c = MOD_BOTW.fields(b, n, 2, &f);
        CHECK(field_bulk(f, c) == 0);  /* never added in bulk */
        free(f);
    }
    CHECK(!MOD_BOTW.check(b, 896975, err, sizeof(err)));
    fuzz(&MOD_BOTW, b, n, 15);
    if (b) put32(b, 0x1234);
    CHECK(!MOD_BOTW.check(b, n, err, sizeof(err)));
    free(b);

    /* Super Mario Bros. Wonder: coins and flower coins only */
    b = load(root, "wonder.sav", &n);
    CHECK(b && MOD_WONDER.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_WONDER, b, n, 0, "c0") == 85 && get_field(&MOD_WONDER, b, n, 0, "c1") == 119);
    CHECK(set_field(&MOD_WONDER, b, n, 0, "c1", 1000) == 0);                 /* over 999 */
    CHECK(set_field(&MOD_WONDER, b, n, 0, "c0", 100) == 0);                  /* 100 coins is a life */
    CHECK(set_field(&MOD_WONDER, b, n, 0, "c1", 999) > 0 && get_field(&MOD_WONDER, b, n, 0, "c1") == 999);
    CHECK(set_field(&MOD_WONDER, b, n, 0, "c0", 0) > 0 && get_field(&MOD_WONDER, b, n, 0, "c0") == 0);
    fuzz(&MOD_WONDER, b, n, 2000);
    if (b) b[0] = 0;
    CHECK(!MOD_WONDER.check(b, n, err, sizeof(err)));
    free(b);
    b = load(root, "totk.sav", &n);  /* a gamedata file without the coin keys */
    CHECK(b && !MOD_WONDER.check(b, n, err, sizeof(err)));
    free(b);

    /* Luigi's Mansion 2 HD */
    {   /* TollyH's own test vector for the title screen section */
        static const u8 t[] = { 0x7B, 0x0C, 0x27, 0x49, 0x05, 0x00, 0x19, 0xD7, 0xE9, 0x02, 0x00, 0x20, 0x06, 0x01, 0x04,
                                0x83, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00 };
        CHECK(lm2_crc(t, sizeof(t)) == 0x06EC6C0Au);
    }
    b = load(root, "lm2.txt", &n);
    CHECK(b && MOD_LM2.check(b, n, err, sizeof(err)));
    CHECK(get_field(&MOD_LM2, b, n, 0, "t") == 5000 && get_field(&MOD_LM2, b, n, 0, "p") == 2);
    CHECK(set_field(&MOD_LM2, b, n, 0, "t", 1000000) == 0);
    CHECK(set_field(&MOD_LM2, b, n, 0, "t", 20000) > 0 && b && le32(b + 0xEBD) == 20000 && le32(b + 0x0B) == 20000);
    CHECK(MOD_LM2.check(b, n, err, sizeof(err)));                           /* checksums fixed */
    CHECK(set_field(&MOD_LM2, b, n, 0, "p", 4) == 0 && set_field(&MOD_LM2, b, n, 0, "d", 3) > 0);
    CHECK(get_field(&MOD_LM2, b, n, 1, "c1") == 0 && get_field(&MOD_LM2, b, n, 1, "u1") == 1);   /* A-2 open */
    CHECK(get_field(&MOD_LM2, b, n, 1, "u2") == 0 && get_field(&MOD_LM2, b, n, 1, "r0") == 0);
    CHECK(set_field(&MOD_LM2, b, n, 1, "c2", 1) > 0 && b && b[0x0828] == 1 && b[0x0864] == 0 && b[0x08A0] == 0);
    CHECK(set_field(&MOD_LM2, b, n, 1, "r0", 1) > 0 && b && b[0x089E] == 2);
    CHECK(set_field(&MOD_LM2, b, n, 1, "r0", 0) > 0 && b && b[0x089E] == 1);  /* off: silver */
    CHECK(get_field(&MOD_LM2, b, n, 2, "g7") == 1 && get_field(&MOD_LM2, b, n, 2, "g24") == 1);
    CHECK(get_field(&MOD_LM2, b, n, 2, "g0") == 0 && count_fields(&MOD_LM2, b, n, 2) == 65);
    CHECK(get_field(&MOD_LM2, b, n, 3, "e0") == 14 && set_field(&MOD_LM2, b, n, 3, "e0", 100) == 0);
    {   /* Unlock all, then check every list */
        for (int g = 0; g < MOD_LM2.groups; g++) {
            Field *f = NULL;
            int c = MOD_LM2.fields(b, n, g, &f);
            if (field_bulk(f, c) > 0) MOD_LM2.apply(b, n, g, f, c);
            free(f);
        }
        int bad = 0;
        static const u8 real[] = { 0, 1, 2, 3, 4, 5, 7, 10, 11, 12, 13, 14, 15, 18, 20, 21, 22, 23, 24, 25, 27, 30, 31, 32,
                                   35, 38, 40, 41, 42, 43, 44, 46, 49, 50 };
        for (size_t k = 0; b && k < sizeof(real); k++)
            bad += b[0x826 + real[k]] != 1 || b[0x862 + real[k]] != 0 || b[0x89E + real[k]] != 2;
        for (int k = 0; b && k < 65; k++) bad += b[0xE1D + k] != 1;
        for (int k = 65; b && k < 78; k++) bad += b[0xE1D + k] != 0;            /* the unused sixth block stays */
        for (int k = 0; b && k < 45; k++) bad += b[0xD0F + k] != 2 || b[0xD3C + k] == 0;
        CHECK(bad == 0 && b && b[0xD3C + 40] == 3 && b[0x826 + 6] == 0 && b[0x89E + 6] == 0xFF); /* index 6 isn't a mission */
        CHECK(b && le32(b + 0xEBD) == 999999 && b[0xEC9] == 3 && b[0xECB] == 3 && b[0xECD] == 1 && b[0xEBB] == 1);
        CHECK(b && b[0xF35] && b[0xF36] && b[0xF37] && b[0xF38] && b[0xF39] && b[0xC22 + 12] == 99 && b[0xC22] == 0);
        CHECK(MOD_LM2.check(b, n, err, sizeof(err)));
    }
    fuzz(&MOD_LM2, b, n, 3000);
    if (b) b[0x500] ^= 1;
    CHECK(!MOD_LM2.check(b, n, err, sizeof(err)));                          /* damaged */
    CHECK(!MOD_LM2.check(b, n - 1, err, sizeof(err)));
    free(b);
    CHECK(game_kind(0x010015100B514000ull, "x") == GAME_WONDER && game_kind(0x010048701995E000ull, "x") == GAME_LM2HD);
    CHECK(game_kind(0x0100DCA0064A6000ull, "x") == GAME_LM3 && !game_has_collectables(GAME_LM3));

    /* Hyrule Warriors: Definitive Edition */
    b = load(root, "zmha.bin", &n);
    CHECK(b && MOD_HWDE.check(b, n, err, sizeof(err)));
    {
        u8 *orig = b ? malloc(n) : NULL;
        if (orig) memcpy(orig, b, n);
        CHECK(get_field(&MOD_HWDE, b, n, 0, "r0") == 1234 && set_field(&MOD_HWDE, b, n, 0, "r0", 10000000) == 0);
        CHECK(set_field(&MOD_HWDE, b, n, 0, "r0", 9999999) > 0 && b && le32(b + 0x2B8) == 9999999);
        CHECK(get_field(&MOD_HWDE, b, n, 1, "m0") == 5 && count_fields(&MOD_HWDE, b, n, 1) == 22);
        CHECK(count_fields(&MOD_HWDE, b, n, 2) == 48 && count_fields(&MOD_HWDE, b, n, 3) == 32);
        CHECK(get_field(&MOD_HWDE, b, n, 2, "m19") == 1200 && get_field(&MOD_HWDE, b, n, 1, "m19") == -999);
        CHECK(set_field(&MOD_HWDE, b, n, 1, "m0", 1000) == 0 && set_field(&MOD_HWDE, b, n, 1, "m0", 999) > 0);
        CHECK(b && le16(b + 0x1AFE) == 999);
        CHECK(count_fields(&MOD_HWDE, b, n, 4) == 114 && count_fields(&MOD_HWDE, b, n, 5) == 15);
        CHECK(get_field(&MOD_HWDE, b, n, 4, "f0") == 3 && get_field(&MOD_HWDE, b, n, 5, "f114") == 120);
        CHECK(set_field(&MOD_HWDE, b, n, 4, "f0", 100) == 0 && get_field(&MOD_HWDE, b, n, 4, "f114") == -999);
        CHECK(count_fields(&MOD_HWDE, b, n, 6) == 29 && get_field(&MOD_HWDE, b, n, 6, "c19") == -999); /* no Ganon */
        CHECK(get_field(&MOD_HWDE, b, n, 7, "l0") == 5 && set_field(&MOD_HWDE, b, n, 7, "l0", 256) == 0);
        CHECK(set_field(&MOD_HWDE, b, n, 7, "l2", 40) > 0 && b && b[0x330E4 + 0x10] == 40);
        for (int g = 0; g < MOD_HWDE.groups; g++) {   /* Unlock all */
            Field *f = NULL;
            int c = MOD_HWDE.fields(b, n, g, &f);
            if (field_bulk(f, c) > 0) MOD_HWDE.apply(b, n, g, f, c);
            free(f);
        }
        int bad = 0;
        for (int o = 0x1AFE; b && o < 0x1BCA; o += 2) bad += le16(b + o) != (o == 0x1B24 ? 1200 : 999);
        for (int o = 0x2620; b && o < 0x26A1; o++) bad += b[o] != (o == 0x2692 ? 120 : 99);
        for (int i = 0; b && i < 31; i++) bad += b[0x33084 + i * 0x30] != (i == 19 || i == 20 ? 0 : 1);
        CHECK(bad == 0 && b && b[0x33094] == 5 && b[0x330C4] == 1);   /* levels aren't part of Unlock all */
        /* nothing outside the edited values moved */
        size_t moved = 0;
        for (size_t k = 0; b && orig && k < n; k++) {
            bool known = k == 0x2B8 || k == 0x2B9 || k == 0x2BA || k == 0x2BB || (k >= 0x1AFE && k < 0x1BCA) ||
                         (k >= 0x2620 && k < 0x26A1) || (k >= 0x33084 && (k - 0x33084) % 0x30 == 0 && k < 0x33084 + 31 * 0x30) ||
                         k == 0x330F4;
            if (!known && b[k] != orig[k]) moved++;
        }
        CHECK(orig && moved == 0);
        free(orig);
    }
    fuzz(&MOD_HWDE, b, n, 3000);
    CHECK(MOD_HWDE.check(b, n, err, sizeof(err)));
    CHECK(!MOD_HWDE.check(b, n - 1, err, sizeof(err)));
    if (b) b[0x33084 + 0x30] = 7;
    CHECK(!MOD_HWDE.check(b, n, err, sizeof(err)));
    free(b);
    CHECK(game_kind(0x0100AE00096EA000ull, "x") == GAME_HWDE && game_has_collectables(GAME_HWDE));
    CHECK(game_kind(0x01006BB00C6F0000ull, "x") == GAME_LA && game_kind(0x01006B601380E000ull, "x") == GAME_KIRBYRTDL);
    CHECK(game_kind(0x01007A3009184000ull, "x") == GAME_PEACH && !game_has_collectables(GAME_LA));
    CHECK(!game_has_collectables(GAME_KIRBYRTDL) && !game_has_collectables(GAME_PEACH));

    test_pmok_ssbu_celeste(root);
    test_undertale(root);
    test_acnh(root);
    test_hk(root);
    test_pkmn(root);

    CHECK(game_kind(0x01003DA010E8A000ull, "x") == GAME_MIITOPIA && game_kind(0x010051F0207B2000ull, "x") == GAME_LTD);
    CHECK(game_kind(0x01007EF00011E000ull, "x") == GAME_BOTW && game_kind(0x0100F2C0115B6000ull, "x") == GAME_TOTK);
    CHECK(game_kind(1, "Bloons TD 5") == GAME_BTD5 && game_has_collectables(GAME_BTD5) && game_has_collectables(GAME_SPLATOON3));
    CHECK(game_has_collectables(GAME_SPLATOON2) && game_has_collectables(GAME_TOTK));
}

static bool count_row(const S3Byml *y, size_t d, u32 cnt, void *ctx)
{
    s64 x;
    const char *str;
    size_t len;
    s3byml_int(y, d, cnt, "Id", &x);
    s3byml_str(y, d, cnt, "Type", &str, &len);
    ++*(int *)ctx;
    return true;
}

static int s3u_field(S3Work *w, const char *id, Field **fo)
{
    Field *f = NULL;
    int c = MOD_SPLAT3.fields((const u8 *)w, sizeof(*w), 2, &f);
    int at = -1;
    for (int i = 0; i < c; i++) if (strcmp(f[i].id, id) == 0) at = i;
    *fo = f;
    return at;
}

static void test_splat3_unlock(const char *root)
{
    char dir[700], err[400], abil[S3_ENUM_MAX + 1];
    u32 t[S3_TABLE_N];
    CHECK(s3_table_load(root, t));
    size_t n, mn;

    /* the ability list in main */
    u8 *m = load(root, "s3_main.nso", &mn);
    CHECK(m && splat3_abilities_from_main(m, mn, abil, sizeof(abil), err, sizeof(err)));
    s32 v;
    CHECK(s3_enum_value(abil, "MainInk_Save", 12, &v) && v == 0);
    CHECK(s3_enum_value(abil, "SquidMove_Up", 12, &v) && v == 4);
    CHECK(s3_enum_value(abil, "None", 4, &v) && v == -1);
    CHECK(!s3_enum_value(abil, "Squid", 5, &v) && !s3_enum_value(abil, "Nope", 4, &v));
    CHECK(!s3_enum_value("A = 1x , B = 2", "A", 1, &v) && s3_enum_value("A = 1x , B = 2", "B", 1, &v) && v == 2);
    CHECK(!splat3_abilities_from_main(m, mn, abil, 20, err, sizeof(err)));  /* too small for the text */
    free(m);
    m = load(root, "s3_main_noabil.nso", &mn);
    CHECK(m && !splat3_abilities_from_main(m, mn, abil, sizeof(abil), err, sizeof(err)));
    free(m);
    m = load(root, "s3_main.nso", &mn);
    CHECK(splat3_abilities_from_main(m, mn, abil, sizeof(abil), err, sizeof(err)));
    free(m);

    /* the tables */
    S3Items it, none;
    snprintf(dir, sizeof(dir), "%s/rsdb", root);
    CHECK(s3items_load(dir, abil, &it, err, sizeof(err)));
    CHECK(it.n[S3I_WEAPON] == 5 && it.ids[S3I_WEAPON][0] == 40 && it.ids[S3I_WEAPON][1] == 50 && it.ids[S3I_WEAPON][4] == 7020);
    CHECK(it.n[S3I_BANNER] == 3 && it.n[S3I_ADJECTIVE] == 2 && it.n[S3I_SUBJECT] == 3 && it.n[S3I_EMOTE] == 2);
    CHECK(it.gear_ok && it.ngear[S3G_HEAD] == 19 && it.ngear[S3G_CLOTHES] == 2 && it.ngear[S3G_SHOES] == 2);
    CHECK(it.gear_unknown_skill == 1);  /* NotAnAbility; 3007 and 1030 dropped, 5000 can't be had */
    CHECK(it.gear[S3G_HEAD][18].id == 1000 && it.gear[S3G_HEAD][18].rarity == 1 && it.gear[S3G_HEAD][18].skill == 0);
    CHECK(it.gear[S3G_SHOES][1].id == 3000 && it.gear[S3G_SHOES][1].skill == 2);
    CHECK(s3items_load(dir, NULL, &none, err, sizeof(err)) && !none.gear_ok && none.ngear[0] == 0 && none.n[S3I_EMOTE] == 2);
    s3items_free(&none);
    CHECK(s3items_load(dir, "None = -1 , Other = 3", &none, err, sizeof(err)) && !none.gear_ok);  /* names don't fit */
    s3items_free(&none);
    snprintf(dir, sizeof(dir), "%s/nothing_here", root);
    CHECK(!s3items_load(dir, abil, &none, err, sizeof(err)) && none.ids[0] == NULL);
    /* two versions of one table, a damaged table */
    char cmd[2200];
    snprintf(cmd, sizeof(cmd), "cp -r '%s/rsdb' '%s/rsdb2' && cp '%s/rsdb/EmoteInfo.Product.c00.rstbl.byml.zs' "
             "'%s/rsdb2/EmoteInfo.Product.c10.rstbl.byml.zs' && cp -r '%s/rsdb' '%s/rsdb3' && "
             "printf 'xx' >> '%s/rsdb3/NamePlateBgInfo.Product.c00.rstbl.byml.zs'", root, root, root, root, root, root, root);
    CHECK(system(cmd) == 0);
    snprintf(dir, sizeof(dir), "%s/rsdb2", root);
    CHECK(!s3items_load(dir, abil, &none, err, sizeof(err)) && strstr(err, "more than one"));
    snprintf(dir, sizeof(dir), "%s/rsdb3", root);
    CHECK(!s3items_load(dir, abil, &none, err, sizeof(err)) && strstr(err, "unpack"));

    /* the BYML reader on every cut-off and damaged version of a table */
    u8 *raw = load(root, "rsdb_weapons.byml", &n);
    CHECK(raw != NULL);
    S3Byml y;
    CHECK(raw && s3byml_open(&y, raw, n));
    for (size_t cut = 0; raw && cut < n; cut++) {
        u8 *c = malloc(cut ? cut : 1);
        memcpy(c, raw, cut);
        int rows = 0;
        if (s3byml_open(&y, c, cut)) s3byml_rows(&y, count_row, &rows);
        free(c);
    }
    srand(5);
    for (int r = 0; raw && r < 3000; r++) {
        u8 *c = malloc(n);
        memcpy(c, raw, n);
        for (int k = 0; k < 1 + r % 4; k++) c[(size_t)rand() % n] = (u8)rand();
        int rows = 0;
        if (s3byml_open(&y, c, n)) s3byml_rows(&y, count_row, &rows);
        free(c);
    }
    free(raw);

    /* unlocking in a save */
    u8 *file = load(root, "splat3.dat", &n), *plain = NULL, *enc = NULL, *back = NULL;
    size_t pn, en, bn;
    CHECK(file && splat3_decode(t, file, n, &plain, &pn) == S3_OK);
    S3Work w = { plain, pn, &it, 1767225600 };
    CHECK(splat3_unlock_missing(&w, S3U_WEAPONS, &it) == 2);   /* 50, 2000 */
    CHECK(splat3_unlock_missing(&w, S3U_GEAR, &it) == 3);      /* head 1000, clothes 2000, shoes 3000 */
    CHECK(splat3_unlock_missing(&w, S3U_BANNERS, &it) == 2);
    CHECK(splat3_unlock_missing(&w, S3U_TITLES, &it) == 4);    /* adjective 2, subjects 1 to 3 */
    CHECK(splat3_unlock_missing(&w, S3U_EMOTES, &it) == 2);
    Field *f = NULL;
    int at = s3u_field(&w, "uw", &f);
    CHECK(at >= 0 && f[at].kind == FIELD_BOOL && strstr(f[at].label, "2 to add"));
    free(f);
    S3Work nw = { plain, pn, NULL, 0 };
    int c0 = MOD_SPLAT3.fields((const u8 *)&nw, sizeof(nw), 2, &f);
    CHECK(c0 == 1 && f[0].kind == FIELD_TEXT);  /* not set up */
    free(f);

    /* "Max all" in the group turns every unlock on */
    c0 = MOD_SPLAT3.fields((const u8 *)&w, sizeof(w), 2, &f);
    CHECK(c0 == 6 && field_bulk(f, c0) == 5);
    MOD_SPLAT3.apply((u8 *)&w, sizeof(w), 2, f, c0);
    free(f);
    for (int k = S3U_WEAPONS; k <= S3U_EMOTES; k++) CHECK(splat3_unlock_missing(&w, k, &it) == 0);
    CHECK(splat3_parse(w.plain, w.pn) && w.pn > pn);
    size_t after = w.pn;
    CHECK(splat3_unlock(&w, S3U_GEAR, &it, 5) == 0 && w.pn == after);   /* nothing more to add */
    c0 = MOD_SPLAT3.fields((const u8 *)&w, sizeof(w), 2, &f);
    CHECK(c0 == 6 && field_bulk_count(f, c0) == 0 && strcmp(f[1].text, "All owned") == 0);
    free(f);
    const char *mo[] = { "Money" };
    s64 money;
    CHECK(splat3_get(w.plain, w.pn, mo, 1, &money) && money == 1234567);
    CHECK(splat3_encode_checked(t, 99, w.plain, w.pn, &enc, &en) == S3_OK);
    CHECK(splat3_decode(t, enc, en, &back, &bn) == S3_OK && bn == w.pn && !memcmp(back, w.plain, bn));
    char outp[700];
    snprintf(outp, sizeof(outp), "%s/s3_unlocked.bin", root);
    FILE *o = fopen(outp, "wb");
    CHECK(o && fwrite(w.plain, 1, w.pn, o) == w.pn);
    if (o) fclose(o);

    /* random damage: stays in bounds, and a failed unlock changes nothing */
    srand(17);
    for (int r = 0; r < 300; r++) {
        u8 *src = load(root, "splat3.dat", &n), *pl = NULL;
        size_t pl_n;
        if (!src || splat3_decode(t, src, n, &pl, &pl_n) != S3_OK) { free(src); break; }
        free(src);
        S3Work fw = { pl, pl_n, &it, 1 };
        for (int k = 0; k < 1 + r % 5; k++) fw.plain[(size_t)rand() % fw.pn] = (u8)rand();
        if (r % 3 == 0) fw.pn = 8 + (size_t)rand() % (fw.pn - 8);
        for (int k = S3U_WEAPONS; k <= S3U_EMOTES; k++) {
            splat3_unlock_missing(&fw, k, &it);
            size_t before = fw.pn;
            u8 *bcopy = malloc(before);
            memcpy(bcopy, fw.plain, before);
            int a = splat3_unlock(&fw, k, &it, 1);
            if (a < 0) CHECK(fw.pn == before && !memcmp(fw.plain, bcopy, before));
            else if (a > 0) CHECK(splat3_parse(fw.plain, fw.pn));
            free(bcopy);
        }
        free(fw.plain);
    }
    free(w.plain);
    free(file);
    free(enc);
    free(back);
    s3items_free(&it);
}


/* ---------- Bloons TD 5 ---------- */

/* .NET's seeded Random (legacy Knuth generator), for BloonsCrypt's own checksum test vector. */
static void net_random_bytes(s32 seed, u8 *out, size_t n)
{
    const s32 MBIG = 2147483647, MSEED = 161803398;
    s32 sa[56] = { 0 };
    s32 mj = MSEED - (seed < 0 ? -seed : seed), mk = 1;
    sa[55] = mj;
    for (int i = 1; i < 55; i++) {
        int ii = (21 * i) % 55;
        sa[ii] = mk;
        mk = mj - mk;
        if (mk < 0) mk += MBIG;
        mj = sa[ii];
    }
    for (int k = 0; k < 4; k++)
        for (int i = 1; i < 56; i++) {
            sa[i] -= sa[1 + (i + 30) % 55];
            if (sa[i] < 0) sa[i] += MBIG;
        }
    int a = 0, b = 21;
    for (size_t i = 0; i < n; i++) {
        if (++a >= 56) a = 1;
        if (++b >= 56) b = 1;
        s32 r = sa[a] - sa[b];
        if (r == MBIG) r--;
        if (r < 0) r += MBIG;
        sa[a] = r;
        out[i] = (u8)r;
    }
}

static u8 *b5_file(const char *root, const char *name, size_t *n)
{
    char p[700];
    snprintf(p, sizeof(p), "%s/%s", root, name);
    FILE *f = fopen(p, "rb");
    if (!f) { *n = 0; return NULL; }
    u8 *b = malloc(1 << 20);
    *n = b ? fread(b, 1, 1 << 20, f) : 0;
    fclose(f);
    return b;
}

/* A DGDATA file around any text, the way the game writes it. */
static u8 *b5_wrap(const char *j, size_t n, size_t *outn)
{
    u8 *o = malloc(n + BTD5_HDR);
    char hex[9];
    snprintf(hex, sizeof(hex), "%08x", (unsigned)btd5_crc((const u8 *)j, n));
    memcpy(o, "DGDATA", 6);
    memcpy(o + 6, hex, 8);
    for (size_t i = 0; i < n; i++) o[BTD5_HDR + i] = (u8)((u8)j[i] + 21 + i % 6);
    *outn = n + BTD5_HDR;
    return o;
}

static int b5_unlock_all(Btd5Work *w)
{
    int changed = 0;
    for (int g = 0; g < MOD_BTD5.groups; g++) {
        Field *f = NULL;
        int n = MOD_BTD5.fields((u8 *)w, sizeof(*w), g, &f);
        if (n > 0) {
            int c = field_bulk(f, n);
            if (c > 0) MOD_BTD5.apply((u8 *)w, sizeof(*w), g, f, n);
            changed += c;
        }
        free(f);
    }
    return changed;
}

static const Field *b5_find(const Field *f, int n, const char *id)
{
    for (int i = 0; i < n; i++)
        if (!strcmp(f[i].id, id)) return &f[i];
    return NULL;
}

static bool b5_has(const Btd5Work *w, const char *s) { return strstr(w->j, s) != NULL; }

static void test_btd5(const char *root)
{
    /* The checksum, against BloonsCrypt's test vector. */
    u8 *rnd = malloc(0x5000);
    net_random_bytes(0x11223344, rnd, 0x5000);
    CHECK(btd5_crc(rnd, 0x5000) == 0x15f33004u);
    free(rnd);

    size_t n;
    u8 *raw = b5_file(root, "btd5.save", &n);
    CHECK(raw && n > 100);
    if (!raw) return;
    Btd5Work w;
    CHECK(btd5_decode(raw, n, &w) == BTD5_OK && !w.upper_hex);

    /* Unchanged text encodes back to the very same file. */
    u8 *out = NULL;
    size_t on = 0;
    CHECK(btd5_encode_checked(w.j, w.n, w.upper_hex, &out, &on) == BTD5_OK && on == n && !memcmp(out, raw, n));
    free(out);

    /* The fields this profile has. */
    Field *f = NULL;
    int k = MOD_BTD5.fields((u8 *)&w, sizeof(w), 0, &f);
    CHECK(k == 6);
    const Field *x = f ? b5_find(f, k, "mm") : NULL;
    CHECK(x && x->value == 150 && x->max == 9999999 && x->bulk);
    x = f ? b5_find(f, k, "rank") : NULL;
    CHECK(x && x->value == 2 && !x->bulk);
    x = f ? b5_find(f, k, "men") : NULL;
    CHECK(x && x->kind == FIELD_BOOL && x->value == 0 && !x->bulk);
    /* Mastery mode can't go on while no mastery level is unlocked. */
    if (x) {
        Field on1 = *x;
        on1.value = 1;
        on1.changed = true;
        MOD_BTD5.apply((u8 *)&w, sizeof(w), 0, &on1, 1);
        CHECK(b5_has(&w, "\"Enabled\":false"));
    }
    free(f);
    k = MOD_BTD5.fields((u8 *)&w, sizeof(w), 1, &f);
    CHECK(k == 3 && f && !strcmp(f[0].label, "Dart Monkey") && f[0].value == 50 && !strcmp(f[0].id, "x0:DartMonkey") &&
          !strcmp(f[2].label, "Bloonchipper"));
    /* A field whose tower moved is skipped. */
    if (k == 3) {
        Field moved = f[1];
        snprintf(moved.id, sizeof(moved.id), "x1:DartMonkey");
        moved.value = 777;
        moved.changed = true;
        MOD_BTD5.apply((u8 *)&w, sizeof(w), 1, &moved, 1);
        CHECK(!b5_has(&w, "777"));
    }
    free(f);
    k = MOD_BTD5.fields((u8 *)&w, sizeof(w), 2, &f);
    CHECK(k == 5 && f && f[0].kind == FIELD_BOOL && !strcmp(f[0].label, "All towers (2 locked)") &&
          !strcmp(f[1].label, "All upgrade paths (14 locked)") && !strcmp(f[2].label, "All tier 4 upgrades (2 locked)"));
    free(f);

    /* Unlock all, then every value is as expected and the rest is untouched. */
    int u = b5_unlock_all(&w);
    if (u != 11) printf("btd5 unlock changed %d\n", u);
    CHECK(u == 11);
    s64 v;
    CHECK(btd5_get_int(w.j, w.n, "Items.MonkeyMoney", &v) && v == 9999999);
    CHECK(btd5_get_int(w.j, w.n, "Items.Tokens", &v) && v == 99999);
    CHECK(btd5_get_int(w.j, w.n, "Mastery.UnlockedLevel", &v) && v == 5);
    CHECK(btd5_get_int(w.j, w.n, "Levels.Rank", &v) && v == 2);
    CHECK(b5_has(&w, "\"TestTower\":{\"PathA\":[false],\"PathB\":[false]}") && b5_has(&w, "\"UnlockAll\":false") &&
          b5_has(&w, "\"BypassRanks\":false") && b5_has(&w, "\"XP\":1.5") && b5_has(&w, "\"XP\":7"));
    CHECK(btd5_json_valid(w.j, w.n));
    k = MOD_BTD5.fields((u8 *)&w, sizeof(w), 2, &f);
    int texts = 0;
    for (int i = 0; i < k; i++) texts += f[i].kind == FIELD_TEXT && !strcmp(f[i].text, "Unlocked");
    CHECK(k == 5 && texts == 5);
    free(f);
    CHECK(b5_unlock_all(&w) == 0);
    /* Now mastery mode may go on. */
    k = MOD_BTD5.fields((u8 *)&w, sizeof(w), 0, &f);
    x = f ? b5_find(f, k, "men") : NULL;
    if (x) {
        Field on1 = *x;
        on1.value = 1;
        on1.changed = true;
        MOD_BTD5.apply((u8 *)&w, sizeof(w), 0, &on1, 1);
        CHECK(b5_has(&w, "\"Enabled\":true"));
        on1.value = 0;
        MOD_BTD5.apply((u8 *)&w, sizeof(w), 0, &on1, 1);
        CHECK(b5_has(&w, "\"Enabled\":false"));
    }
    free(f);
    CHECK(btd5_encode_checked(w.j, w.n, w.upper_hex, &out, &on) == BTD5_OK);
    char p[700];
    snprintf(p, sizeof(p), "%s/btd5_unlocked.save", root);
    FILE *fo = fopen(p, "wb");
    CHECK(fo && out && fwrite(out, 1, on, fo) == on);
    if (fo) fclose(fo);
    free(out);
    free(w.j);
    free(raw);

    /* Indented text and an upper-case checksum keep their form. */
    raw = b5_file(root, "btd5_indent.save", &n);
    CHECK(raw && btd5_decode(raw, n, &w) == BTD5_OK && w.upper_hex);
    if (raw && w.j) {
        CHECK(btd5_encode_checked(w.j, w.n, true, &out, &on) == BTD5_OK && on == n && !memcmp(out, raw, n));
        free(out);
        CHECK(b5_unlock_all(&w) == 11 && btd5_json_valid(w.j, w.n));
        CHECK(btd5_get_int(w.j, w.n, "Items.MonkeyMoney", &v) && v == 9999999);
    }
    free(w.j);
    free(raw);

    /* Files that must not open. */
    raw = b5_file(root, "btd5_bad.save", &n);
    CHECK(raw && btd5_decode(raw, n, &w) == BTD5_BAD_CHECK && !w.j);
    free(raw);
    raw = b5_file(root, "btd5_notjson.save", &n);
    CHECK(raw && btd5_decode(raw, n, &w) == BTD5_NOT_JSON && !w.j);
    free(raw);
    raw = b5_file(root, "btd5_array.save", &n);
    CHECK(raw && btd5_decode(raw, n, &w) == BTD5_NOT_JSON && !w.j);
    free(raw);
    raw = b5_file(root, "miitopia.sav", &n);
    CHECK(raw && btd5_decode(raw, n, &w) == BTD5_NOT_DGDATA && !btd5_is_dgdata(raw, n));
    free(raw);
    CHECK(btd5_decode((const u8 *)"DGDATA0000000", 13, &w) == BTD5_NOT_DGDATA);
    CHECK(btd5_decode((const u8 *)"DGDATA0000000g{}", 16, &w) == BTD5_NOT_DGDATA);
    CHECK(!btd5_json_valid("{\"a\":01}", 8) && !btd5_json_valid("{\"a\":1,}", 8) && !btd5_json_valid("{\"a\":\"\x01\"}", 8) &&
          btd5_json_valid("{\"a\":[1,-2.5e3,true,null,\"\\\"\"]}", 31));
    /* Deep nesting is refused, not followed. */
    {
        char deep[400];
        memset(deep, '[', 200);
        memset(deep + 200, ']', 200);
        CHECK(!btd5_json_valid(deep, 400));
    }

    /* Damaged profiles: every byte of the text changed in turn (with a fixed checksum) either fails
     * to open or opens, unlocks and stays valid. */
    const char *base = "{\"Items\":{\"MonkeyMoney\":150,\"Tokens\":3},\"Levels\":{\"Rank\":2,\"Towers\":[{\"Type\":\"DartMonkey\",\"XP\":5}]},"
                       "\"UnlockedTowers\":[true,false],\"UnlockedTowerLevelUps\":{\"DartMonkey\":{\"PathA\":[false],\"PathB\":[true]}},"
                       "\"SandboxUnlocked\":false,\"Mastery\":{\"UnlockedLevel\":0,\"Enabled\":false}}";
    size_t bl = strlen(base);
    static const char subs[] = "{}[]\",:0-.etfn \\a\x01";
    int opened = 0, bad = 0;
    char *t = malloc(bl + 1);
    for (size_t i = 0; i < bl; i++) {
        for (size_t s2 = 0; s2 < sizeof(subs) - 1; s2++) {
            memcpy(t, base, bl + 1);
            t[i] = subs[s2];
            size_t fn;
            u8 *file = b5_wrap(t, bl, &fn);
            if (btd5_decode(file, fn, &w) == BTD5_OK) {
                opened++;
                b5_unlock_all(&w);
                if (!btd5_json_valid(w.j, w.n)) bad++;
                free(w.j);
            }
            free(file);
        }
    }
    free(t);
    CHECK(opened > 100 && bad == 0);
}

static void test_jpeg_size(void)
{
    static const u8 ok[] = { 0xFF, 0xD8, 1, 2, 0xFF, 0xD9, 0, 0, 0 };
    static const u8 min[] = { 0xFF, 0xD8, 0xFF, 0xD9 };
    static const u8 noend[] = { 0xFF, 0xD8, 1, 2, 3, 4 };
    static const u8 png[] = { 0x89, 'P', 'N', 'G', 0xFF, 0xD9 };
    CHECK(saves_jpeg_size(ok, sizeof(ok)) == 6);
    CHECK(saves_jpeg_size(min, sizeof(min)) == 4);
    CHECK(saves_jpeg_size(min, 3) == 0);
    CHECK(saves_jpeg_size(noend, sizeof(noend)) == 0);
    CHECK(saves_jpeg_size(png, sizeof(png)) == 0);
    CHECK(saves_jpeg_size(ok, 0) == 0);
    u8 *big = calloc(1, 0x20000);
    if (big) {
        big[0] = 0xFF; big[1] = 0xD8; big[5000] = 0xFF; big[5001] = 0xD9;
        CHECK(saves_jpeg_size(big, 0x20000) == 5002);
        free(big);
    }
    printf("jpeg_size ok\n");
}

static void put_be32(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }

/* A PNG start (signature + IHDR) of w x h; enough for pics_dims_ok. */
static size_t fake_png(u8 *b, u32 w, u32 h)
{
    static const u8 SIG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    memset(b, 0, 33);
    memcpy(b, SIG, 8);
    put_be32(b + 8, 13);
    memcpy(b + 12, "IHDR", 4);
    put_be32(b + 16, w);
    put_be32(b + 20, h);
    b[24] = 8; b[25] = 6;
    return 33;
}

static void test_pictures(void)
{
    char k[96];
    pics_key("Korok Seed", k, sizeof(k)); CHECK(!strcmp(k, "korok_seed"));
    pics_key("  Bomb Flower!! ", k, sizeof(k)); CHECK(!strcmp(k, "bomb_flower"));
    pics_key("Item_Fruit_A", k, sizeof(k)); CHECK(!strcmp(k, "item_fruit_a"));
    pics_key("../../etc/passwd", k, sizeof(k)); CHECK(!strcmp(k, "etc_passwd"));
    pics_key("Pok\xc3\xa9 Ball", k, sizeof(k)); CHECK(!strcmp(k, "pok_ball"));
    pics_key(NULL, k, sizeof(k)); CHECK(k[0] == '\0');
    pics_key("abcdef", k, 4); CHECK(!strcmp(k, "abc"));
    char longin[300];
    memset(longin, 'a', sizeof(longin) - 1);
    longin[sizeof(longin) - 1] = '\0';
    pics_key(longin, k, sizeof(k)); CHECK(strlen(k) == 80);

    u8 b[64];
    size_t n = fake_png(b, 64, 64);
    CHECK(pics_dims_ok(b, n, 1024));
    CHECK(!pics_dims_ok(b, 20, 1024));
    fake_png(b, 4096, 64); CHECK(!pics_dims_ok(b, n, 1024));
    fake_png(b, 0, 64); CHECK(!pics_dims_ok(b, n, 1024));
    fake_png(b, 0xFFFFFFFFu, 0xFFFFFFFFu); CHECK(!pics_dims_ok(b, n, 1024));
    /* JPEG: SOI, an APP0 segment, then SOF0 with 100 x 50 */
    static const u8 jpg[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 1, 2, 0xFF, 0xC0, 0, 11, 8, 0, 50, 0, 100, 3, 1, 1, 1 };
    CHECK(pics_dims_ok(jpg, sizeof(jpg), 1024));
    CHECK(!pics_dims_ok(jpg, sizeof(jpg), 64));
    CHECK(!pics_dims_ok(jpg, 12, 1024));
    static const u8 jbad[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0xFF, 0xFF, 1, 2 };   /* length past the end */
    CHECK(!pics_dims_ok(jbad, sizeof(jbad), 1024));
    static const u8 jsos[] = { 0xFF, 0xD8, 0xFF, 0xDA, 0, 2 };               /* data before a frame header */
    CHECK(!pics_dims_ok(jsos, sizeof(jsos), 1024));
    CHECK(!pics_dims_ok(NULL, 0, 1024));

    /* A pictures folder for a made-up game */
    char dir[PATH_LEN];
    snprintf(dir, sizeof(dir), "%s/pictures", plat_app_dir());
    mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/pictures/0100000000AB0000", plat_app_dir());
    mkdir(dir, 0755);
    char path[PATH_LEN + 32];
    snprintf(path, sizeof(path), "%s/korok_seed.png", dir);
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(b, 1, fake_png(b, 32, 32), f); fclose(f); }
    snprintf(path, sizeof(path), "%s/too_big.png", dir);
    f = fopen(path, "wb");
    if (f) { fwrite(b, 1, fake_png(b, 5000, 32), f); fclose(f); }
    pics_open(0x0100000000AB0000ULL);
    CHECK(pics_any());
    int a = pics_find("Item_Korok", "Korok Seed");
    CHECK(a >= PIC_ID_BASE);
    CHECK(pics_find(NULL, "korok seed") == a);
    CHECK(pics_find("Too Big", NULL) == -1);
    CHECK(pics_find("nothing", "") == -1);
    CHECK(pics_find("a:Korok_Seed", "") == a && pics_find("12:korok_seed", NULL) == a);   /* the part after the ':' */
    size_t sz = 0;
    CHECK(pics_bytes(a, &sz) != NULL && sz == 33);
    CHECK(pics_bytes(PIC_ID_BASE + 9999, &sz) == NULL);
    pics_close();
    CHECK(!pics_any() && pics_find(NULL, "korok seed") == -1);
    pics_open(0x0100000000CD0000ULL);
    CHECK(!pics_any());
    pics_close();

    /* Grids only where the game shows an inventory */
    CHECK(layout_shape("Tears of the Kingdom", "Materials") == UI_SHAPE_SLOTS);
    CHECK(layout_shape("Tears of the Kingdom", "Add arrows") == UI_SHAPE_SLOTS);
    CHECK(layout_shape("Tears of the Kingdom", "Rupees, hearts, stamina and battery") < 0);
    CHECK(layout_shape("Breath of the Wild", "Materials, food and arrows") == UI_SHAPE_SLOTS);
    CHECK(layout_shape("Breath of the Wild", "Rupees, hearts and stamina") < 0);
    CHECK(layout_shape("Hollow Knight", "Charms") == UI_SHAPE_CHARMS);
    CHECK(layout_shape("Hollow Knight", "Spells and abilities") < 0);
    CHECK(layout_shape("Super Mario Odyssey", "Outfits") == UI_SHAPE_CARDS);
    CHECK(layout_shape("Super Mario Odyssey", "Coins") < 0);
    CHECK(layout_shape("Undertale", "Items") < 0);
    CHECK(layout_shape("Animal Crossing: New Horizons", "DIY recipes") < 0);
    CHECK(layout_shape("Celeste", "Stats") < 0);
    CHECK(layout_shape(NULL, "Materials") < 0 && layout_shape("Tears of the Kingdom", NULL) < 0);
    printf("pictures ok\n");
}


extern int host_game_opens;

static const u8 *px_at(const u8 *rgba, int w, int x, int y) { return rgba + ((size_t)y * w + x) * 4; }

/* One picture from the made-up game files: size, a clear corner, the light centre, the colour ring. */
static void check_art(const char *id, int ew, int eh, int rx, int ry, int r, int g, int b)
{
    int a = art_find(id), w = 0, h = 0;
    CHECK(a >= ART_ID_BASE);
    if (a < 0) { printf("  no picture for %s\n", id); return; }
    art_new_frame();
    const u8 *px = art_rgba(a, &w, &h);
    CHECK(px != NULL);
    if (!px) { printf("  %s didn't decode\n", id); return; }
    CHECK(w == ew && h == eh);
    if (w != ew || h != eh) { printf("  %s is %dx%d\n", id, w, h); return; }
    CHECK(px_at(px, w, 0, 0)[3] == 0);
    const u8 *c = px_at(px, w, w / 2, h / 2);
    CHECK(c[0] > 200 && c[1] > 200 && c[3] == 255);
    const u8 *ring = px_at(px, w, rx, ry);
    bool near = abs(ring[0] - r) <= 12 && abs(ring[1] - g) <= 12 && abs(ring[2] - b) <= 12 && ring[3] == 255;
    CHECK(near);
    if (!near) printf("  %s ring %d,%d,%d,%d\n", id, ring[0], ring[1], ring[2], ring[3]);
    int w2, h2;
    CHECK(art_rgba(a, &w2, &h2) == px);    /* kept: no second decode */
}

static void test_art(const char *root)
{
    (void)root;
    /* Yaz0: "ab", then 4 bytes from 2 back */
    static const u8 yz[] = { 'Y', 'a', 'z', '0', 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0xC0, 'a', 'b', 0x20, 0x01 };
    u8 *o;
    size_t on;
    CHECK(yaz0_decode(yz, sizeof(yz), &o, &on, 64) && on == 6 && !memcmp(o, "ababab", 6));
    free(o);
    CHECK(!yaz0_decode(yz, sizeof(yz), &o, &on, 5) && !o);              /* bigger than allowed */
    CHECK(!yaz0_decode(yz, sizeof(yz) - 1, &o, &on, 64) && !o);         /* cut short */
    u8 yb[sizeof(yz)];
    memcpy(yb, yz, sizeof(yz));
    yb[20] = 0x05;                                                       /* reaches before the start */
    CHECK(!yaz0_decode(yb, sizeof(yb), &o, &on, 64) && !o);
    u8 src[64] = { 0 }, dst[64];
    CHECK(!tex_deswizzle(src, sizeof(src), dst, 4, 4, 4, 0));          /* needs a whole 512-byte GOB */
    CHECK(!tex_deswizzle(src, sizeof(src), dst, 1, 1, 4, 6));          /* block height past 32 */
    int w = 4, h = 2;
    u8 big[4 * 2 * 4];
    memset(big, 200, sizeof(big));
    u8 *sm = tex_shrink(big, &w, &h, 2);
    CHECK(sm && w == 2 && h == 1 && sm[0] == 200);
    free(sm);

    /* Some Other Game has no game files on the "console" */
    CHECK(!art_open(0x0100ABCDEF000000ull) && art_count() == 0 && art_find("a:Item_Fruit_A") < 0);
    art_close();

    /* BOTW: UI/StockItem/<actor>.sbitemico */
    CHECK(art_open(0x01007EF00011E000ull));
    CHECK(art_count() == 4);
    check_art("a:Item_Fruit_A", 64, 64, 32, 10, 220, 60, 60);           /* BC1 */
    check_art("3:NormalArrow", 40, 36, 32, 17, 90, 160, 230);           /* RGBA8, not a multiple of a GOB */
    check_art("a:Weapon_Sword_070", 80, 80, 25, 40, 170, 120, 240);    /* BC3, 160 shrunk to 80 */
    CHECK(art_find("a:Obj_KorokNuts") < 0);                             /* not under UI */
    CHECK(art_find("a:item_fruit_a") == art_find("a:Item_Fruit_A"));
    int bad = art_find("a:Item_Cook_A_01"), bw, bh;
    CHECK(bad >= 0);
    art_new_frame();
    CHECK(!art_rgba(bad, &bw, &bh) && !art_rgba(bad, &bw, &bh));       /* broken file: letter tile */
    CHECK(!art_rgba(ART_ID_BASE - 1, &bw, &bh) && !art_rgba(ART_ID_BASE + 999, &bw, &bh));
    art_close();
    CHECK(host_game_opens == 0);

    /* TOTK: zstd with a dictionary, an icon archive and a BNTX holding two pictures */
    CHECK(art_open(0x0100F2C0115B6000ull));
    CHECK(art_count() == 6);                                             /* and the two-picture file itself */
    check_art("a:LightBall_Small", 64, 64, 32, 10, 250, 220, 90);
    check_art("0:BombFruit", 48, 48, 24, 6, 90, 200, 120);
    check_art("a:Item_Cook_C_17", 64, 64, 32, 10, 240, 150, 70);
    check_art("2:Obj_KorokNuts", 32, 32, 24, 16, 200, 170, 90);
    check_art("1:Obj_WarpDLC", 32, 32, 16, 5, 100, 220, 220);
    /* the decode budget: three new pictures a frame */
    art_close();
    CHECK(art_open(0x0100F2C0115B6000ull));
    art_new_frame();
    int got = 0;
    const char *ids[] = { "LightBall_Small", "BombFruit", "Item_Cook_C_17", "Obj_KorokNuts", "Obj_WarpDLC" };
    for (int i = 0; i < 5; i++) if (art_rgba(art_find(ids[i]), &bw, &bh)) got++;
    CHECK(got == 3);
    art_close();
    art_close();                                                        /* twice is fine */
    CHECK(host_game_opens == 0);
    printf("art ok\n");
}

/* Game menu looks: each editor title finds its look, the theme comes back after, nesting is counted,
 * the Simple setting turns them off, and tab taps stay in range. */
static void test_skin(void)
{
    static const struct { const char *title, *name; int nav; } want[] = {
        { "Super Mario Odyssey", "odyssey", SKIN_NAV_TABS }, { "Mario Kart 8 Deluxe", "mariokart", SKIN_NAV_TABS },
        { "Breath of the Wild", "zelda-botw", SKIN_NAV_TABS }, { "Tears of the Kingdom", "zelda-totk", SKIN_NAV_TABS },
        { "Hyrule Warriors: Definitive Edition", "zelda-hw", SKIN_NAV_TABS },
        { "Splatoon 2", "splatoon2", SKIN_NAV_TABS }, { "Splatoon 3", "splatoon3", SKIN_NAV_TABS },
        { "Miitopia", "miitopia", SKIN_NAV_TABS }, { "Tomodachi Life", "tomodachi", SKIN_NAV_TABS },
        { "Super Mario Bros. Wonder", "wonder", SKIN_NAV_TABS }, { "Luigi's Mansion 2 HD", "luigi", SKIN_NAV_TABS },
        { "Paper Mario: The Origami King", "papermario", SKIN_NAV_TABS },
        { "Super Smash Bros. Ultimate", "smash", SKIN_NAV_TABS }, { "Celeste", "celeste", SKIN_NAV_TABS },
        { "Undertale", "undertale", SKIN_NAV_MENU }, { "Bloons TD 5", "bloons", SKIN_NAV_TABS },
        { "Animal Crossing: New Horizons", "acnh", SKIN_NAV_APPS }, { "Hollow Knight", "hollowknight", SKIN_NAV_TABS },
        { "Pokemon", "pokemon", SKIN_NAV_TABS },
    };
    bool was = g_set.game_menus;
    g_set.game_menus = true;
    Theme before = T;
    for (size_t i = 0; i < sizeof(want) / sizeof(*want); i++) {
        skin_enter(want[i].title);
        CHECK(skin_active() && skin_name() && !strcmp(skin_name(), want[i].name) && skin_nav() == want[i].nav);
        skin_enter("Celeste");                        /* nested: the outer look stays */
        CHECK(skin_name() && !strcmp(skin_name(), want[i].name));
        skin_leave();
        CHECK(skin_active());
        skin_leave();
        CHECK(!skin_active() && !memcmp(&T, &before, sizeof(T)));
    }
    skin_enter("Some Other Game");
    CHECK(!skin_active() && skin_nav() == SKIN_NAV_MENU && !memcmp(&T, &before, sizeof(T)));
    skin_leave();
    skin_leave();                                     /* an extra leave does nothing */
    skin_enter(NULL);
    CHECK(!skin_active());
    skin_leave();
    g_set.game_menus = false;                         /* Simple */
    skin_enter("Super Mario Odyssey");
    CHECK(!skin_active() && !memcmp(&T, &before, sizeof(T)));
    skin_leave();
    g_set.game_menus = true;
    /* tab taps: every answer is a page, prev, next or none */
    static const char *const names[] = { "One", "Two", "Three" };
    const char *games[] = { "Super Mario Odyssey", "Splatoon 3", "Pokemon" };
    for (int gi = 0; gi < 3; gi++) {
        skin_enter(games[gi]);
        for (int y = -10; y < 760; y += 7)
            for (int x = -10; x < 1300; x += 13) {
                int t = skin_tabs_hit(names, 3, 1, x, y);
                CHECK(t == SKIN_TAB_NONE || t == SKIN_TAB_PREV || t == SKIN_TAB_NEXT || (t >= 0 && t < 3));
            }
        CHECK(skin_tabs_hit(names, 0, 0, 640, TOPBAR_H + 30) == SKIN_TAB_NONE);
        skin_leave();
    }
    CHECK(skin_tabs_hit(names, 3, 1, 640, TOPBAR_H + 30) == SKIN_TAB_NONE);   /* no look: no tabs */
    g_set.game_menus = was;
    printf("skin ok\n");
}

/* 0.16.0 editors, on small saves built here (the real ones were checked with tools in tests/). */
static void put_s(u8 *p, size_t *o, const char *s)
{
    size_t l = strlen(s);
    p[(*o)++] = 'S';
    put32(p + *o, (u32)l); *o += 4;
    memcpy(p + *o, s, l); *o += l;
}

static int edit_one(const GameMod *m, const u8 *b, size_t n, int g, const char *id, s64 v, u8 **out, size_t *outn)
{
    u8 *w; size_t wn; char err[160];
    *out = NULL;
    *outn = 0;
    if (!game_open(m, b, n, &w, &wn, err, sizeof(err))) return -2;
    Field *f = NULL;
    int c = m->fields(w, wn, g, &f), k = 0;
    while (k < c && strcmp(f[k].id, id)) k++;
    int missed = -3;
    if (k < c) {
        f[k].value = v;
        f[k].changed = true;
        missed = game_apply(m, w, wn, g, f, c);
        if (!game_build(m, w, wn, out, outn, err, sizeof(err))) missed = -4;
    }
    free(f);
    free(w);
    return missed;
}

static s64 field_of(const GameMod *m, const u8 *b, size_t n, int g, const char *id)
{
    u8 *w; size_t wn; char err[160];
    if (!game_open(m, b, n, &w, &wn, err, sizeof(err))) return -1;
    Field *f = NULL;
    int c = m->fields(w, wn, g, &f);
    s64 v = -1;
    for (int k = 0; k < c; k++) if (!strcmp(f[k].id, id)) v = f[k].value;
    free(f);
    free(w);
    return v;
}

static void test_new16(void)
{
    /* CRC-16/ARC and Adler-32 check values */
    CHECK(lgpe_crc16((const u8 *)"123456789", 9) == 0xBB3D);
    CHECK(hades_adler32((const u8 *)"Wikipedia", 9) == 0x11E60398u);

    /* Let's Go: an empty save with one Potion, money and correct checksums */
    u8 *lg = calloc(1, LGPE_SIZE);
    CHECK(lg != NULL);
    if (lg) {
        static const u32 len[21] = { 0xD90, 0x200, 0x168, 0x1800, 0x20E8, 0x930, 0x4, 0x130, 0x12, 0x3F7A0, 0x8,
                                     0xE90, 0x10A4, 0xF0, 0x6010, 0x200, 0x98, 0x68, 0x69780, 0xB0, 0x940 };
        for (int i = 0; i < 21; i++) { put32(lg + 0xB8614 + i * 8, len[i]); put16(lg + 0xB8618 + i * 8, (u16)i); }
        put32(lg + 0xB8610, 0x42454546u);
        put32(lg + 0, 17u | (3u << 15));
        put32(lg + 0x4C04, 500);
        char err[160];
        CHECK(!MOD_LGPE.check(lg, LGPE_SIZE, err, sizeof(err)));   /* checksums not written yet */
        lgpe_fix(lg, LGPE_SIZE);
        CHECK(MOD_LGPE.check(lg, LGPE_SIZE, err, sizeof(err)));
        u8 *o; size_t on;
        CHECK(edit_one(&MOD_LGPE, lg, LGPE_SIZE, 0, "m", 9999999, &o, &on) == 0);
        if (on == LGPE_SIZE) { CHECK(le32(o + 0x4C04) == 9999999 && MOD_LGPE.check(o, on, err, sizeof(err))); free(o); }
        CHECK(edit_one(&MOD_LGPE, lg, LGPE_SIZE, 1, "a", 1, &o, &on) == 0);
        if (on == LGPE_SIZE) {
            int have = 0;
            for (int s = 0; s < 60; s++) if (le32(o + s * 4)) have++;
            CHECK(have == LGPE_NMED && (le32(o) >> 15 & 0x3FF) == 3 && (le32(o + 4) >> 15 & 0x3FF) == 999);
            CHECK(MOD_LGPE.check(o, on, err, sizeof(err)));
            free(o);
        }
        lg[0x4C04] ^= 1;
        CHECK(!MOD_LGPE.check(lg, LGPE_SIZE, err, sizeof(err)));
        free(lg);
    }

    /* Hades: SGB1 header, then GameState.Resources = { Gems = 5 } as literal-only LZ4 */
    u8 raw[256], file[512];
    size_t r = 0;
    raw[r++] = 1;
    raw[r++] = 'T'; put32(raw + r, 0); put32(raw + r + 4, 1); r += 8;
    put_s(raw, &r, "GameState");
    raw[r++] = 'T'; put32(raw + r, 0); put32(raw + r + 4, 1); r += 8;
    put_s(raw, &r, "Resources");
    raw[r++] = 'T'; put32(raw + r, 0); put32(raw + r + 4, 1); r += 8;
    put_s(raw, &r, "Gems");
    raw[r++] = 'N';
    double five = 5;
    memcpy(raw + r, &five, 8); r += 8;
    size_t o = 0;
    memcpy(file, "SGB1", 4); o = 8;
    put32(file + o, 16); o += 4;
    memset(file + o, 0, 8); o += 8;
    put32(file + o, 4); memcpy(file + o + 4, "Home", 4); o += 8;
    memset(file + o, 0, 14); o += 14;
    put32(file + o, 0); o += 4;                                /* no lua keys */
    put32(file + o, 1); file[o + 4] = 'A'; o += 5;
    put32(file + o, 1); file[o + 4] = 'B'; o += 5;
    size_t lenat = o;
    o += 4;
    size_t lz = o;
    file[o++] = 0xF0;
    size_t ext = r - 15;
    while (ext >= 255) { file[o++] = 255; ext -= 255; }
    file[o++] = (u8)ext;
    memcpy(file + o, raw, r); o += r;
    put32(file + lenat, (u32)(o - lz));
    put32(file + 4, hades_adler32(file + 8, o - 8));
    char err[160];
    CHECK(MOD_HADES.check(file, o, err, sizeof(err)));
    CHECK(field_of(&MOD_HADES, file, o, 0, "Gems") == 5);
    CHECK(field_of(&MOD_HADES, file, o, 0, "MetaPoints") == 0);
    u8 *out; size_t outn;
    CHECK(edit_one(&MOD_HADES, file, o, 0, "Gems", 777, &out, &outn) == 0);
    if (outn > 8) {
        CHECK(MOD_HADES.check(out, outn, err, sizeof(err)) && field_of(&MOD_HADES, out, outn, 0, "Gems") == 777);
        free(out);
    }
    CHECK(edit_one(&MOD_HADES, file, o, 0, "SuperGems", 12, &out, &outn) == 0);   /* a key that isn't there */
    if (outn > 8) {
        CHECK(field_of(&MOD_HADES, out, outn, 0, "SuperGems") == 12 && field_of(&MOD_HADES, out, outn, 0, "Gems") == 5);
        free(out);
    }
    /* unchanged: written back as it was */
    {
        u8 *w; size_t wn;
        if (game_open(&MOD_HADES, file, o, &w, &wn, err, sizeof(err))) {
            CHECK(game_build(&MOD_HADES, w, wn, &out, &outn, err, sizeof(err)) && outn == o && !memcmp(out, file, o));
            free(out);
            free(w);
        } else CHECK(0);
    }
    /* a cut or changed file is refused, and every cut length is handled */
    for (size_t cut = 0; cut < o; cut++) { CHECK(!MOD_HADES.check(file, cut, err, sizeof(err))); }
    file[o - 3] ^= 0x20;
    CHECK(!MOD_HADES.check(file, o, err, sizeof(err)));

    /* Moonlighter: gold in the second slot, an empty first slot */
    const char *ml = "{\"gameSlots\":[null,{\"gameType\":\"Normal\",\"willGold\":12}],\"x\":1}";
    CHECK(MOD_MOONLIGHTER.check((const u8 *)ml, strlen(ml), err, sizeof(err)));
    CHECK(edit_one(&MOD_MOONLIGHTER, (const u8 *)ml, strlen(ml), 0, "g1", 4000000, &out, &outn) == 0);
    if (outn) {
        const char *want = "{\"gameSlots\":[null,{\"gameType\":\"Normal\",\"willGold\":4000000}],\"x\":1}";
        CHECK(outn == strlen(want) && !memcmp(out, want, outn));
        free(out);
    }
    CHECK(!MOD_MOONLIGHTER.check((const u8 *)"{\"gameSlots\":[null]}", 20, err, sizeof(err)));
    printf("new16 ok\n");
}

/* Expects one edit of a named-value save to give exactly want (n bytes). */
static void nv_case(const GameMod *m, const char *in, size_t inn, const char *id, s64 v, const char *want, size_t wantn)
{
    u8 *out = NULL;
    size_t outn = 0;
    CHECK(edit_one(m, (const u8 *)in, inn, 0, id, v, &out, &outn) == 0);
    CHECK(outn == wantn && out && !memcmp(out, want, wantn));
    if (outn != wantn || !out || memcmp(out, want, wantn)) printf("  nv_case %s %s: got %zu bytes\n", m->title, id, outn);
    free(out);
}

static void test_named(void)
{
    char err[200];
    u8 *w, *o;
    size_t wn, on;
    /* XML attribute, longer and shorter */
    const char *cad = "<COH>\n\t<player0 a=\"1\" numCoins=\"956\" numDiamonds=\"37\"/>\n</COH>";
    nv_case(&MOD_NV_CADENCE, cad, strlen(cad), "n0_0", 1234,
            "<COH>\n\t<player0 a=\"1\" numCoins=\"1234\" numDiamonds=\"37\"/>\n</COH>", strlen(cad) + 1);
    /* above the limit: not written */
    u8 *big = NULL; size_t bign = 0;
    CHECK(edit_one(&MOD_NV_CADENCE, (const u8 *)cad, strlen(cad), 0, "n0_0", 123456, &big, &bign) != 0);
    free(big);
    nv_case(&MOD_NV_CADENCE, cad, strlen(cad), "n1_0", 5,
            "<COH>\n\t<player0 a=\"1\" numCoins=\"956\" numDiamonds=\"5\"/>\n</COH>", strlen(cad) - 1);
    /* an unchanged file comes back byte for byte */
    CHECK(game_open(&MOD_NV_CADENCE, (const u8 *)cad, strlen(cad), &w, &wn, err, sizeof(err)));
    CHECK(game_build(&MOD_NV_CADENCE, w, wn, &o, &on, err, sizeof(err)) && on == strlen(cad) && !memcmp(o, cad, on));
    free(w); free(o);
    /* a name that appears twice isn't guessed at; a name inside another name isn't matched */
    const char *two = "<COH><p numCoins=\"1\"/><q numCoins=\"2\" xnumDiamonds=\"3\"/></COH>";
    CHECK(!MOD_NV_CADENCE.check((const u8 *)two, strlen(two), err, sizeof(err)));
    /* JSON: a quoted number stays quoted, "defcoins" isn't "coins" */
    const char *ttr = "{\"defcoins\":\"true\", \"coins\":\"739749\", \"x\":\"1\"}";
    nv_case(&MOD_NV_TTR, ttr, strlen(ttr), "n0_0", 7, "{\"defcoins\":\"true\", \"coins\":\"7\", \"x\":\"1\"}", strlen(ttr) - 5);
    /* JSON: the first one after "PLY" */
    const char *ch = "{\"GMM\":{\"mGil\":1},\"PLY\":{\"mParam\":[{\"mGil\":999999},{\"mGil\":0}]}}";
    CHECK(field_of(&MOD_NV_CHOCOBO, (const u8 *)ch, strlen(ch), 0, "n0_0") == 999999);
    nv_case(&MOD_NV_CHOCOBO, ch, strlen(ch), "n0_0", 10, "{\"GMM\":{\"mGil\":1},\"PLY\":{\"mParam\":[{\"mGil\":10},{\"mGil\":0}]}}", strlen(ch) - 4);
    /* key="99.000000" lines keep their decimals; "key" isn't "silver_key" */
    const char *dt = "[save]\r\nsilver_key=\"3.000000\"\r\nkey=\"99.000000\"\r\ndrop_dragoncoin=\"5.000000\"\r\n";
    nv_case(&MOD_NV_DEMONSTIER, dt, strlen(dt), "n1_0", 7,
            "[save]\r\nsilver_key=\"3.000000\"\r\nkey=\"7.000000\"\r\ndrop_dragoncoin=\"5.000000\"\r\n", strlen(dt) - 1);
    CHECK(field_of(&MOD_NV_DEMONSTIER, (const u8 *)dt, strlen(dt), 0, "n2_0") == 3);
    /* a value with a fraction isn't shown as a whole number */
    const char *frac = "[save]\nkey=\"2.500000\"\n";
    CHECK(!MOD_NV_DEMONSTIER.check((const u8 *)frac, strlen(frac), err, sizeof(err)));
    /* zero-padded key=value save: slots in use only, the same size again */
    char sk[64];
    memset(sk, 0, sizeof(sk));
    const char *skt = "YCFS=1\nuPlayerMoney_1=11035\nuPlayerMoney_2=0\n";
    memcpy(sk, skt, strlen(skt));
    CHECK(field_of(&MOD_NV_SKTT, (const u8 *)sk, sizeof(sk), 0, "n0_2") == -1);
    char want[64];
    memset(want, 0, sizeof(want));
    memcpy(want, "YCFS=1\nuPlayerMoney_1=999999\nuPlayerMoney_2=0\n", 46);
    nv_case(&MOD_NV_SKTT, sk, sizeof(sk), "n0_1", 999999, want, sizeof(want));
    /* ... and a value that would no longer fit in the padded size isn't written */
    const char *tt = "YCFS=1\nuPlayerMoney_1=5\n";
    char tight[27];
    memset(tight, 0, sizeof(tight));
    memcpy(tight, tt, strlen(tt)); /* 24 bytes of text and 3 of padding: 999999 needs 5 more */
    CHECK(strlen(tt) + 3 == sizeof(tight));
    u8 *out = NULL; size_t outn = 0;
    CHECK(edit_one(&MOD_NV_SKTT, (const u8 *)tight, sizeof(tight), 0, "n0_1", 999999, &out, &outn) != 0);
    free(out);
    /* gold can't be set to 0: that save would read as empty and the file would no longer open */
    {
        u8 *w0 = NULL; size_t wn0 = 0; Field *f0 = NULL;
        CHECK(game_open(&MOD_NV_SKTT, (const u8 *)sk, sizeof(sk), &w0, &wn0, err, sizeof(err)));
        int c0 = MOD_NV_SKTT.fields(w0, wn0, 0, &f0);
        CHECK(c0 == 1 && f0 && f0[0].min == 1);
        free(f0); free(w0);
        out = NULL; outn = 0;
        CHECK(edit_one(&MOD_NV_SKTT, (const u8 *)sk, sizeof(sk), 0, "n0_1", 0, &out, &outn) != 0);
        free(out);
    }
    /* XML elements: every one for ALL */
    const char *kr = "<NchSaveDataStruct><C><NurturePoint>1</NurturePoint></C><C><NurturePoint>22</NurturePoint></C></NchSaveDataStruct>";
    nv_case(&MOD_NV_KRCS, kr, strlen(kr), "n0_0", 300,
            "<NchSaveDataStruct><C><NurturePoint>300</NurturePoint></C><C><NurturePoint>300</NurturePoint></C></NchSaveDataStruct>", strlen(kr) + 3);
    /* NUL inside the text, a missing signature, a cut file: refused, never read past the end */
    const char *rr = "<UserProfile><coins>5</coins></UserProfile>";
    CHECK(MOD_NV_ROR2.check((const u8 *)rr, strlen(rr), err, sizeof(err)));
    for (size_t cut = 0; cut < strlen(rr); cut++) {
        u8 *c = malloc(cut ? cut : 1);
        memcpy(c, rr, cut);
        if (MOD_NV_ROR2.check(c, cut, err, sizeof(err))) {
            CHECK(game_open(&MOD_NV_ROR2, c, cut, &w, &wn, err, sizeof(err)));
            Field *f = NULL;
            int k = MOD_NV_ROR2.fields(w, wn, 0, &f);
            CHECK(k >= 0);
            free(f); free(w);
        }
        free(c);
    }
    char nul[64];
    memcpy(nul, rr, strlen(rr));
    nul[3] = 0;
    CHECK(!MOD_NV_ROR2.check((const u8 *)nul, strlen(rr), err, sizeof(err)));
    CHECK(!MOD_NV_BLEED.check((const u8 *)rr, strlen(rr), err, sizeof(err)));
    /* a damaged work copy is refused by build */
    u8 junk[20] = "XXXX";
    CHECK(!MOD_NV_ROR2.build(junk, sizeof(junk), &o, &on, err, sizeof(err)));
    /* every game in the list has a note that names its file and a kind */
    for (int k = GAME_OTHER; k <= GAME_LAST; k++) {
        const char *files = NULL;
        if (named_mod((GameKind)k, &files)) { CHECK(files && *files && named_note((GameKind)k) && game_has_collectables((GameKind)k)); }
    }
    CHECK(game_kind(0x010076D00E4BA000ull, NULL) == GAME_ROR2);
    printf("named ok\n");
}

static size_t ue_put(u8 *p, const char *s) { size_t l = strlen(s) + 1; put32(p, (u32)l); memcpy(p + 4, s, l); return 4 + l; }
/* name IntProperty 4 0 [guid byte] value */
static size_t int_put(u8 *p, const char *name, s32 v, bool ue4)
{
    size_t n = ue_put(p, name);
    n += ue_put(p + n, "IntProperty");
    put32(p + n, 4); put32(p + n + 4, 0); n += 8;
    if (ue4) p[n++] = 0;
    put32(p + n, (u32)v);
    return n + 4;
}
static size_t hat_entry(u8 *p, u32 mk, const char *path)
{
    memset(p, 0, 34);
    put32(p, mk);
    size_t l = strlen(path);
    put16(p + 32, (u16)l);
    memcpy(p + 34, path, l + 1);
    return 35 + l;
}

static void test_more(void)
{
    char err[200];
    u8 *w, *o;
    size_t wn, on;
    /* ---- A Hat in Time: an archive with a directory, an .ini and one slot ---- */
    static u8 hat[4096];
    static const u8 mg[8] = { 0x13, 0x22, 0xb2, 0xe5, 0xa8, 0x04, 0x10, 0xdc };
    size_t n = 0;
    memcpy(hat, mg, 8); n = 8;
    n += hat_entry(hat + n, 0xB220A401u, "/Config");
    n += hat_entry(hat + n, 0x9720CAB1u, "/Config/x.ini");
    put32(hat + n, 3); put32(hat + n + 4, 0); put32(hat + n + 8, 0x3A12B7E9u); memcpy(hat + n + 12, "a=1", 3); n += 15;
    n += hat_entry(hat + n, 0x9720CAB1u, "/SaveData/slot1");
    u8 slot[1024];
    size_t sl = 0;
    sl += int_put(slot + sl, "MyEnergyBits", 580, false);
    sl += int_put(slot + sl, "Amount", 8, false);
    sl += ue_put(slot + sl, "BackpackClass");
    sl += ue_put(slot + sl, "ObjectProperty");
    const char *cls = "hatintimegamecontent.Hat_Collectible_RouletteToken";
    put32(slot + sl, (u32)(strlen(cls) + 5)); put32(slot + sl + 4, 0); sl += 8;
    sl += ue_put(slot + sl, cls);
    sl += int_put(slot + sl, "Amount", 3, false); /* another backpack entry's Amount: not the tokens */
    put32(hat + n, (u32)sl); put32(hat + n + 4, 0); put32(hat + n + 8, 0x3A12B7E9u); n += 12;
    memcpy(hat + n, slot, sl); n += sl;
    put32(hat + n, crc32_calc(hat, n)); n += 4;
    CHECK(MOD_MG_HAT.check(hat, n, err, sizeof(err)));
    CHECK(field_of(&MOD_MG_HAT, hat, n, 0, "h0_0") == 580);
    CHECK(field_of(&MOD_MG_HAT, hat, n, 0, "h0_1") == 8);
    CHECK(edit_one(&MOD_MG_HAT, hat, n, 0, "h0_0", 9999, &o, &on) == 0 && on == n);
    if (o && on == n) {
        CHECK(MOD_MG_HAT.check(o, on, err, sizeof(err))); /* CRC fixed */
        CHECK(field_of(&MOD_MG_HAT, o, on, 0, "h0_0") == 9999 && field_of(&MOD_MG_HAT, o, on, 0, "h0_1") == 8);
        size_t d = 0;
        for (size_t i = 0; i < n - 4; i++) d += o[i] != hat[i];
        CHECK(d >= 1 && d <= 4);
    }
    free(o);
    CHECK(edit_one(&MOD_MG_HAT, hat, n, 0, "h0_1", 100, &o, &on) != 0); /* above 99 */
    free(o);
    CHECK(game_open(&MOD_MG_HAT, hat, n, &w, &wn, err, sizeof(err)));
    CHECK(game_build(&MOD_MG_HAT, w, wn, &o, &on, err, sizeof(err)) && on == n && !memcmp(o, hat, n));
    free(w); free(o);
    hat[20] ^= 1; /* wrong CRC */
    CHECK(!MOD_MG_HAT.check(hat, n, err, sizeof(err)));
    hat[20] ^= 1;
    for (size_t cut = 0; cut < n; cut += 7) CHECK(!MOD_MG_HAT.check(hat, cut, err, sizeof(err)));
    /* ---- Bayonetta 2: fixed offsets ---- */
    static u8 b2[45056];
    memset(b2, 0, sizeof(b2));
    put32(b2, 0x20140207u);
    put32(b2 + 0xA3B0, 10580028);
    put16(b2 + 0xA3E4, 99);
    CHECK(MOD_MG_BAYO2.check(b2, sizeof(b2), err, sizeof(err)));
    CHECK(field_of(&MOD_MG_BAYO2, b2, sizeof(b2), 0, "b0") == 10580028);
    CHECK(edit_one(&MOD_MG_BAYO2, b2, sizeof(b2), 0, "b0", 99999999, &o, &on) == 0 && on == sizeof(b2));
    if (o && on == sizeof(b2)) CHECK(le32(o + 0xA3B0) == 99999999 && !memcmp(o, b2, 0xA3B0) && !memcmp(o + 0xA3B4, b2 + 0xA3B4, sizeof(b2) - 0xA3B4));
    free(o);
    CHECK(edit_one(&MOD_MG_BAYO2, b2, sizeof(b2), 0, "b1", 100, &o, &on) != 0);
    free(o);
    CHECK(!MOD_MG_BAYO2.check(b2, sizeof(b2) - 1, err, sizeof(err)));
    CHECK(!MOD_MG_BAYO1.check(b2, sizeof(b2), err, sizeof(err)));
    put16(b2 + 0xA3E4, 500); /* a value no real save holds: laid out differently, refused */
    CHECK(!MOD_MG_BAYO2.check(b2, sizeof(b2), err, sizeof(err)));
    put16(b2 + 0xA3E4, 99);
    b2[0] ^= 1;
    CHECK(!MOD_MG_BAYO2.check(b2, sizeof(b2), err, sizeof(err)));
    /* ---- Bravely Default II: "SAVE" + zlib'd GVAS ---- */
    u8 gv[512];
    size_t gn = 0;
    memcpy(gv, "GVAS", 4); gn = 4;
    memset(gv + gn, 'x', 40); gn += 40;
    gn += int_put(gv + gn, "money", 15530, true);
    gn += int_put(gv + gn, "xmoney", 1, true);
    uLongf cn = compressBound(gn);
    u8 *bd = malloc(12 + cn + 1);
    CHECK(bd && compress2(bd + 12, &cn, gv, gn, 1) == Z_OK); /* a looser stream than zlib's default, so there is room */
    if (bd) {
        memcpy(bd, "SAVE", 4); put32(bd + 4, 1); put32(bd + 8, (u32)gn);
        size_t bn = 12 + cn;
        CHECK(MOD_MG_BD2.check(bd, bn, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_BD2, bd, bn, 0, "g0") == 15530);
        CHECK(game_open(&MOD_MG_BD2, bd, bn, &w, &wn, err, sizeof(err)));
        CHECK(game_build(&MOD_MG_BD2, w, wn, &o, &on, err, sizeof(err)) && on == bn && !memcmp(o, bd, bn));
        free(w); free(o);
        CHECK(edit_one(&MOD_MG_BD2, bd, bn, 0, "g0", 9999999, &o, &on) == 0);
        if (o) {
            CHECK(field_of(&MOD_MG_BD2, o, on, 0, "g0") == 9999999 && !memcmp(o, "SAVE", 4) && le32(o + 8) == gn);
            u8 back[512]; uLongf bl = sizeof(back);
            CHECK(uncompress(back, &bl, o + 12, on - 12) == Z_OK && bl == gn);
            size_t d = 0;
            for (size_t i = 0; i < gn; i++) d += back[i] != gv[i];
            CHECK(d >= 1 && d <= 4);
        }
        free(o);
        CHECK(edit_one(&MOD_MG_BD2, bd, bn, 0, "g0", 10000000, &o, &on) != 0);
        free(o);
        /* bytes after the stream, as in the real saves: kept, and the file keeps its size */
        u8 *bt = malloc(bn + 300);
        if (bt) {
            memcpy(bt, bd, bn);
            for (int i = 0; i < 300; i++) bt[bn + i] = (u8)(i * 7 + 1);
            CHECK(edit_one(&MOD_MG_BD2, bt, bn + 300, 0, "g0", 42, &o, &on) == 0 && on == bn + 300);
            if (o && on == bn + 300) CHECK(!memcmp(o + bn, bt + bn, 300) && field_of(&MOD_MG_BD2, o, on, 0, "g0") == 42);
            free(o);
            free(bt);
        }
        put32(bd + 8, (u32)gn + 1); /* wrong size */
        CHECK(!MOD_MG_BD2.check(bd, bn, err, sizeof(err)));
        put32(bd + 8, (u32)gn);
        for (size_t cut = 0; cut < bn; cut += 5) CHECK(!MOD_MG_BD2.check(bd, cut, err, sizeof(err)));
        free(bd);
    }
    u8 junk[40] = "GVZ1";
    CHECK(!MOD_MG_BD2.build(junk, sizeof(junk), &o, &on, err, sizeof(err)));
    CHECK(game_kind(0x010056E00853A000ull, NULL) == GAME_HAT && game_kind(0x010056F00C7B4000ull, NULL) == GAME_BD2);
    CHECK(named_by_name("bayo1") == &MOD_MG_BAYO1);
    printf("more ok\n");
}

/* CRC-16/CCITT bit by bit; with zero255, a byte whose table index would be 255 adds nothing. */
static u16 t_crc16(const u8 *p, size_t n, bool zero255)
{
    u32 c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        u32 idx = ((c >> 8) ^ p[i]) & 0xFF, x = idx << 8;
        for (int j = 0; j < 8; j++) x = (x & 0x8000) ? ((x << 1) ^ 0x1021) & 0xFFFF : (x << 1) & 0xFFFF;
        if (zero255 && idx == 255) x = 0;
        c = (x ^ (c << 8)) & 0xFFFF;
    }
    return (u16)(c ^ 0xFFFF);
}

static void t_be32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 t_rbe32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

static void test_more2(void)
{
    char err[200];
    u8 *w = NULL, *o = NULL, h[16];
    size_t wn, on;
    /* ---- MD5 test vectors, across the 55/56/64-byte padding edges ---- */
    static const char *const MD5S[] = { "d41d8cd98f00b204e9800998ecf8427e", "900150983cd24fb0d6963f7d28e17f72",
        "ef1772b6dff9a122358552954ad0df65", "3b0c8ac703f828b04c6c197006d17218", "b06521f39153d618550606be297466d5",
        "014842d480b571495a4a0363793f7367", "cabe45dcc9ae5b66ba86600cca6b8ba8" };
    static const size_t MD5N[] = { 0, 3, 55, 56, 63, 64, 1000 };
    static u8 aa[1000];
    memset(aa, 'a', sizeof(aa));
    for (int i = 0; i < 7; i++) {
        char hex[33];
        more_md5(i == 1 ? (const u8 *)"abc" : aa, MD5N[i], h);
        for (int k = 0; k < 16; k++) snprintf(hex + 2 * k, 3, "%02x", h[k]);
        CHECK(!strcmp(hex, MD5S[i]));
    }
    /* ---- DARK SOULS: REMASTERED: a BND4 of 11 entries, character 2 used ---- */
    size_t dn = 0x2C0 + 11 * 0x60010;
    u8 *ds = calloc(1, dn);
    CHECK(ds != NULL);
    if (ds) {
        memcpy(ds, "BND4", 4);
        put32(ds + 0x0C, 11);
        for (int i = 0; i < 11; i++) {
            u8 *e = ds + 0x40 + 0x20 * i;
            put32(e, 0x50); put32(e + 4, 0xFFFFFFFFu); put32(e + 8, 0x60010); put32(e + 0x10, (u32)(0x2C0 + 0x60010 * i));
        }
        size_t c1 = 0x2C0 + 0x60010;
        put32(ds + c1 + 0xEC, 500); put32(ds + c1 + 0xF0, 1234);
        ds[c1 + 0x5FFFF] = 7;
        for (int i = 0; i < 11; i++) { size_t off = 0x2C0 + 0x60010 * (size_t)i; more_md5(ds + off + 16, 0x60000, ds + off); }
        CHECK(MOD_MG_DSR.check(ds, dn, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_DSR, ds, dn, 0, "d1") == 1234 && field_of(&MOD_MG_DSR, ds, dn, 0, "d0") == -1);
        CHECK(edit_one(&MOD_MG_DSR, ds, dn, 0, "d1", 999999999, &o, &on) == 0 && on == dn);
        if (o && on == dn) {
            CHECK(le32(o + c1 + 0xF0) == 999999999 && MOD_MG_DSR.check(o, on, err, sizeof(err)));
            size_t d = 0;
            for (size_t i = 0; i < dn; i++) d += o[i] != ds[i];
            CHECK(d >= 3 && d <= 20); /* the souls and that entry's MD5 */
            CHECK(!memcmp(o, ds, c1) && !memcmp(o + c1 + 0x60010, ds + c1 + 0x60010, dn - c1 - 0x60010));
        }
        free(o);
        CHECK(edit_one(&MOD_MG_DSR, ds, dn, 0, "d1", 1000000000, &o, &on) != 0);
        free(o);
        ds[c1 + 100] ^= 1; /* that character's MD5 no longer matches */
        CHECK(!MOD_MG_DSR.check(ds, dn, err, sizeof(err)));
        ds[c1 + 100] ^= 1;
        put32(ds + 0x40 + 0x20 * 3 + 0x10, (u32)dn); /* an entry past the end */
        CHECK(!MOD_MG_DSR.check(ds, dn, err, sizeof(err)));
        put32(ds + 0x40 + 0x20 * 3 + 0x10, (u32)(0x2C0 + 0x60010 * 3));
        CHECK(MOD_MG_DSR.check(ds, dn, err, sizeof(err)));
        for (size_t cut = 0; cut < dn; cut += 0x40001) CHECK(!MOD_MG_DSR.check(ds, cut, err, sizeof(err)));
        free(ds);
    }
    /* ---- Donkey Kong Country: Tropical Freeze: big-endian, CRC-32 without its final XOR ---- */
    u8 *dk = calloc(1, 0x40000);
    CHECK(dk != NULL);
    if (dk) {
        t_be32(dk + 0x86C, 500); t_be32(dk + 0x870, 12);
        t_be32(dk, crc32_calc(dk + 4, 0x40000 - 4) ^ 0xFFFFFFFFu);
        CHECK(MOD_MG_DKTF.check(dk, 0x40000, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_DKTF, dk, 0x40000, 0, "b0") == 500 && field_of(&MOD_MG_DKTF, dk, 0x40000, 0, "b1") == 12);
        CHECK(edit_one(&MOD_MG_DKTF, dk, 0x40000, 0, "b1", 99, &o, &on) == 0 && on == 0x40000);
        if (o && on == 0x40000) CHECK(t_rbe32(o + 0x870) == 99 && t_rbe32(o) == (crc32_calc(o + 4, 0x40000 - 4) ^ 0xFFFFFFFFu));
        free(o);
        CHECK(edit_one(&MOD_MG_DKTF, dk, 0x40000, 0, "b0", 1000, &o, &on) != 0);
        free(o);
        dk[9] ^= 1;
        CHECK(!MOD_MG_DKTF.check(dk, 0x40000, err, sizeof(err)));
        dk[9] ^= 1;
        dk[0x870] = 1; /* a high byte set: not a count the editor knows */
        t_be32(dk, crc32_calc(dk + 4, 0x40000 - 4) ^ 0xFFFFFFFFu);
        CHECK(!MOD_MG_DKTF.check(dk, 0x40000, err, sizeof(err)));
        CHECK(!MOD_MG_DKTF.check(dk, 0x3FFFF, err, sizeof(err)));
        free(dk);
    }
    /* ---- Fire Emblem Warriors: 0x13, size, Gold and materials in two groups ---- */
    size_t fn = 94892;
    u8 *fe = calloc(1, fn);
    CHECK(fe != NULL);
    if (fe) {
        put32(fe, 0x13); put32(fe + 4, (u32)fn); put32(fe + 0x32C, 12345); put16(fe + 0xFC38, 999);
        CHECK(MOD_MG_FEW.check(fe, fn, err, sizeof(err)) && MOD_MG_FEW.groups == 2);
        Field *f = NULL;
        CHECK(MOD_MG_FEW.fields(fe, fn, 0, &f) == 1); free(f); f = NULL;
        CHECK(MOD_MG_FEW.fields(fe, fn, 1, &f) == 203); free(f);
        CHECK(field_of(&MOD_MG_FEW, fe, fn, 0, "b0") == 12345 && field_of(&MOD_MG_FEW, fe, fn, 1, "b1") == 999);
        CHECK(edit_one(&MOD_MG_FEW, fe, fn, 1, "b2", 500, &o, &on) == 0 && on == fn);
        if (o && on == fn) CHECK(le16(o + 0xFC3A) == 500 && !memcmp(o, fe, 0xFC3A) && !memcmp(o + 0xFC3C, fe + 0xFC3C, fn - 0xFC3C));
        free(o);
        CHECK(edit_one(&MOD_MG_FEW, fe, fn, 0, "b2", 500, &o, &on) != 0); /* b2 is in the other group */
        free(o);
        CHECK(edit_one(&MOD_MG_FEW, fe, fn, 0, "b0", 10000000, &o, &on) != 0);
        free(o);
        put32(fe + 4, (u32)fn + 1);
        CHECK(!MOD_MG_FEW.check(fe, fn, err, sizeof(err)));
        put32(fe + 4, (u32)fn);
        put16(fe + 0x2C, 1000);
        CHECK(!MOD_MG_FEW.check(fe, fn, err, sizeof(err)));
        free(fe);
    }
    /* ---- Disgaea 1: HL, 8 bytes ---- */
    u8 *dg = calloc(1, 628012);
    CHECK(dg != NULL);
    if (dg) {
        dg[2] = dg[3] = 0xFD;
        put32(dg + 0x290, 1925945);
        CHECK(MOD_MG_DISG1.check(dg, 628012, err, sizeof(err)) && field_of(&MOD_MG_DISG1, dg, 628012, 0, "b0") == 1925945);
        CHECK(edit_one(&MOD_MG_DISG1, dg, 628012, 0, "b0", 999999999, &o, &on) == 0 && on == 628012);
        if (o && on == 628012) CHECK(le32(o + 0x290) == 999999999 && le32(o + 0x294) == 0);
        free(o);
        dg[0x295] = 1; /* HL above the limit */
        CHECK(!MOD_MG_DISG1.check(dg, 628012, err, sizeof(err)));
        dg[0x295] = 0; dg[3] = 0;
        CHECK(!MOD_MG_DISG1.check(dg, 628012, err, sizeof(err)));
        free(dg);
    }
    /* ---- FINAL FANTASY VII: save 1 used, the rest empty ---- */
    static u8 f7[65109];
    memset(f7, 0, sizeof(f7));
    memcpy(f7, "\x71\x73\x27\x06\x00\x01\x00\x00\x00", 9);
    put32(f7 + 0xB85, 5000); put16(f7 + 0xCF7, 42); f7[13] = 1;
    put16(f7 + 9, t_crc16(f7 + 13, 4336, false));
    CHECK(MOD_MG_FF7.check(f7, sizeof(f7), err, sizeof(err)));
    CHECK(field_of(&MOD_MG_FF7, f7, sizeof(f7), 0, "f0_0") == 5000 && field_of(&MOD_MG_FF7, f7, sizeof(f7), 0, "f0_1") == 42);
    CHECK(field_of(&MOD_MG_FF7, f7, sizeof(f7), 0, "f1_0") == -1);
    CHECK(edit_one(&MOD_MG_FF7, f7, sizeof(f7), 0, "f0_1", 9999, &o, &on) == 0 && on == sizeof(f7));
    if (o && on == sizeof(f7)) CHECK(le16(o + 0xCF7) == 9999 && le16(o + 9) == t_crc16(o + 13, 4336, false));
    free(o);
    CHECK(edit_one(&MOD_MG_FF7, f7, sizeof(f7), 0, "f0_1", 10000, &o, &on) != 0);
    free(o);
    f7[9 + 0x10F4 + 100] = 1; /* save 2 not empty and its CRC wrong */
    CHECK(!MOD_MG_FF7.check(f7, sizeof(f7), err, sizeof(err)));
    f7[9 + 0x10F4 + 100] = 0;
    f7[9] ^= 1;
    CHECK(!MOD_MG_FF7.check(f7, sizeof(f7), err, sizeof(err)));
    f7[9] ^= 1;
    CHECK(!MOD_MG_FF7.check(f7, sizeof(f7) - 1, err, sizeof(err)));
    /* ---- FINAL FANTASY X: CRC-16 with 0 at table index 255, stored twice ---- */
    static u8 fx[26880];
    memset(fx, 0, sizeof(fx));
    for (size_t i = 0x48; i < 0x6500; i++) fx[i] = (u8)(i * 7); /* bytes that reach index 255 */
    put32(fx + 0x3D90, 777);
    fx[0x64FC] = fx[0x64FD] = 0;
    u16 c = t_crc16(fx + 0x48, 0x6500 - 0x48, true);
    CHECK(c != t_crc16(fx + 0x48, 0x6500 - 0x48, false));
    put16(fx + 0x22, c); put16(fx + 0x64FC, c);
    CHECK(MOD_MG_FFX.check(fx, sizeof(fx), err, sizeof(err)) && field_of(&MOD_MG_FFX, fx, sizeof(fx), 0, "x0") == 777);
    CHECK(edit_one(&MOD_MG_FFX, fx, sizeof(fx), 0, "x0", 999999999, &o, &on) == 0 && on == sizeof(fx));
    if (o && on == sizeof(fx)) {
        u8 t[0x6500];
        memcpy(t, o, sizeof(t)); t[0x64FC] = t[0x64FD] = 0;
        u16 c2 = t_crc16(t + 0x48, 0x6500 - 0x48, true);
        CHECK(le32(o + 0x3D90) == 999999999 && le16(o + 0x22) == c2 && le16(o + 0x64FC) == c2);
    }
    free(o);
    put16(fx + 0x64FC, (u16)(c ^ 1));
    CHECK(!MOD_MG_FFX.check(fx, sizeof(fx), err, sizeof(err)));
    /* ---- FINAL FANTASY XII: "SAFH", size, 9, zlib, other bytes after the stream ---- */
    size_t un = 0x10400;
    u8 *g12 = calloc(1, un);
    CHECK(g12 != NULL);
    if (g12) {
        for (size_t i = 16; i < un; i++) g12[i] = (u8)(i % 13);
        put32(g12 + 8, 1234);
        u32 c3 = crc32_calc(g12 + 8, 0x10200 - 8);
        put32(g12, c3); put32(g12 + 0x10200, c3);
        uLongf zn = compressBound((uLong)un);
        u8 *f12 = malloc(12 + zn + 300);
        CHECK(f12 != NULL && compress2(f12 + 12, &zn, g12, (uLong)un, 1) == Z_OK);
        if (f12) {
            memcpy(f12, "SAFH", 4); put32(f12 + 4, (u32)un); put32(f12 + 8, 9);
            for (int i = 0; i < 300; i++) f12[12 + zn + i] = (u8)(0xA0 + i);
            size_t n12 = 12 + zn + 300;
            CHECK(MOD_MG_FF12.check(f12, n12, err, sizeof(err)) && field_of(&MOD_MG_FF12, f12, n12, 0, "z0") == 1234);
            CHECK(game_open(&MOD_MG_FF12, f12, n12, &w, &wn, err, sizeof(err)));
            CHECK(game_build(&MOD_MG_FF12, w, wn, &o, &on, err, sizeof(err)) && on == n12 && !memcmp(o, f12, n12));
            free(w); free(o);
            CHECK(edit_one(&MOD_MG_FF12, f12, n12, 0, "z0", 99999999, &o, &on) == 0 && on == n12);
            if (o && on == n12) {
                CHECK(MOD_MG_FF12.check(o, on, err, sizeof(err)) && field_of(&MOD_MG_FF12, o, on, 0, "z0") == 99999999);
                CHECK(!memcmp(o, f12, 12) && !memcmp(o + n12 - 300, f12 + n12 - 300, 300));
            }
            free(o);
            CHECK(edit_one(&MOD_MG_FF12, f12, n12, 0, "z0", 100000000, &o, &on) != 0);
            free(o);
            put32(f12 + 8, 8);
            CHECK(!MOD_MG_FF12.check(f12, n12, err, sizeof(err)));
            put32(f12 + 8, 9);
            f12[12 + zn / 2] ^= 0x55;
            CHECK(!MOD_MG_FF12.check(f12, n12, err, sizeof(err)));
            free(f12);
        }
        free(g12);
    }
    /* ---- Kirby Star Allies: lives and point stars found by the bytes around them ---- */
    u8 *ks = calloc(1, 0x400000);
    CHECK(ks != NULL);
    if (ks) {
        static const char hero[] = "\xd9\x1fStorage.Data.StoryData.HeroData\x07\x92\x83\x01\xaarestPlayer\x02\x02\x04\xd2";
        static const char star[] = "\x83\x01\xacpointStarNum\x02\x02\x04\xd2";
        u8 *s0 = ks + 0x100000;
        memcpy(s0, "\x83\xa4meta", 6);
        size_t at = 0x2B60;
        memcpy(s0 + at, hero, sizeof(hero) - 1); at += sizeof(hero) - 1;
        t_be32(s0 + at, 140);
        memcpy(s0 + at + 4, star, sizeof(star) - 1);
        t_be32(s0 + at + 4 + sizeof(star) - 1, 68);
        CHECK(MOD_MG_KSA.check(ks, 0x400000, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_KSA, ks, 0x400000, 0, "k0_0") == 140 && field_of(&MOD_MG_KSA, ks, 0x400000, 0, "k0_1") == 68);
        CHECK(field_of(&MOD_MG_KSA, ks, 0x400000, 0, "k1_0") == -1);
        CHECK(edit_one(&MOD_MG_KSA, ks, 0x400000, 0, "k0_1", 99, &o, &on) == 0 && on == 0x400000);
        if (o && on == 0x400000) CHECK(t_rbe32(o + 0x100000 + at + 4 + sizeof(star) - 1) == 99 && t_rbe32(o + 0x100000 + at) == 140);
        free(o);
        CHECK(edit_one(&MOD_MG_KSA, ks, 0x400000, 0, "k0_0", 256, &o, &on) != 0);
        free(o);
        memcpy(ks + 0x200000, "\x83\xa4meta", 6); /* file 2 started but without the story data: refused */
        CHECK(!MOD_MG_KSA.check(ks, 0x400000, err, sizeof(err)));
        memset(ks + 0x200000, 0, 6);
        memcpy(s0 + 0x80000, hero, sizeof(hero) - 1); /* the run twice in one file: refused */
        CHECK(!MOD_MG_KSA.check(ks, 0x400000, err, sizeof(err)));
        memset(s0 + 0x80000, 0, sizeof(hero) - 1);
        CHECK(MOD_MG_KSA.check(ks, 0x400000, err, sizeof(err)));
        free(ks);
    }
    /* ---- DAEMON X MACHINA: a plain GVAS ---- */
    static u8 dx[512];
    memset(dx, 0, sizeof(dx));
    memcpy(dx, "GVAS", 4);
    memset(dx + 4, 'x', 40);
    size_t xn = 44;
    xn += int_put(dx + xn, "Cash", 974643722, true);
    xn += int_put(dx + xn, "money", 15530, true); /* so Bravely Default II's editor also takes it, below */
    xn += 16;
    CHECK(MOD_MG_DXM.check(dx, xn, err, sizeof(err)) && field_of(&MOD_MG_DXM, dx, xn, 0, "g0") == 974643722);
    CHECK(edit_one(&MOD_MG_DXM, dx, xn, 0, "g0", 999999999, &o, &on) == 0 && on == xn);
    free(o);
    CHECK(!MOD_MG_BD2.check(dx, xn, err, sizeof(err))); /* not packed: not Bravely Default II's */
    {   /* Bravely Default II's work buffer, holding a GVAS with Cash, saved as a file: not a DAEMON X MACHINA save */
        uLongf cn = compressBound(xn);
        u8 *bd = malloc(12 + cn);
        CHECK(bd && compress2(bd + 12, &cn, dx, xn, 1) == Z_OK);
        if (bd) {
            memcpy(bd, "SAVE", 4); put32(bd + 4, 1); put32(bd + 8, (u32)xn);
            CHECK(game_open(&MOD_MG_BD2, bd, 12 + cn, &w, &wn, err, sizeof(err)) && memcmp(w, "GVAS", 4));
            if (w) { CHECK(!MOD_MG_DXM.check(w, wn, err, sizeof(err))); free(w); w = NULL; }
            free(bd);
        }
    }
    /* each editor refuses another's file */
    CHECK(!MOD_MG_FFX.check(f7, sizeof(f7), err, sizeof(err)) && !MOD_MG_FF7.check(fx, sizeof(fx), err, sizeof(err)));
    CHECK(!MOD_MG_DKTF.check(fx, sizeof(fx), err, sizeof(err)) && !MOD_MG_FEW.check(f7, sizeof(f7), err, sizeof(err)));
    CHECK(more_by_name("ff12") == &MOD_MG_FF12 && more_by_name("dsr") == &MOD_MG_DSR);
    CHECK(game_kind(0x0100A5B00BDC6000ull, NULL) == GAME_FF7 && game_kind(0x01007E3006DDA000ull, NULL) == GAME_KSA);
    printf("more2 ok\n");
}

/* Reference checksums written apart from more.c's, for the N to Z games. */
static u32 t_ppt(const u8 *b)
{
    u32 c = 0xFFFFFFFFu;
    for (size_t i = 0; i < 2046; i++) {
        u32 x = (u32)((c ^ b[i]) & 0xFF) << 24;
        for (int k = 0; k < 8; k++) x = (x & 0x80000000u) ? (x << 1) ^ 0x04C11DB7u : x << 1;
        c = (c >> 8) ^ x;
    }
    return ~c & 0xFFFF;
}
static u32 t_woff(const u8 *p, size_t n)
{
    u32 hi = 1, lo = 0;
    for (size_t i = 0; i < n; i++) { hi = p[i] + 0x6C078965u * hi; lo += (u32)(p[i] + 1) * (u32)(i + 1) + 1; }
    return (hi & 0xFFFF) << 16 | (lo & 0xFFFF);
}
static const u32 T_WOFF[] = { 0, 0x90, 0x120, 0x1B0, 0x240, 0x2D0, 0x4E0, 0x570, 0x37580, 0x3B190, 0x3B220, 0x3B2B0, 0x3B6C0,
                              0x3B750, 0x3DB60, 0x3E770, 0x40780, 0x44F90, 0x45020, 0x450B0, 0x45140, 0x45250, 0x45660,
                              0x45770, 0x56F80, 0x56F90 };
static void t_woff_fix(u8 *b)
{
    for (int i = 0; i < 25; i++) put32(b + T_WOFF[i], t_woff(b + T_WOFF[i] + 4, T_WOFF[i + 1] - T_WOFF[i] - 4));
}
static size_t t_diff(const u8 *a, const u8 *b, size_t n)
{
    size_t d = 0;
    for (size_t i = 0; i < n; i++) d += a[i] != b[i];
    return d;
}

static void test_more3(void)
{
    char err[200];
    u8 *o = NULL;
    size_t on;
    /* ---- New Super Mario Bros. U Deluxe: header CRC, 6 files each with its own CRC ---- */
    u8 *ns = calloc(1, 49780);
    CHECK(ns != NULL);
    if (ns) {
        memcpy(ns, "RPSD", 4); ns[4] = 1;
        t_be32(ns + 0xC, crc32_calc(ns, 0xC));
        for (int s = 0; s < 6; s++) {
            u8 *p = ns + 0x10 + 0x208 * s;
            if (s == 1 || s == 4) { p[0] = 1; memset(p + 0xC, s == 1 ? 7 : 99, 5); p[0x203] = 9; }
            t_be32(p + 0x204, crc32_calc(p, 0x204));
        }
        CHECK(MOD_MG_NSMBUD.check(ns, 49780, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_NSMBUD, ns, 49780, 0, "u1") == 7 && field_of(&MOD_MG_NSMBUD, ns, 49780, 0, "u4") == 99 &&
              field_of(&MOD_MG_NSMBUD, ns, 49780, 0, "u0") == -1);
        CHECK(edit_one(&MOD_MG_NSMBUD, ns, 49780, 0, "u1", 42, &o, &on) == 0 && on == 49780);
        if (o && on == 49780) {
            const u8 *p = o + 0x10 + 0x208;
            CHECK(p[0xC] == 42 && p[0xD] == 42 && p[0x10] == 42 && t_rbe32(p + 0x204) == crc32_calc(p, 0x204));
            CHECK(t_diff(o, ns, 49780) <= 9 && !memcmp(o + 0x10 + 0x208 * 2, ns + 0x10 + 0x208 * 2, 49780 - 0x10 - 0x208 * 2));
            CHECK(MOD_MG_NSMBUD.check(o, on, err, sizeof(err)));
        }
        free(o);
        CHECK(edit_one(&MOD_MG_NSMBUD, ns, 49780, 0, "u1", 0, &o, &on) != 0); free(o);
        CHECK(edit_one(&MOD_MG_NSMBUD, ns, 49780, 0, "u1", 100, &o, &on) != 0); free(o);
        ns[0x10 + 0x208 * 5 + 3] = 1; /* an unused file whose CRC no longer matches */
        CHECK(!MOD_MG_NSMBUD.check(ns, 49780, err, sizeof(err)));
        ns[0x10 + 0x208 * 5 + 3] = 0;
        ns[5] = 2; /* the header CRC */
        CHECK(!MOD_MG_NSMBUD.check(ns, 49780, err, sizeof(err)));
        ns[5] = 0;
        u8 *p1 = ns + 0x10 + 0x208;
        p1[0xE] = 100; t_be32(p1 + 0x204, crc32_calc(p1, 0x204)); /* lives over 99 */
        CHECK(!MOD_MG_NSMBUD.check(ns, 49780, err, sizeof(err)));
        p1[0xE] = 7; t_be32(p1 + 0x204, crc32_calc(p1, 0x204));
        CHECK(MOD_MG_NSMBUD.check(ns, 49780, err, sizeof(err)));
        CHECK(!MOD_MG_NSMBUD.check(ns, 49779, err, sizeof(err)));
        free(ns);
    }
    /* ---- Puyo Puyo Tetris: CRC low half at 2046, both title IDs ---- */
    u8 pp[10240];
    memset(pp, 0, sizeof(pp));
    memcpy(pp, "GAME", 4);
    put16(pp + 0x6C4, 587); pp[3000] = 5;
    put16(pp + 2046, (u16)t_ppt(pp));
    for (int r = 0; r < 2; r++) {
        const GameMod *m = r ? &MOD_MG_PPTEU : &MOD_MG_PPT;
        CHECK(m->check(pp, sizeof(pp), err, sizeof(err)) && field_of(m, pp, sizeof(pp), 0, "b0") == 587);
        CHECK(edit_one(m, pp, sizeof(pp), 0, "b0", 9999, &o, &on) == 0 && on == sizeof(pp));
        if (o && on == sizeof(pp)) CHECK(le16(o + 0x6C4) == 9999 && le16(o + 2046) == t_ppt(o) && t_diff(o, pp, on) <= 4);
        free(o);
        CHECK(edit_one(m, pp, sizeof(pp), 0, "b0", 10000, &o, &on) != 0); free(o);
    }
    pp[100] ^= 1;
    CHECK(!MOD_MG_PPT.check(pp, sizeof(pp), err, sizeof(err)));
    pp[100] ^= 1;
    pp[3000] = 6; /* past the CRC's bytes: still fine */
    CHECK(MOD_MG_PPT.check(pp, sizeof(pp), err, sizeof(err)));
    put16(pp + 0x6C4, 10000); put16(pp + 2046, (u16)t_ppt(pp));
    CHECK(!MOD_MG_PPT.check(pp, sizeof(pp), err, sizeof(err)));
    /* ---- SUPER DRAGON BALL HEROES WORLD MISSION ---- */
    u8 *db = calloc(1, 120488);
    CHECK(db != NULL);
    if (db) {
        put32(db, 0x13); put32(db + 8, 5000); put32(db + 0x10, 1); put32(db + 0x14, 9); put32(db + 0x18, 2); put32(db + 0x20, 3);
        put32(db + 0x24, 999);
        CHECK(MOD_MG_SDBH.check(db, 120488, err, sizeof(err)) && MOD_MG_SDBHJ.check(db, 120488, err, sizeof(err)));
        CHECK(field_of(&MOD_MG_SDBH, db, 120488, 0, "b0") == 5000 && field_of(&MOD_MG_SDBH, db, 120488, 0, "b3") == 999);
        CHECK(edit_one(&MOD_MG_SDBHJ, db, 120488, 0, "b1", 999, &o, &on) == 0 && on == 120488);
        if (o && on == 120488) CHECK(le32(o + 0x14) == 999 && t_diff(o, db, on) == 2);
        free(o);
        put32(db + 0x18, 4);
        CHECK(!MOD_MG_SDBH.check(db, 120488, err, sizeof(err)));
        put32(db + 0x18, 2); put32(db + 0x1C, 1000);
        CHECK(!MOD_MG_SDBH.check(db, 120488, err, sizeof(err)));
        free(db);
    }
    /* ---- Super Bomberman R, The Lost Child: a word, then the values ---- */
    u8 sb[1312];
    memset(sb, 0, sizeof(sb));
    put32(sb, 6); put32(sb + 0x458, 8806894);
    CHECK(field_of(&MOD_MG_SBR, sb, sizeof(sb), 0, "b0") == 8806894);
    CHECK(edit_one(&MOD_MG_SBR, sb, sizeof(sb), 0, "b0", 999999999, &o, &on) == 0 && on == sizeof(sb));
    if (o && on == sizeof(sb)) CHECK(le32(o + 0x458) == 999999999 && t_diff(o, sb, on) == 4);
    free(o);
    put32(sb, 7);
    CHECK(!MOD_MG_SBR.check(sb, sizeof(sb), err, sizeof(err)));
    u8 *lc = calloc(1, 0x100000);
    CHECK(lc != NULL);
    if (lc) {
        put32(lc, 6); put32(lc + 4, 1); put32(lc + 8, 2); put32(lc + 0xC, 3); put32(lc + 0x10, 4);
        CHECK(MOD_MG_TLC.check(lc, 0x100000, err, sizeof(err)));
        CHECK(edit_one(&MOD_MG_TLC, lc, 0x100000, 0, "b3", 99999999, &o, &on) == 0 && on == 0x100000);
        if (o && on == 0x100000) CHECK(le32(o + 0x10) == 99999999 && le32(o + 4) == 1);
        free(o);
        put32(lc + 4, 100000000);
        CHECK(!MOD_MG_TLC.check(lc, 0x100000, err, sizeof(err)));
        put32(lc + 4, 1);
        CHECK(!MOD_MG_TLC.check(lc, 0xFFFFF, err, sizeof(err)));
        free(lc);
    }
    /* ---- WORLD OF FINAL FANTASY MAXIMA: 25 block checksums ---- */
    u8 *wf = calloc(1, 512000);
    CHECK(wf != NULL);
    if (wf) {
        for (size_t i = 0; i < 512000; i += 97) wf[i] = (u8)(i * 7);
        put32(wf + 0x344B8, 74429);
        t_woff_fix(wf);
        CHECK(MOD_MG_WOFF.check(wf, 512000, err, sizeof(err)) && field_of(&MOD_MG_WOFF, wf, 512000, 0, "b0") == 74429);
        CHECK(edit_one(&MOD_MG_WOFF, wf, 512000, 0, "b0", 9999999, &o, &on) == 0 && on == 512000);
        if (o && on == 512000) {
            u8 *want = malloc(512000);
            CHECK(want != NULL);
            if (want) {
                memcpy(want, wf, 512000);
                put32(want + 0x344B8, 9999999);
                t_woff_fix(want);
                CHECK(!memcmp(o, want, 512000) && t_diff(o, wf, 512000) <= 8);
                free(want);
            }
        }
        free(o);
        CHECK(edit_one(&MOD_MG_WOFF, wf, 512000, 0, "b0", 10000000, &o, &on) != 0); free(o);
        wf[0x45000] ^= 1;
        CHECK(!MOD_MG_WOFF.check(wf, 512000, err, sizeof(err)));
        wf[0x45000] ^= 1;
        wf[0x56F95] ^= 1; /* after the last block: not covered */
        CHECK(MOD_MG_WOFF.check(wf, 512000, err, sizeof(err)));
        free(wf);
    }
    /* ---- Futari de! Nyanko Daisensou: two groups, values at odd offsets ---- */
    u8 *ny = calloc(1, 458792);
    CHECK(ny != NULL);
    if (ny) {
        put32(ny + 0x2F, 4192); put32(ny + 0x73, 99999999); put32(ny + 0x2D30, 6882); put32(ny + 0x2F5B, 96);
        CHECK(MOD_MG_NYAN.check(ny, 458792, err, sizeof(err)));
        Field *f = NULL;
        int c = MOD_MG_NYAN.fields(ny, 458792, 0, &f);
        CHECK(c == 2); free(f); f = NULL;
        c = MOD_MG_NYAN.fields(ny, 458792, 1, &f);
        CHECK(c == 8); free(f);
        CHECK(field_of(&MOD_MG_NYAN, ny, 458792, 1, "b6") == 6882 && field_of(&MOD_MG_NYAN, ny, 458792, 1, "b9") == 96);
        CHECK(edit_one(&MOD_MG_NYAN, ny, 458792, 1, "b9", 9999, &o, &on) == 0 && on == 458792);
        if (o && on == 458792) CHECK(le32(o + 0x2F5B) == 9999 && le32(o + 0x2F57) == 0 && t_diff(o, ny, on) <= 4);
        free(o);
        CHECK(edit_one(&MOD_MG_NYAN, ny, 458792, 0, "b9", 5, &o, &on) != 0); free(o); /* not in group 0 */
        put32(ny + 0x2D20, 10000);
        CHECK(!MOD_MG_NYAN.check(ny, 458792, err, sizeof(err)));
        free(ny);
    }
    /* ---- each one refuses the others' saves ---- */
    static const GameMod *const NZ[] = { &MOD_MG_NSMBUD, &MOD_MG_PPT, &MOD_MG_SDBH, &MOD_MG_SBR, &MOD_MG_TLC, &MOD_MG_WOFF, &MOD_MG_NYAN };
    u8 *z = calloc(1, 0x100000);
    CHECK(z != NULL);
    if (z) {
        static const size_t SZ[] = { 49780, 10240, 120488, 1312, 0x100000, 512000, 458792, 0, 1, 7 };
        int ok = 0;
        for (int i = 0; i < 7; i++) for (int k = 0; k < 10; k++) ok += NZ[i]->check(z, SZ[k], err, sizeof(err));
        CHECK(ok == 1); /* only Nyanko takes an all-zero file of its own size */
        free(z);
    }
    CHECK(more_by_name("nsmbud") == &MOD_MG_NSMBUD && more_by_name("ppteu") == &MOD_MG_PPTEU && more_by_name("nyan") == &MOD_MG_NYAN);
    const char *files = NULL;
    CHECK(more_mod(GAME_WOFF, &files) == &MOD_MG_WOFF && files && !strcmp(files, "gamedata"));
    CHECK(game_kind(0x0100F3D001DEE000ull, NULL) == GAME_PPTEU && game_kind(0x010073C001D5E000ull, NULL) == GAME_PPT &&
          game_kind(0x0100CAF00C462000ull, NULL) == GAME_SDBHJ && game_kind(0x01003C300B274000ull, NULL) == GAME_NYAN &&
          game_kind(0x0100EA80032EA000ull, NULL) == GAME_NSMBUD);
    printf("more3 ok\n");
}

/* ---------- moving the data folder from its pre-Savequill name ---------- */
extern int appdir_test_fail_after;
extern bool appdir_test_spoil;
extern void (*appdir_test_between)(void);
static char s_mv_changed[800];
static void mv_change_one(void) { FILE *f = fopen(s_mv_changed, "wb"); if (f) { fputs("changed", f); fclose(f); } }

static void mv_put(const char *dir, const char *rel, const void *data, size_t n)
{
    char p[1100];
    snprintf(p, sizeof(p), "%s/%s", dir, rel);
    char d[1100];
    snprintf(d, sizeof(d), "%s", p);
    *strrchr(d, '/') = '\0';
    fs_mkdirs(d);
    FILE *f = fopen(p, "wb");
    if (f) { fwrite(data, 1, n, f); fclose(f); }
}
static void mv_puts(const char *dir, const char *rel, const char *text) { mv_put(dir, rel, text, strlen(text)); }

/* 1 if dir/rel holds exactly text. */
static int mv_is(const char *dir, const char *rel, const void *data, size_t n)
{
    char p[1100];
    snprintf(p, sizeof(p), "%s/%s", dir, rel);
    size_t got = 0;
    u8 *b = load_file(p, &got);
    int ok = b && got == n && memcmp(b, data, n) == 0;
    free(b);
    return ok;
}
static int mv_iss(const char *dir, const char *rel, const char *text) { return mv_is(dir, rel, text, strlen(text)); }

static bool mv_exists(const char *dir, const char *rel)
{
    char p[1100];
    snprintf(p, sizeof(p), "%s%s%s", dir, rel[0] ? "/" : "", rel);
    struct stat st;
    return lstat(p, &st) == 0;
}

/* A fingerprint of a whole folder tree (names, sizes and bytes), to see that nothing changed. */
static void mv_hash_rec(const char *dir, const char *rel, uLong *h)
{
    DIR *d = opendir(dir);
    if (!d) { *h = crc32(*h, (const Bytef *)"none", 4); return; }
    char names[256][256];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) && n < 256)
        if (strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) snprintf(names[n++], 256, "%s", de->d_name);
    closedir(d);
    for (int i = 1; i < n; i++)   /* sort: readdir order isn't fixed */
        for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            char t[256]; memcpy(t, names[j], 256); memcpy(names[j], names[j - 1], 256); memcpy(names[j - 1], t, 256);
        }
    for (int i = 0; i < n; i++) {
        char full[1100], r[1100];
        snprintf(full, sizeof(full), "%s/%s", dir, names[i]);
        snprintf(r, sizeof(r), "%s/%s", rel, names[i]);
        *h = crc32(*h, (const Bytef *)r, (uInt)strlen(r));
        if (fs_is_dir(full)) mv_hash_rec(full, r, h);
        else {
            size_t sz = 0;
            u8 *b = load_file(full, &sz);
            if (b) *h = crc32(*h, b, (uInt)sz);
            *h = crc32(*h, (const Bytef *)&sz, sizeof(sz));
            free(b);
        }
    }
}
static uLong mv_hash(const char *dir) { uLong h = crc32(0, NULL, 0); mv_hash_rec(dir, "", &h); return h; }

static void mv_clear(const char *dir)
{
    if (fs_is_dir(dir)) { fs_delete_contents(dir); rmdir(dir); }
}

static void test_appdir(const char *root)
{
    char base[700], old[760], nw[760];
    snprintf(base, sizeof(base), "%s/mv", root);
    snprintf(old, sizeof(old), "%s/switch-save-editor", base);
    snprintf(nw, sizeof(nw), "%s/savequill", base);
    mv_clear(base);
    fs_mkdirs(base);
    AppDirMove r;

    /* Paths. */
    char m[64];
    CHECK(appdir_map_path("a/b/c", "a/b", "n", m, sizeof(m)) && !strcmp(m, "n/c"));
    CHECK(appdir_map_path("a/b", "a/b", "n", m, sizeof(m)) && !strcmp(m, "n"));
    CHECK(!appdir_map_path("a/bc", "a/b", "n", m, sizeof(m)));
    CHECK(!appdir_map_path("a/b/c", "a/b", "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", m, sizeof(m)));
    CHECK(appdir_inside("x/y", "x") && appdir_inside("x", "x") && !appdir_inside("xy", "x") && !appdir_inside("x", "x/y"));

    /* Nothing to move: no old folder, or only an old copy of the app in it. */
    CHECK(!appdir_move_needed(old));
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_NOTHING && !mv_exists(nw, ""));
    mv_puts(old, "switch-save-editor.nro", "NRO0");
    CHECK(!appdir_move_needed(old));
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_NOTHING && mv_iss(old, "switch-save-editor.nro", "NRO0"));

    /* 1. A normal move into the folder the store installed the app in. */
    static u8 big[3 * 1024 * 1024 + 17];
    for (size_t i = 0; i < sizeof(big); i++) big[i] = (u8)(i * 2654435761u >> 13);
    mv_puts(old, "settings.ini", "dark_theme=0\n");
    mv_put(old, "backups/0100F8F0000A2000/20260101-000000 Before saving changes/save.dat", big, sizeof(big));
    mv_puts(old, "backups/0100F8F0000A2000/20260202-000000 Manual/save.dat", "second");
    mv_puts(old, "downloads/a.zip", "zip");
    mv_puts(old, "splatoon3/main", "keys");
    char emp[800];
    snprintf(emp, sizeof(emp), "%s/pictures/0100000000AB0000", old);
    fs_mkdirs(emp);
    mv_puts(nw, "savequill.nro", "NRO1");
    CHECK(appdir_move_needed(old));
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED);
    CHECK(r.files == 5 && r.conflicts == 0 && r.kept == 0 && r.old_app && r.left_behind);
    CHECK(mv_iss(nw, "settings.ini", "dark_theme=0\n") && mv_iss(nw, "savequill.nro", "NRO1"));
    CHECK(mv_is(nw, "backups/0100F8F0000A2000/20260101-000000 Before saving changes/save.dat", big, sizeof(big)));
    CHECK(mv_iss(nw, "backups/0100F8F0000A2000/20260202-000000 Manual/save.dat", "second"));
    CHECK(mv_iss(nw, "downloads/a.zip", "zip") && mv_iss(nw, "splatoon3/main", "keys"));
    CHECK(mv_exists(nw, "pictures/0100000000AB0000") && !mv_exists(nw, APPDIR_STAGING));
    CHECK(!mv_exists(old, "settings.ini") && !mv_exists(old, "backups") && !mv_exists(old, "pictures"));
    CHECK(mv_iss(old, "switch-save-editor.nro", "NRO0"));
    CHECK(!appdir_move_needed(old));
    /* The oldest backup is still the oldest by name, so the cleanup still never deletes it. */
    mv_clear(base);

    /* 2. Both folders have files: nothing is lost, the new folder's copy wins. */
    mv_puts(old, "settings.ini", "A");
    mv_puts(old, "backups/g/b1/f", "same");
    mv_puts(old, "x.txt", "old");
    mv_puts(nw, "settings.ini", "B");
    mv_puts(nw, "backups/g/b1/f", "same");
    mv_puts(nw, "x.txt", "new");
    mv_puts(nw, APPDIR_CONFLICT "/x.txt", "other");
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.conflicts == 2 && r.files == 3);
    CHECK(mv_iss(nw, "settings.ini", "B") && mv_iss(nw, "x.txt", "new") && mv_iss(nw, "backups/g/b1/f", "same"));
    CHECK(mv_iss(nw, APPDIR_CONFLICT "/settings.ini", "A") && mv_iss(nw, APPDIR_CONFLICT "/x.txt", "other"));
    CHECK(mv_iss(nw, APPDIR_CONFLICT "-2/x.txt", "old"));
    CHECK(!mv_exists(old, "") && !r.left_behind && !r.old_app);
    mv_clear(base);

    /* 3. A copy fails part way (a full SD card): every copy made is removed, nothing in either folder changes. */
    mv_puts(old, "settings.ini", "S");
    mv_puts(old, "backups/g/1/f", "one");
    mv_puts(old, "backups/g/2/f", "two");
    mv_puts(old, "backups/h/1/f", "three");
    mv_puts(old, "downloads/z", "four");
    mv_puts(nw, "savequill.nro", "NRO1");
    mv_puts(nw, "backups/g/1/f", "one");   /* already there: kept */
    for (int after = 0; after < 4; after++) {
        uLong ho = mv_hash(old), hn = mv_hash(nw);
        appdir_test_fail_after = after;
        CHECK(appdir_move(old, nw, &r) == -1 && r.state == APPDIR_FAILED && strstr(r.error, "full"));
        appdir_test_fail_after = -1;
        CHECK(mv_hash(old) == ho && mv_hash(nw) == hn);
        CHECK(!mv_exists(nw, APPDIR_STAGING) && !mv_exists(nw, "downloads") && !mv_exists(nw, "backups/h"));
    }
    /* With room again, it works. */
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.files == 5);
    CHECK(mv_iss(nw, "backups/h/1/f", "three") && mv_iss(nw, "downloads/z", "four") && !mv_exists(old, ""));
    mv_clear(base);

    /* 3b. A copy that doesn't match its original (a bad SD card) stops the move the same way. */
    mv_puts(old, "settings.ini", "S");
    mv_puts(old, "backups/g/1/f", "one");
    {
        uLong ho = mv_hash(old);
        appdir_test_spoil = true;
        CHECK(appdir_move(old, nw, &r) == -1 && r.state == APPDIR_FAILED && strstr(r.error, "match"));
        appdir_test_spoil = false;
        CHECK(mv_hash(old) == ho && !mv_exists(nw, ""));
    }
    /* 3c. A file that changes after it was copied stays in the old folder. */
    snprintf(s_mv_changed, sizeof(s_mv_changed), "%s/settings.ini", old);
    appdir_test_between = mv_change_one;
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.kept == 1 && r.left_behind);
    appdir_test_between = NULL;
    CHECK(mv_iss(old, "settings.ini", "changed") && mv_iss(nw, "settings.ini", "S") && !mv_exists(old, "backups"));
    mv_clear(base);

    /* 4. A move that was stopped (power off) left copies and the staging folder: it finishes cleanly. */
    mv_puts(old, "settings.ini", "S");
    mv_puts(old, "backups/g/1/f", "one");
    mv_puts(nw, "settings.ini", "S");
    mv_puts(nw, APPDIR_STAGING "/0", "half a fi");
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.conflicts == 0 && r.files == 2);
    CHECK(mv_iss(nw, "backups/g/1/f", "one") && !mv_exists(nw, APPDIR_STAGING) && !mv_exists(old, ""));
    mv_clear(base);

    /* 5. A file where the new folder has a folder of the same name, and the other way round. */
    mv_puts(old, "pictures", "a file");
    mv_puts(old, "downloads/q", "dl");
    mv_puts(nw, "pictures/x.png", "png");
    mv_puts(nw, "downloads", "a file too");
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.conflicts == 2);
    CHECK(mv_iss(nw, APPDIR_CONFLICT "/pictures", "a file") && mv_iss(nw, APPDIR_CONFLICT "/downloads/q", "dl"));
    CHECK(mv_iss(nw, "pictures/x.png", "png") && mv_iss(nw, "downloads", "a file too") && !mv_exists(old, ""));
    mv_clear(base);

    /* 6. A link in the old folder is never followed or deleted; the folder stays for it. */
    mv_puts(old, "settings.ini", "S");
    char lnk[800];
    snprintf(lnk, sizeof(lnk), "%s/link", old);
    CHECK(symlink("/etc", lnk) == 0);
    CHECK(appdir_move(old, nw, &r) == 0 && r.state == APPDIR_MOVED && r.kept == 1 && r.left_behind);
    CHECK(mv_exists(old, "link") && !mv_exists(nw, "link") && mv_iss(nw, "settings.ini", "S"));
    unlink(lnk);
    mv_clear(base);

    /* 7. Folders that overlap are refused. */
    mv_puts(old, "settings.ini", "S");
    char inner[800];
    snprintf(inner, sizeof(inner), "%s/inner", old);
    uLong ho = mv_hash(old);
    CHECK(appdir_move(old, inner, &r) == -1 && r.state == APPDIR_FAILED && mv_hash(old) == ho);
    CHECK(appdir_move(old, old, &r) == -1 && mv_hash(old) == ho);
    mv_clear(base);

    /* 8. Settings: a backup folder inside the old folder follows the move. */
    char ini[800], want[800], val[800];
    mv_clear(plat_app_dir_old());
    fs_mkdirs(plat_app_dir());
    snprintf(ini, sizeof(ini), "%s/settings.ini", plat_app_dir());
    FILE *f = fopen(ini, "w");
    fprintf(f, "backup_root=%s/backups/\n", plat_app_dir_old());
    fclose(f);
    settings_load();
    snprintf(want, sizeof(want), "%s/backups", plat_app_dir());
    CHECK(!strcmp(g_set.backup_root, want));
    snprintf(val, sizeof(val), "%s/backups", plat_app_dir_old());
    CHECK(settings_check_root(val) != NULL);
    snprintf(val, sizeof(val), "%s-two/backups", plat_app_dir_old());   /* only a similar name: allowed */
    CHECK(settings_check_root(val) == NULL);
    f = fopen(ini, "w");
    fprintf(f, "backup_root=%s\n", val);
    fclose(f);
    settings_load();
    CHECK(!strcmp(g_set.backup_root, val));
    /* While the old folder is kept (its move failed), nothing is changed. */
    plat_app_dir_keep_old(true);
    CHECK(!strcmp(plat_app_dir(), plat_app_dir_old()));
    snprintf(val, sizeof(val), "%s/backups", plat_app_dir_old());
    CHECK(settings_check_root(val) == NULL);
    fs_mkdirs(plat_app_dir());
    snprintf(ini, sizeof(ini), "%s/settings.ini", plat_app_dir());
    f = fopen(ini, "w");
    fprintf(f, "backup_root=%s\n", val);
    fclose(f);
    settings_load();
    CHECK(!strcmp(g_set.backup_root, val));
    unlink(ini);
    mv_clear(plat_app_dir_old());
    plat_app_dir_keep_old(false);
    snprintf(ini, sizeof(ini), "%s/settings.ini", plat_app_dir());
    unlink(ini);
    settings_defaults(&g_set);
    printf("appdir ok\n");
}


/* ---------- home screen: zip export, the Apps list, user filtering ---------- */

static bool put_file(const char *path, const void *b, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(b, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

static bool zw_fail_cb(void *ud, u64 done, u64 total) { (void)total; return done < *(u64 *)ud; }

static void test_zipw(const char *root)
{
    char src[PATH_LEN], z1[PATH_LEN], p[PATH_LEN + 64], cmd[PATH_LEN * 4 + 400];
    snprintf(src, sizeof(src), "%s/zw_src", root);
    snprintf(z1, sizeof(z1), "%s/zw_out.zip", root);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' '%s' '%s.part'", src, z1, z1);
    CHECK(system(cmd) == 0);
    /* An empty save is refused. */
    CHECK(fs_mkdirs(src) == 0);
    ZipwResult r;
    CHECK(zipw_dir(src, z1, NULL, NULL, &r) != 0 && strstr(r.error, "empty") && access(z1, F_OK) != 0);
    /* Files in nested folders, an empty folder, a non-ASCII name, a big compressible file and a link. */
    snprintf(p, sizeof(p), "%s/a/b/c", src); CHECK(fs_mkdirs(p) == 0);
    snprintf(p, sizeof(p), "%s/empty", src); CHECK(fs_mkdirs(p) == 0);
    snprintf(p, sizeof(p), "%s/save.dat", src); CHECK(put_file(p, "hello save", 10));
    snprintf(p, sizeof(p), "%s/a/b/c/deep.bin", src);
    u8 *big = malloc(300000);
    CHECK(big != NULL);
    if (!big) return;
    for (int i = 0; i < 300000; i++) big[i] = (u8)(i % 7 == 0 ? i * 31 : 0x41);
    CHECK(put_file(p, big, 300000));
    snprintf(p, sizeof(p), "%s/a/caf\xc3\xa9.txt", src); CHECK(put_file(p, "", 0));
    snprintf(p, sizeof(p), "%s/link", src); CHECK(symlink("/etc/passwd", p) == 0);
    CHECK(zipw_dir(src, z1, NULL, NULL, &r) == 0);
    CHECK(r.files == 3 && r.dirs == 4 && r.bytes_in == 300010 && r.zip_size > 0 && r.zip_size < 300000);
    snprintf(p, sizeof(p), "%s.part", z1);
    CHECK(access(p, F_OK) != 0);
    Zip z;
    CHECK(zip_open(&z, z1) == ZIP_OK);
    if (z.f) {
        int seen = 0;
        for (int i = 0; i < z.count; i++) {
            if (!z.e[i].is_dir) CHECK(zip_check(&z, i) == ZIP_OK);
            CHECK(!strstr(z.e[i].name, "link") && !z.e[i].is_link && z.e[i].name[0] != '/');
            if (!strcmp(z.e[i].name, "a/b/c/deep.bin")) { seen++; CHECK(z.e[i].usize == 300000 && z.e[i].method == 8); }
            if (!strcmp(z.e[i].name, "empty/")) { seen++; CHECK(z.e[i].is_dir); }
            if (!strcmp(z.e[i].name, "a/caf\xc3\xa9.txt")) { seen++; CHECK(z.e[i].usize == 0); }
            if (!strcmp(z.e[i].name, "save.dat")) {
                seen++;
                snprintf(p, sizeof(p), "%s/zw_x.dat", root);
                CHECK(zip_extract(&z, i, p) == ZIP_OK);
                char b[32] = { 0 };
                FILE *xf = fopen(p, "rb");
                size_t n = xf ? fread(b, 1, sizeof(b), xf) : 0;
                if (xf) fclose(xf);
                CHECK(n == 10 && !memcmp(b, "hello save", 10));
                remove(p);
            }
        }
        CHECK(seen == 4 && z.count == 7);
        zip_close(&z);
    }
    /* Python's own zip reader agrees (CRCs and names). */
    const char *py = getenv("UNIT_PY");
    if (py && *py) {
        snprintf(cmd, sizeof(cmd), "%s -I -c \"import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None; "
                 "n=sorted(z.namelist()); assert 'a/caf\\u00e9.txt' in n, n; assert len(n)==7, n\" '%s'", py, z1);
        CHECK(system(cmd) == 0);
    }
    /* Never over an existing file. */
    CHECK(zipw_dir(src, z1, NULL, NULL, &r) != 0 && strstr(r.error, "already"));
    /* A write that fails part way, and a cancel, leave nothing behind. */
    char z2[PATH_LEN + 16];
    snprintf(z2, sizeof(z2), "%s/zw_fail.zip", root);
    zipw_test_fail_after = 300;   /* the whole zip is only a few KB */
    CHECK(zipw_dir(src, z2, NULL, NULL, &r) != 0 && r.error[0] && !r.cancelled);
    zipw_test_fail_after = -1;
    CHECK(access(z2, F_OK) != 0);
    snprintf(p, sizeof(p), "%s.part", z2);
    CHECK(access(p, F_OK) != 0);
    u64 stop = 100;
    CHECK(zipw_dir(src, z2, zw_fail_cb, &stop, &r) != 0 && r.cancelled);
    CHECK(access(z2, F_OK) != 0 && access(p, F_OK) != 0);
    /* Safe names. */
    char o[64];
    zipw_safe_name("Pok\xc3\xa9mon: Sword/Shield", o, sizeof(o)); CHECK(!strcmp(o, "Pok_mon_ Sword_Shield"));
    zipw_safe_name("../../x", o, sizeof(o)); CHECK(!strchr(o, '/') && o[0] != '.');
    zipw_safe_name("", o, sizeof(o)); CHECK(!strcmp(o, "save"));
    zipw_safe_name("\xe3\x81\x82\xe3\x81\x84", o, sizeof(o)); CHECK(o[0] && o[0] != '.' && !strchr(o, '/'));
    zipw_safe_name("  .hidden", o, sizeof(o)); CHECK(o[0] != '.' && o[0] != ' ');
    zipw_safe_name("ABCDEFGHIJKLMNOPQRSTUVWXYZ", o, 8); CHECK(strlen(o) == 7);
    free(big);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' '%s'", src, z1);
    CHECK(system(cmd) == 0);
}

static const char CAT_GOOD[] =
    "{\"apps\":[{\"id\":\"savequill\",\"name\":\"Savequill\",\"version\":\"0.20.0\",\"description\":\"Save editor \\u00e9 \\ud83d\\ude00\","
    "\"url\":\"https://github.com/tester/savequill/releases/download/v0.20.0/savequill.nro\","
    "\"sha256\":\"%s\",\"size\":%u}]}";

static void hex32(const u8 *h, char *out)
{
    for (int i = 0; i < 32; i++) sprintf(out + i * 2, "%02x", h[i]);
}

/* A small but well-formed .nro: header, then an ASET with a NACP that has a version. */
static u8 *fake_nro(const char *version, size_t *n)
{
    size_t nro = 0x1000, nacp_off = 0x100, total = nro + nacp_off + 0x4000;
    u8 *b = calloc(1, total);
    if (!b) return NULL;
    memcpy(b + 0x10, "NRO0", 4);
    b[0x18] = (u8)nro; b[0x19] = (u8)(nro >> 8);
    u8 *a = b + nro;
    memcpy(a, "ASET", 4);
    a[0x18] = (u8)nacp_off;
    a[0x19] = (u8)(nacp_off >> 8);
    a[0x20] = 0x00; a[0x21] = 0x40;   /* NACP size 0x4000 */
    memcpy(a + nacp_off + 0x3060, version, strlen(version));
    *n = nro + nacp_off + 0x4000;
    return b;
}

static void test_catalog(const char *root)
{
    CHECK(catalog_ready());
    CHECK(!strcmp(CATALOG_URL, "https://raw.githubusercontent.com/tester/Savequill/main/apps.json"));
    size_t nn = 0;
    u8 *nro = fake_nro("0.20.0", &nn);
    CHECK(nro != NULL);
    if (!nro) return;
    Sha256 sh;
    u8 h[32];
    sha256_init(&sh); sha256_update(&sh, nro, nn); sha256_final(&sh, h);
    char hx[65], js[2048], why[200];
    hex32(h, hx);
    Catalog *c = malloc(sizeof(*c));
    CHECK(c != NULL);
    if (!c) { free(nro); return; }
    snprintf(js, sizeof(js), CAT_GOOD, hx, (unsigned)nn);
    CHECK(catalog_parse((const u8 *)js, strlen(js), c, why, sizeof(why)));
    CHECK(c->count == 1 && c->skipped == 0);
    const CatApp *a = &c->apps[0];
    CHECK(!strcmp(a->id, "savequill") && !strcmp(a->version, "0.20.0") && a->size == nn && !memcmp(a->sha256, h, 32));
    CHECK(!strcmp(a->description, "Save editor \xc3\xa9 \xf0\x9f\x98\x80"));
    /* Every bad entry is skipped, not trusted. */
    static const struct { const char *from, *to; } bad[] = {
        { "https://github.com/tester/", "https://github.com/someone/" },        /* another account */
        { "https://github.com/tester/", "http://github.com/tester/" },
        { "savequill.nro\"", "savequill.zip\"" },
        { "/releases/download/", "/raw/main/" },
        { "v0.20.0/savequill", "v0.20.0/../savequill" },
        { "v0.20.0/savequill", "v0.20.0/%2e%2e/savequill" },
        { "v0.20.0/savequill", "v0.20.0//savequill" },
        { "savequill.nro\"", "savequill.nro?x=1\"" },
        { "\"id\":\"savequill\"", "\"id\":\"../x\"" },
        { "\"id\":\"savequill\"", "\"id\":\"Save Quill\"" },
        { "\"id\":\"savequill\"", "\"id\":\"\"" },
        { "\"version\":\"0.20.0\"", "\"version\":\"beta\"" },
        { "\"name\":\"Savequill\"", "\"name\":\"a\\nb\"" },
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        char b2[2048];
        const char *at = strstr(js, bad[i].from);
        CHECK(at != NULL);
        if (!at) continue;
        snprintf(b2, sizeof(b2), "%.*s%s%s", (int)(at - js), js, bad[i].to, at + strlen(bad[i].from));
        bool ok = catalog_parse((const u8 *)b2, strlen(b2), c, why, sizeof(why));
        if (!(ok && c->count == 0 && c->skipped == 1)) printf("catalog bad case %zu not skipped\n", i);
        CHECK(ok && c->count == 0 && c->skipped == 1);
    }
    char b3[2048];
    snprintf(b3, sizeof(b3), CAT_GOOD, "00", (unsigned)nn);   /* short hash */
    CHECK(catalog_parse((const u8 *)b3, strlen(b3), c, why, sizeof(why)) && c->count == 0 && c->skipped == 1);
    snprintf(b3, sizeof(b3), CAT_GOOD, hx, 0u);
    CHECK(catalog_parse((const u8 *)b3, strlen(b3), c, why, sizeof(why)) && c->count == 0);
    snprintf(b3, sizeof(b3), CAT_GOOD, hx, (unsigned)CATALOG_MAX_NRO + 1);
    CHECK(catalog_parse((const u8 *)b3, strlen(b3), c, why, sizeof(why)) && c->count == 0);
    /* The same id twice: only the first counts. */
    char two[4096];
    const char *inner = strchr(js, '[') + 1;
    size_t il = strlen(inner) - 2;   /* drop "]}" */
    snprintf(two, sizeof(two), "{\"apps\":[%.*s,%.*s]}", (int)il, inner, (int)il, inner);
    CHECK(catalog_parse((const u8 *)two, strlen(two), c, why, sizeof(why)) && c->count == 1 && c->skipped == 1);
    /* Damaged files. */
    static const char *const broken[] = { "", "[]", "{\"apps\":", "{\"apps\":[{]}", "{\"apps\":{}}", "{\"x\":1}", "\xff\xfe" };
    for (size_t i = 0; i < sizeof(broken) / sizeof(broken[0]); i++) {
        why[0] = 0;
        /* Either the whole file is refused, or the damaged entry is left out: nothing is ever trusted. */
        bool ok = catalog_parse((const u8 *)broken[i], strlen(broken[i]), c, why, sizeof(why));
        CHECK(ok ? c->count == 0 && c->skipped >= 1 : why[0] != 0);
        if (i != 3) CHECK(!ok);
    }
    CHECK(catalog_parse((const u8 *)"{\"apps\":[]}", 11, c, why, sizeof(why)) && c->count == 0);
    /* Versions. */
    CHECK(catalog_vcmp("0.19.0", "0.20.0") < 0 && catalog_vcmp("v1.0", "1.0.0") == 0 && catalog_vcmp("1.10", "1.9") > 0);
    CHECK(catalog_vcmp("2", "10") < 0 && catalog_vcmp("1.0.1", "1.0") > 0);
    /* The downloaded file. */
    char f[PATH_LEN], ver[24];
    snprintf(f, sizeof(f), "%s/cat_test.nro", root);
    CHECK(put_file(f, nro, nn));
    CHECK(catalog_parse((const u8 *)js, strlen(js), c, why, sizeof(why)) && c->count == 1);
    CHECK(catalog_check_file(f, &c->apps[0]) == NULL);
    CHECK(catalog_nro_version(f, ver, sizeof(ver)) && !strcmp(ver, "0.20.0"));
    nro[nn - 1] ^= 1;
    CHECK(put_file(f, nro, nn));
    CHECK(catalog_check_file(f, &c->apps[0]) != NULL);
    CHECK(put_file(f, nro, nn - 1));
    CHECK(catalog_check_file(f, &c->apps[0]) != NULL);
    CHECK(put_file(f, "not an nro", 10));
    CHECK(!catalog_nro_version(f, ver, sizeof(ver)));
    remove(f);
    CHECK(catalog_check_file(f, &c->apps[0]) != NULL);
    char d[PATH_LEN], file[PATH_LEN];
    CHECK(catalog_paths("sdmc:/switch", &c->apps[0], d, sizeof(d), file, sizeof(file)));
    CHECK(!strcmp(d, "sdmc:/switch/savequill") && !strcmp(file, "sdmc:/switch/savequill/savequill.nro"));
    free(c);
    free(nro);
}

static void test_sound(void)
{
    static int16_t buf[SND_RATE];
    for (int id = 0; id < SND_COUNT; id++) {
        int n = sound_make(id, buf, SND_RATE);
        CHECK(n > SND_RATE / 100 && n < SND_RATE / 2);       /* between 10 ms and half a second */
        int peak = 0;
        for (int i = 0; i < n; i++) if (abs(buf[i]) > peak) peak = abs(buf[i]);
        CHECK(peak > 2000 && peak < 32000);                   /* heard, and never clipped */
        CHECK(abs(buf[0]) < 600 && abs(buf[n - 1]) < 600);   /* starts and ends quietly: no click */
        CHECK(sound_make(id, buf, 10) == 10);                 /* stops at the buffer's end */
    }
    CHECK(sound_make(-1, buf, SND_RATE) == 0 && sound_make(SND_COUNT, buf, SND_RATE) == 0);
    CHECK(sound_make(0, NULL, SND_RATE) == 0 && sound_make(0, buf, 0) == 0);
    sound_play(SND_MOVE);   /* no audio opened: does nothing */
    sound_play(-5);
}

static void test_mask(void)
{
    Mask m;
    CHECK(!mask_new(&m, 0, 10) && !m.a);
    CHECK(!mask_new(&m, 2000, 10) && !m.a);
    CHECK(mask_new(&m, 40, 40));
    mask_circle(&m, MK_ADD, 20, 20, 10);
    CHECK(mask_at(&m, 20, 20) > 0.99f);               /* inside */
    CHECK(mask_at(&m, 2, 2) == 0.0f);                  /* outside */
    CHECK(mask_at(&m, -1, 5) == 0.0f && mask_at(&m, 40, 5) == 0.0f);   /* off the mask */
    float e = mask_at(&m, 29, 19);                     /* pixel centre 29.5 is 0.5 inside radius 10 at y 19.5 */
    CHECK(e > 0.2f && e < 1.0f);
    CHECK(fabsf(mask_at(&m, 10, 20) - mask_at(&m, 29, 20)) < 0.02f);   /* symmetric */
    float sum = 0;
    for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) sum += mask_at(&m, x, y);
    CHECK(fabsf(sum - 3.14159265f * 100) < 3);         /* area of the circle */
    mask_circle(&m, MK_CUT, 20, 20, 4);
    CHECK(mask_at(&m, 20, 20) < 0.01f && mask_at(&m, 27, 20) > 0.99f);
    mask_half(&m, MK_KEEP, 20, 20, -1, 0);             /* keep the left half only */
    CHECK(mask_at(&m, 27, 20) < 0.01f && mask_at(&m, 12, 20) > 0.99f);
    u8 a[1600];
    mask_to_alpha(&m, a);
    CHECK(a[20 * 40 + 12] == 255 && a[0] == 0);
    mask_free(&m);
    CHECK(!m.a && mask_at(&m, 0, 0) == 0.0f);

    CHECK(mask_new(&m, 30, 30));                       /* a triangle wound either way */
    float cw[6] = { 5, 25, 15, 5, 25, 25 }, ccw[6] = { 5, 25, 25, 25, 15, 5 };
    mask_poly(&m, MK_ADD, cw, 3);
    float in1 = mask_at(&m, 15, 18);
    mask_poly(&m, MK_CUT, ccw, 3);
    CHECK(in1 > 0.99f && mask_at(&m, 15, 18) < 0.01f);
    mask_poly(&m, MK_ADD, cw, 2);                      /* too few points: ignored */
    mask_poly(&m, MK_ADD, NULL, 3);
    CHECK(mask_at(&m, 15, 18) < 0.01f);
    mask_free(&m);
    CHECK(mask_new(&m, 30, 30));
    mask_rbox_ring(&m, MK_ADD, 0, 0, 30, 30, 6, 3);
    CHECK(mask_at(&m, 15, 1) > 0.99f && mask_at(&m, 15, 6) < 0.01f && mask_at(&m, 0, 0) < 0.5f);
    mask_lens(&m, MK_ADD, 5, 15, 25, 15, 0);           /* no bulge: nothing */
    mask_lens(&m, MK_ADD, 5, 15, 25, 15, 4);
    CHECK(mask_at(&m, 15, 15) > 0.99f && mask_at(&m, 15, 21) < 0.01f);
    mask_free(&m);

    CHECK(mask_new(&m, 50, 50));
    mask_soft_rbox(&m, 10, 10, 30, 30, 15, 5, 0.3f);
    CHECK(fabsf(mask_at(&m, 25, 25) - 0.3f) < 0.01f && mask_at(&m, 1, 1) == 0.0f);
    float mid = mask_at(&m, 25, 9);
    CHECK(mid > 0.05f && mid < 0.25f);
    mask_soft_rbox(&m, 10, 10, 30, 30, 15, 0, 1);      /* no blur: ignored */
    CHECK(fabsf(mask_at(&m, 25, 25) - 0.3f) < 0.01f);
    mask_free(&m);
}

static void test_home(void)
{
    SaveEntry s[6];
    memset(s, 0, sizeof(s));
    s[0].uid[0] = 1; s[0].uid[1] = 9; snprintf(s[0].user, sizeof(s[0].user), "Greg");
    s[1].uid[0] = 2; s[1].uid[1] = 9; snprintf(s[1].user, sizeof(s[1].user), "Sam");
    s[2].device = true;
    s[3].uid[0] = 1; s[3].uid[1] = 9; snprintf(s[3].user, sizeof(s[3].user), "Greg");
    s[4].uid[0] = 3; s[4].uid[1] = 9; snprintf(s[4].user, sizeof(s[4].user), "Kai");
    s[5].uid[0] = 2; s[5].uid[1] = 9; snprintf(s[5].user, sizeof(s[5].user), "Sam");
    HomeUser u[HOME_MAX_USERS];
    memset(u, 0, sizeof(u));
    CHECK(home_users(s, 6, u, HOME_MAX_USERS) == 3 && !strcmp(u[0].name, "Greg") && !strcmp(u[2].name, "Kai"));
    CHECK(home_users(s, 6, u, 2) == 2);
    int out[6];
    u64 g[2] = { 1, 9 };
    CHECK(home_filter(s, 6, g, out) == 3 && out[0] == 0 && out[1] == 2 && out[2] == 3);
    CHECK(home_filter(s, 6, NULL, out) == 6);
    u64 none[2] = { 7, 7 };
    CHECK(home_filter(s, 6, none, out) == 1 && out[0] == 2);
    CHECK(home_filter(s, 0, g, out) == 0);
    CHECK(home_max_scroll(0) == 0 && home_max_scroll(3) == 0 && home_max_scroll(40) > 0);
    float sc = 0;
    for (int i = 0; i < 40; i++) {
        sc = home_reveal(sc, i, 40);
        CHECK(sc >= 0 && sc <= home_max_scroll(40));
    }
    CHECK(home_reveal(sc, 0, 40) == 0);
}

static void test_slots(const char *root)
{
    char save[600], p[PATH_LEN], dir[PATH_LEN], safety[PATH_LEN], nm[SLOT_NAME];
    snprintf(save, sizeof(save), "%s/ssave", root);
    sh("rm -rf '%s' '%s/sbk'", save, root);
    sh("mkdir -p '%s/d'%s", save, "");
    sh("echo one > '%s/save.dat' && head -c 50000 /dev/urandom > '%s/d/big.bin'", save, save);
    SaveEntry e;
    memset(&e, 0, sizeof(e));
    e.app_id = 0x0100000000010000ull;
    e.uid[0] = 7;
    e.uid[1] = 8;
    snprintf(e.game, sizeof(e.game), "Slot game");
    snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s/sbk", root);
    int keep_max = g_set.max_backups;
    g_set.max_backups = 2;

    /* names: control characters, ends, length and broken letters */
    slot_clean_name("  my\n\nsave\t ", 3, nm, sizeof(nm));         CHECK(!strcmp(nm, "my save"));
    slot_clean_name("", 3, nm, sizeof(nm));                        CHECK(!strcmp(nm, "Slot 3"));
    slot_clean_name(NULL, 4, nm, sizeof(nm));                      CHECK(!strcmp(nm, "Slot 4"));
    slot_clean_name("a\xff\xc3" "b\xc3\xa9", 1, nm, sizeof(nm));   CHECK(!strcmp(nm, "ab\xc3\xa9"));
    {
        char longn[200];
        memset(longn, 0, sizeof(longn));
        for (int i = 0; i < 60; i++) memcpy(longn + i * 2, "\xc3\xa9", 2);
        slot_clean_name(longn, 1, nm, sizeof(nm));
        CHECK(strlen(nm) == 46 && strlen(nm) < SLOT_NAME);         /* whole letters only */
        slot_clean_name("abcdef", 1, nm, 4);                       CHECK(!strcmp(nm, "abc"));
        slot_clean_name("", 10, nm, 4);                            CHECK(!strcmp(nm, "Slo"));
    }

    Slot sl[SLOT_MAX];
    CHECK(slots_list(&e, sl) == 0 && !sl[0].used && !sl[SLOT_MAX - 1].used);
    CHECK(!slot_path(&e, 0, p, sizeof(p)) && !slot_path(&e, SLOT_MAX + 1, p, sizeof(p)));
    CHECK(slot_save(&e, save, 0, "x") != 0 && slot_save(&e, save, SLOT_MAX + 1, "x") != 0);
    CHECK(slot_delete(&e, 1) != 0 && slot_rename(&e, 1, "x") != 0 && slot_rename(&e, -1, "x") != 0);
    CHECK(slot_load(&e, 1, "save", save, safety, sizeof(safety)) != 0 && safety[0] == 0);

    /* save, list, the copy matches */
    CHECK(slot_save(&e, save, 1, "First\nline") == 0);
    CHECK(slot_path(&e, 1, p, sizeof(p)) && sh("diff -r '%s' '%s'", save, p) == 0);
    CHECK(slots_list(&e, sl) == 1 && sl[0].used && !strcmp(sl[0].name, "First line") && strlen(sl[0].when) == 16);
    CHECK(slots_dir(&e, dir, sizeof(dir)) && strstr(dir, "/sbk/0100000000010000/") && !strcmp(dir + strlen(dir) - 6, "/slots"));
    sh("echo two > '%s/save.dat'%s", save, "");
    CHECK(slot_save(&e, save, SLOT_MAX, "") == 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[SLOT_MAX - 1].name, "Slot 10"));

    /* backups never list, count or prune slots */
    char **names;
    int n = backup_list(&e, &names);
    CHECK(n == 0);
    backup_free_list(names, n > 0 ? n : 0);
    for (int i = 0; i < 4; i++) { char b[PATH_LEN]; CHECK(backup_make(&e, save, b, sizeof(b), NULL) == 0); }
    n = backup_list(&e, &names);
    CHECK(n == 2);
    backup_free_list(names, n > 0 ? n : 0);
    CHECK(slots_list(&e, sl) == 2);

    /* load: the slot goes in, the save from before is backed up with a note */
    CHECK(slot_load(&e, 1, "save", save, safety, sizeof(safety)) == 0);
    CHECK(sh("grep -q one '%s/save.dat'%s", save, "") == 0 && sh("diff -r '%s' '%s'", save, p) == 0);
    CHECK(safety[0] && sh("grep -q two '%s/save.dat' && grep -q 'slot 1 (First line)' '%s.txt'", safety, safety) == 0);
    CHECK(slot_load(&e, 2, "save", save, safety, sizeof(safety)) != 0 && safety[0] == 0);   /* empty slot */

    /* replace: a failed copy keeps the old slot whole; a good one swaps it */
    CHECK(slot_save(&e, "/nonexistent-save", 1, "New") != 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[0].name, "First line") && sh("grep -q one '%s/save.dat'%s", p, "") == 0);
    CHECK(sh("ls '%s' | grep -c new | grep -q '^0$'", dir, "") == 0);
    sh("echo three > '%s/save.dat'%s", save, "");
    CHECK(slot_save(&e, save, 1, "Third") == 0);
    CHECK(sh("grep -q three '%s/save.dat' && ! test -e '%s.old'", p, p) == 0 && sh("! test -e '%s.new'%s", p, "") == 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[0].name, "Third"));

    /* a swap cut off after the old copy moved aside is undone */
    CHECK(sh("mv '%s' '%s.old'", p, p) == 0);
    CHECK(slots_list(&e, sl) == 2 && sl[0].used && sh("grep -q three '%s/save.dat'%s", p, "") == 0);

    /* rename keeps the date; a hand-edited info file is cleaned when read */
    char when[24];
    snprintf(when, sizeof(when), "%s", sl[0].when);
    CHECK(slot_rename(&e, 1, " Boss\rfight ") == 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[0].name, "Boss fight") && !strcmp(sl[0].when, when));
    CHECK(sh("printf '\\033[2Jx\\n\\n' > '%s.txt'", p, "") == 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[0].name, "[2Jx") && sl[0].when[0] == 0);
    CHECK(sh("rm '%s.txt'", p, "") == 0);
    CHECK(slots_list(&e, sl) == 2 && !strcmp(sl[0].name, "Slot 1"));

    /* delete removes the folder and its info, and nothing else */
    CHECK(slot_delete(&e, 1) == 0);
    CHECK(slots_list(&e, sl) == 1 && !sl[0].used && sl[SLOT_MAX - 1].used && !fs_is_dir(p));
    CHECK(sh("! test -e '%s.txt'", p, "") == 0);
    CHECK(slot_delete(&e, SLOT_MAX) == 0 && slots_list(&e, sl) == 0);
    n = backup_list(&e, &names);
    CHECK(n == 2);   /* the backups are still there */
    backup_free_list(names, n > 0 ? n : 0);
    g_set.max_backups = keep_max;
}

static void test_search(void)
{
    char n[64];
    search_norm("  The Legend of Zelda: Tears of the Kingdom!  ", n, sizeof(n));
    CHECK(!strcmp(n, "the legend of zelda tears of the kingdom"));
    search_norm("Pok\xc3\xa9mon \xc3\x89\xc3\xa9 \xc3\x97 x", n, sizeof(n));   /* é É, and × is not a letter */
    CHECK(!strcmp(n, "pokemon ee x"));
    search_norm("Luigi's Mansion \xe2\x80\x99" "3\xe2\x80\x94HD", n, sizeof(n));
    CHECK(!strcmp(n, "luigis mansion 3 hd"));
    search_norm("\xe3\x81\x82\xe3\x81\x84 OK", n, sizeof(n));             /* other letters stay */
    CHECK(!strcmp(n, "\xe3\x81\x82\xe3\x81\x84 ok"));
    search_norm("bad\xff\xc3" "x\xe3\x81", n, sizeof(n));                  /* broken letters are dropped */
    CHECK(!strcmp(n, "badx"));
    search_norm("abcdefghij", n, 5);
    CHECK(!strcmp(n, "abc"));
    search_norm(NULL, n, sizeof(n));
    CHECK(n[0] == 0);
    search_norm("abc", n, 1);
    CHECK(n[0] == 0);
    {   /* a long name never runs past the end */
        char big[2000];
        memset(big, 'a', sizeof(big) - 1);
        big[sizeof(big) - 1] = 0;
        search_norm(big, n, sizeof(n));
        CHECK(strlen(n) < sizeof(n));
        CHECK(search_match(big, "aaa") && !search_match(big, "b"));
        for (int i = 0; i + 3 < (int)sizeof(big); i += 3) memcpy(big + i, "\xc3\xa9 ", 3);
        search_norm(big, n, sizeof(n));
        CHECK(strlen(n) < sizeof(n));
    }

    CHECK(search_match("Super Mario Odyssey", "mario"));
    CHECK(search_match("Super Mario Odyssey", "MAR"));
    CHECK(search_match("Super Mario Odyssey", "odyssey mario"));       /* any order */
    CHECK(!search_match("Super Mario Odyssey", "mario kart"));
    CHECK(search_match("Pokemon Scarlet", "pok\xc3\xa9mon"));
    CHECK(search_match("Pok\xc3\xa9mon Scarlet", "pokemon"));
    CHECK(search_match("Luigi's Mansion 3", "luigis 3"));
    CHECK(search_match("Luigi's Mansion 3", "luigi"));
    CHECK(search_match("The Legend of Zelda: Tears of the Kingdom", "zelda: tears"));
    CHECK(!search_match("Celeste", ""));
    CHECK(!search_match("Celeste", "  !! "));
    CHECK(!search_match("Celeste", NULL));
    CHECK(!search_match(NULL, "x"));
    CHECK(search_match("Hades", "hades"));
    CHECK(!search_match("Hades", "shades"));
}

/* ---------- Send to PC ---------- */

static void xf_put(int which, const char *name, size_t size, unsigned seed)
{
    char p[PATH_LEN], d[PATH_LEN];
    CHECK(xf_dir(which, d, sizeof(d)) && path_join(p, sizeof(p), d, name));
    FILE *f = fopen(p, "wb");
    CHECK(f != NULL);
    if (!f) return;
    for (size_t i = 0; i < size; i++) fputc((int)((i * 31 + seed) & 0xFF), f);
    fclose(f);
}

static bool xf_same(int which, const char *name, size_t size, unsigned seed)
{
    char p[PATH_LEN];
    if (!xf_path(which, name, p, sizeof(p))) return false;
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    bool ok = true;
    size_t i = 0;
    int c;
    while ((c = fgetc(f)) != EOF) { if (c != (int)((i * 31 + seed) & 0xFF)) ok = false; i++; }
    fclose(f);
    return ok && i == size;
}

static void xf_wipe(void)
{
    char d[PATH_LEN];
    for (int w = 0; w < XF_COUNT; w++) if (xf_dir(w, d, sizeof(d))) fs_delete_contents(d);
}

static int xf_count_dir(int which)
{
    char d[PATH_LEN];
    if (!xf_dir(which, d, sizeof(d))) return -1;
    DIR *dd = opendir(d);
    int n = 0;
    struct dirent *de;
    while (dd && (de = readdir(dd))) if (strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) n++;
    if (dd) closedir(dd);
    return n;
}

static void test_transfer(void)
{
    CHECK(xf_name_ok("save.zip"));
    CHECK(xf_name_ok("Super Mario Odyssey - Player 1 - 20261217-101010.zip"));
    CHECK(xf_name_ok("Pok\xc3\xa9mon (2).ZIP"));
    CHECK(xf_name_ok("Tom's & Jerry.zip"));
    CHECK(!xf_name_ok(".zip") && !xf_name_ok("a.zi") && !xf_name_ok("save.txt") && !xf_name_ok(NULL));
    CHECK(!xf_name_ok("../x.zip") && !xf_name_ok("a/b.zip") && !xf_name_ok("a\\b.zip") && !xf_name_ok("c:x.zip"));
    CHECK(!xf_name_ok(".hidden.zip") && !xf_name_ok(" a.zip") && !xf_name_ok("a.zip ") && !xf_name_ok("a\nb.zip"));
    CHECK(!xf_name_ok("a?.zip") && !xf_name_ok("a*.zip") && !xf_name_ok("a\".zip") && !xf_name_ok("a<.zip") && !xf_name_ok("a|.zip"));
    CHECK(!xf_name_ok("bad\xff.zip") && !xf_name_ok("bad\xc3.zip") && !xf_name_ok("over\xc0\xaf.zip") && !xf_name_ok("x\x7f.zip"));
    {
        char big[200];
        memset(big, 'a', sizeof(big));
        strcpy(big + XF_NAME - 5, ".zip");      /* 127 bytes: fits */
        CHECK(xf_name_ok(big));
        strcpy(big + XF_NAME - 4, ".zip");      /* 128: too long */
        CHECK(!xf_name_ok(big));
    }

    xf_wipe();
    char d[PATH_LEN], p[PATH_LEN];
    xf_put(XF_IN, "one.zip", 10, 1);
    xf_put(XF_IN, "note.txt", 10, 1);
    xf_put(XF_IN, ".12345678.part", 10, 1);
    CHECK(xf_dir(XF_IN, d, sizeof(d)) && path_join(p, sizeof(p), d, "folder.zip") && fs_mkdirs(p) == 0);
    XfFile files[8];
    int n = xf_list(XF_IN, files, 8);
    CHECK(n == 1 && !strcmp(files[0].name, "one.zip") && files[0].size == 10);
    xf_clean_parts();
    CHECK(xf_count_dir(XF_IN) == 3);          /* the .part went; others stay */
    char tmp[PATH_LEN];
    CHECK(!xf_path(XF_IN, "../one.zip", tmp, sizeof(tmp)));

    XfRecv r;
    char why[120], fin[XF_NAME];
    CHECK(!xf_recv_begin(&r, "x/y.zip", 5, why, sizeof(why)) && why[0]);
    CHECK(!xf_recv_begin(&r, "big.zip", XF_MAX_BYTES + 1, why, sizeof(why)) && strstr(why, "big"));
    CHECK(xf_recv_begin(&r, "one.zip", 5, why, sizeof(why)));
    CHECK(xf_recv_write(&r, "abc", 3) && !xf_recv_write(&r, "def", 3) && xf_recv_write(&r, "de", 2));
    CHECK(xf_recv_end(&r, fin, sizeof(fin)) && !strcmp(fin, "one (2).zip"));
    CHECK(xf_recv_begin(&r, "one.zip", 1, why, sizeof(why)) && xf_recv_write(&r, "z", 1) && xf_recv_end(&r, fin, sizeof(fin)) &&
          !strcmp(fin, "one (3).zip"));
    CHECK(xf_recv_begin(&r, "short.zip", 10, why, sizeof(why)) && xf_recv_write(&r, "abc", 3));
    CHECK(!xf_recv_end(&r, fin, sizeof(fin)) && fin[0] == 0);   /* not all of it came */
    CHECK(xf_recv_begin(&r, "gone.zip", 10, why, sizeof(why)) && xf_recv_write(&r, "abc", 3));
    xf_recv_abort(&r);
    xf_recv_abort(&r);                        /* twice is fine */
    CHECK(xf_count_dir(XF_IN) == 5);          /* one, one (2), one (3), note.txt, folder.zip: nothing half-done */
    CHECK(xf_delete(XF_IN, "one (3).zip") == 0 && xf_delete(XF_IN, "one (3).zip") != 0 && xf_delete(XF_IN, "../x.zip") != 0);
    u64 total = 0;
    CHECK(xf_free_space(&total) > 0 && total > 0);
    xf_wipe();
}

/* MTP with a pretend PC: the packets it sends are queued first, and everything the Switch writes is kept. */
typedef struct { u8 *p; size_t n; } Pkt;
typedef struct {
    Pkt in[64]; int nin, pos;
    Pkt out[4096]; int nout;
    int reset_at;          /* the read with this number returns -1 (cable pulled), -1 for never */
    int reads;
    int events[16];
} FakePc;

static void fp_free(FakePc *f)
{
    for (int i = 0; i < f->nin; i++) free(f->in[i].p);
    for (int i = 0; i < f->nout; i++) free(f->out[i].p);
    memset(f, 0, sizeof(*f));
    f->reset_at = -1;
}

static void fp_push(FakePc *f, const void *p, size_t n)
{
    if (f->nin >= 64) { CHECK(!"too many packets"); return; }
    f->in[f->nin].p = malloc(n ? n : 1);
    memcpy(f->in[f->nin].p, p, n);
    f->in[f->nin++].n = n;
}

static void w16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void w32(u8 *p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (8 * i)); }
static u16 r16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 r32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static void fp_cmd(FakePc *f, u16 op, u32 tid, int np, u32 a, u32 b, u32 c)
{
    u8 k[24];
    u32 ps[3] = { a, b, c };
    w32(k, 12 + 4 * (u32)np); w16(k + 4, 1); w16(k + 6, op); w32(k + 8, tid);
    for (int i = 0; i < np; i++) w32(k + 12 + 4 * i, ps[i]);
    fp_push(f, k, 12 + 4 * (size_t)np);
}

/* A data phase, cut into pieces of at most piece bytes (as reads would see it). */
static void fp_data(FakePc *f, u16 op, u32 tid, const u8 *pay, size_t n, size_t piece)
{
    u8 *all = malloc(n + 12);
    w32(all, (u32)(n + 12)); w16(all + 4, 2); w16(all + 6, op); w32(all + 8, tid);
    memcpy(all + 12, pay, n);
    for (size_t off = 0; off < n + 12; off += piece) fp_push(f, all + off, n + 12 - off < piece ? n + 12 - off : piece);
    free(all);
}

static int fp_read(void *ud, void *buf, size_t max)
{
    FakePc *f = ud;
    if (f->reads++ == f->reset_at) return -1;
    if (f->pos >= f->nin) return -2;
    Pkt *k = &f->in[f->pos++];
    if (k->n > max) { CHECK(!"packet bigger than the read"); return -2; }
    memcpy(buf, k->p, k->n);
    return (int)k->n;
}

static int fp_write(void *ud, const void *buf, size_t n)
{
    FakePc *f = ud;
    if (f->nout >= 4096) return -2;
    f->out[f->nout].p = malloc(n ? n : 1);
    if (n) memcpy(f->out[f->nout].p, buf, n);
    f->out[f->nout++].n = n;
    return 0;
}

static void fp_event(void *ud, int ev, const char *text, u64 done, u64 total)
{
    (void)text; (void)done; (void)total;
    FakePc *f = ud;
    if (ev >= 0 && ev < 16) f->events[ev]++;
}

/* One answer the Switch sent: the data (if any) and the response. */
typedef struct { bool has_data; u8 *data; size_t dlen; u16 code; u32 tid, p[3]; int np; bool zlp_ok; } Ans;

/* Walks the writes into answers. Checks that a data phase that ends on a whole packet has an empty packet after. */
static int fp_answers(FakePc *f, size_t packet, Ans *a, int max)
{
    int na = 0, i = 0;
    while (i < f->nout && na < max) {
        Ans *x = &a[na];
        memset(x, 0, sizeof(*x));
        x->zlp_ok = true;
        if (f->out[i].n >= 12 && r16(f->out[i].p + 4) == 2) {
            size_t len = r32(f->out[i].p), have = 0;
            x->has_data = true;
            x->data = malloc(len + 1);
            while (i < f->nout && have < len) {
                size_t k = f->out[i].n;
                if (have + k > len) { CHECK(!"data longer than its header"); k = len - have; }
                memcpy(x->data + have, f->out[i].p, k);
                have += k;
                bool last = have == len;
                if (!last && k % packet) { CHECK(!"a short packet in the middle of a data phase"); }
                i++;
            }
            if (len % packet == 0) x->zlp_ok = i < f->nout && f->out[i].n == 0, i += x->zlp_ok;
            else if (i < f->nout && f->out[i].n == 0) x->zlp_ok = false;
            x->dlen = len - 12;
            memmove(x->data, x->data + 12, x->dlen);
        }
        if (i < f->nout && f->out[i].n >= 12 && r16(f->out[i].p + 4) == 3) {
            x->code = r16(f->out[i].p + 6);
            x->tid = r32(f->out[i].p + 8);
            x->np = (int)(r32(f->out[i].p) - 12) / 4;
            for (int k = 0; k < x->np && k < 3; k++) x->p[k] = r32(f->out[i].p + 12 + 4 * k);
            i++;
        } else {
            CHECK(!"no response");
            i++;
        }
        na++;
    }
    return na;
}

static void ans_free(Ans *a, int n) { for (int i = 0; i < n; i++) free(a[i].data); }

/* ObjectInfo the PC sends before a file. */
static size_t obj_info(u8 *b, u32 parent, u16 fmt, u32 size, const u16 *name16, int nlen)
{
    memset(b, 0, 52);
    w32(b, 0x00010001); w16(b + 4, fmt); w32(b + 8, size); w32(b + 38, parent);
    u8 *p = b + 52;
    *p++ = (u8)(nlen + 1);
    for (int i = 0; i < nlen; i++) { w16(p, name16[i]); p += 2; }
    w16(p, 0); p += 2;
    for (int i = 0; i < 3; i++) *p++ = 0;   /* dates and keywords: empty */
    return (size_t)(p - b);
}

static int a16(const char *s, u16 *out) { int n = 0; while (*s) out[n++] = (u8)*s++; return n; }

static void test_mtp(void)
{
    const size_t PK = 512;
    xf_wipe();
    xf_put(XF_OUT, "a.zip", 3 * PK - 12, 7);      /* its data phase ends on a whole packet */
    xf_put(XF_OUT, "b.zip", 600000, 9);           /* more than one buffer */
    {   /* b is older, so a lists first */
        char p[PATH_LEN];
        struct timespec ts[2] = { { 1000000000, 0 }, { 1000000000, 0 } };
        CHECK(xf_path(XF_OUT, "b.zip", p, sizeof(p)) && utimensat(AT_FDCWD, p, ts, 0) == 0);
    }
    static FakePc f;
    static Ans a[64];
    fp_free(&f);
    MtpIo io = { &f, fp_read, fp_write, PK, fp_event };

    /* 1: device info, no session, session, storages, folders, files */
    fp_cmd(&f, 0x1001, 1, 0, 0, 0, 0);
    fp_cmd(&f, 0x1004, 2, 0, 0, 0, 0);
    fp_cmd(&f, 0x1002, 3, 1, 0, 0, 0);            /* session id 0 is not allowed */
    fp_cmd(&f, 0x1002, 4, 1, 77, 0, 0);
    fp_cmd(&f, 0x1002, 5, 1, 78, 0, 0);
    fp_cmd(&f, 0x1004, 6, 0, 0, 0, 0);
    fp_cmd(&f, 0x1007, 7, 3, 0x00010001, 0, 0xFFFFFFFF);
    fp_cmd(&f, 0x1007, 8, 3, 0x00010001, 0, 1);
    fp_cmd(&f, 0x1006, 9, 3, 0xFFFFFFFF, 0, 0);
    fp_cmd(&f, 0x1008, 10, 1, 1, 0, 0);
    fp_cmd(&f, 0x1005, 11, 1, 0x00010001, 0, 0);
    fp_cmd(&f, 0x1005, 12, 1, 0x00020001, 0, 0);
    fp_cmd(&f, 0x1234, 13, 0, 0, 0, 0);
    u8 junk[40];
    memset(junk, 0xEE, sizeof(junk));
    fp_push(&f, junk, sizeof(junk));               /* noise */
    fp_push(&f, junk, 0);                          /* an empty packet */
    fp_data(&f, 0x1009, 14, junk, 10, 512);        /* a data phase nobody asked for */
    {   u8 liar[16]; w32(liar, 4000); w16(liar + 4, 1); w16(liar + 6, 0x1001); w32(liar + 8, 15); fp_push(&f, liar, 12); }
    fp_cmd(&f, 0x1015, 16, 1, 0xD402, 0, 0);
    fp_cmd(&f, 0x1015, 17, 1, 0x5001, 0, 0);
    CHECK(mtp_serve(&io) == 0);
    int na = fp_answers(&f, PK, a, 64);
    CHECK(na == 15);
    if (na == 15) {
        CHECK(a[0].has_data && a[0].code == 0x2001 && a[0].tid == 1 && a[0].zlp_ok && r16(a[0].data) == 100);
        CHECK(a[1].code == 0x2003 && a[1].tid == 2);
        CHECK(a[2].code == 0x201D);
        CHECK(a[3].code == 0x2001);
        CHECK(a[4].code == 0x201E && a[4].np == 1 && a[4].p[0] == 77);
        CHECK(a[5].has_data && a[5].dlen == 8 && r32(a[5].data) == 1 && r32(a[5].data + 4) == 0x00010001);
        CHECK(a[6].dlen == 12 && r32(a[6].data) == 2 && r32(a[6].data + 4) == 1 && r32(a[6].data + 8) == 2);
        CHECK(a[7].dlen == 12 && r32(a[7].data) == 2 && r32(a[7].data + 4) == 3 && r32(a[7].data + 8) == 4);
        CHECK(a[8].code == 0x2001 && a[8].np == 1 && a[8].p[0] == 4);   /* 2 folders + 2 files */
        CHECK(a[9].has_data && a[9].dlen > 52 && r16(a[9].data + 4) == 0x3001 && a[9].data[52] == 12);  /* "From Switch" */
        CHECK(a[10].has_data && a[10].code == 0x2001 && r16(a[10].data) == 4 && r16(a[10].data + 2) == 2);
        CHECK(a[11].code == 0x2008 && !a[11].has_data);
        CHECK(a[12].code == 0x2005 && a[12].tid == 13);
        CHECK(a[13].has_data && a[13].code == 0x2001 && a[13].tid == 16);
        CHECK(a[14].code == 0x200A && a[14].tid == 17);
    }
    CHECK(f.events[XE_CONNECTED] == 1 && f.events[XE_STOPPED] == 1);
    ans_free(a, na);

    /* 2: read files back, whole and in part, file info and properties */
    fp_free(&f);
    fp_cmd(&f, 0x1002, 1, 1, 1, 0, 0);
    fp_cmd(&f, 0x1009, 2, 1, 3, 0, 0);
    fp_cmd(&f, 0x1009, 3, 1, 4, 0, 0);
    fp_cmd(&f, 0x101B, 4, 3, 4, 1000, 5000);
    fp_cmd(&f, 0x101B, 5, 3, 4, 599990, 5000);     /* runs past the end: only what's there */
    fp_cmd(&f, 0x1009, 6, 1, 99, 0, 0);
    fp_cmd(&f, 0x1009, 7, 1, 1, 0, 0);             /* a folder */
    fp_cmd(&f, 0x1008, 8, 1, 3, 0, 0);
    fp_cmd(&f, 0x9803, 9, 2, 3, 0xDC07, 0);
    fp_cmd(&f, 0x9803, 10, 2, 4, 0xDC04, 0);
    fp_cmd(&f, 0x9803, 11, 2, 4, 0xDC99, 0);
    fp_cmd(&f, 0x9801, 12, 1, 0x3000, 0, 0);
    fp_cmd(&f, 0x9802, 13, 2, 0xDC07, 0x3000, 0);
    CHECK(mtp_serve(&io) == 0);
    na = fp_answers(&f, PK, a, 64);
    if (getenv("MTP_DEBUG")) for (int i = 0; i < na; i++) printf("ans %d code %x tid %u data %d dlen %zu zlp %d np %d p0 %u\n", i, a[i].code, a[i].tid, a[i].has_data, a[i].dlen, a[i].zlp_ok, a[i].np, a[i].p[0]);
    CHECK(na == 13);
    if (na == 13) {
        u8 want;
        bool okA = a[1].has_data && a[1].dlen == 3 * PK - 12 && a[1].zlp_ok && a[1].code == 0x2001;
        for (size_t i = 0; okA && i < a[1].dlen; i++) { want = (u8)((i * 31 + 7) & 0xFF); if (a[1].data[i] != want) okA = false; }
        CHECK(okA);
        bool okB = a[2].has_data && a[2].dlen == 600000 && a[2].zlp_ok;
        for (size_t i = 0; okB && i < a[2].dlen; i++) { want = (u8)((i * 31 + 9) & 0xFF); if (a[2].data[i] != want) okB = false; }
        CHECK(okB);
        bool okP = a[3].dlen == 5000 && a[3].np == 1 && a[3].p[0] == 5000;
        for (size_t i = 0; okP && i < 5000; i++) { want = (u8)(((i + 1000) * 31 + 9) & 0xFF); if (a[3].data[i] != want) okP = false; }
        CHECK(okP);
        CHECK(a[4].dlen == 10 && a[4].p[0] == 10);
        CHECK(a[5].code == 0x2009 && !a[5].has_data);
        CHECK(a[6].code == 0x2009 && !a[6].has_data);
        CHECK(a[7].has_data && r32(a[7].data + 8) == 3 * PK - 12 && r32(a[7].data + 38) == 1 && a[7].data[52] == 6);  /* "a.zip" */
        CHECK(a[8].has_data && a[8].dlen == 1 + 6 * 2 && a[8].data[0] == 6 && r16(a[8].data + 1) == 'a');
        CHECK(a[9].has_data && a[9].dlen == 8 && r32(a[9].data) == 600000);
        CHECK(a[10].code == 0xA801);
        CHECK(a[11].has_data && r32(a[11].data) == 9);
        CHECK(a[12].has_data && r16(a[12].data) == 0xDC07 && r16(a[12].data + 2) == 0xFFFF && a[12].data[4] == 0);
    }
    CHECK(f.events[XE_SENT] == 2);
    ans_free(a, na);

    /* 3: files from the PC: good, refused, and cut off */
    fp_free(&f);
    static u8 body[70000];
    for (size_t i = 0; i < sizeof(body); i++) body[i] = (u8)((i * 31 + 5) & 0xFF);
    u8 info[600];
    u16 nm[128];
    int nl;
    size_t il;
    fp_cmd(&f, 0x1002, 1, 1, 1, 0, 0);
    nl = a16("up.zip", nm); il = obj_info(info, 2, 0x3000, sizeof(body), nm, nl);
    fp_cmd(&f, 0x100C, 2, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 2, info, il, 512);
    fp_cmd(&f, 0x100D, 3, 0, 0, 0, 0); fp_data(&f, 0x100D, 3, body, sizeof(body), 16384);
    nl = a16("up.zip", nm); il = obj_info(info, 2, 0x3000, 4, nm, nl);   /* the same name again */
    fp_cmd(&f, 0x100C, 4, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 4, info, il, 512);
    fp_cmd(&f, 0x100D, 5, 0, 0, 0, 0); fp_data(&f, 0x100D, 5, body, 4, 512);
    nl = a16("in.zip", nm); il = obj_info(info, 1, 0x3000, 4, nm, nl);   /* into From Switch: no */
    fp_cmd(&f, 0x100C, 6, 2, 0x00010001, 1, 0); fp_data(&f, 0x100C, 6, info, il, 512);
    nl = a16("../evil.zip", nm); il = obj_info(info, 2, 0x3000, 4, nm, nl);
    fp_cmd(&f, 0x100C, 7, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 7, info, il, 512);
    nl = a16("note.txt", nm); il = obj_info(info, 2, 0x3000, 4, nm, nl);
    fp_cmd(&f, 0x100C, 8, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 8, info, il, 512);
    nl = a16("Folder.zip", nm); il = obj_info(info, 2, 0x3001, 0, nm, nl);
    fp_cmd(&f, 0x100C, 9, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 9, info, il, 512);
    nl = a16("huge.zip", nm); il = obj_info(info, 2, 0x3000, 0xFFFFFFFF, nm, nl);
    fp_cmd(&f, 0x100C, 10, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 10, info, il, 512);
    fp_cmd(&f, 0x100D, 11, 0, 0, 0, 0); fp_data(&f, 0x100D, 11, body, 100, 512);    /* no info before it */
    {   u16 uni[] = { 'P', 'o', 'k', 0xE9, 'm', 'o', 'n', 0xD83C, 0xDFAE, '.', 'z', 'i', 'p' };   /* é and a game pad */
        il = obj_info(info, 2, 0x3000, 3, uni, 13);
        fp_cmd(&f, 0x100C, 12, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 12, info, il, 512);
        fp_cmd(&f, 0x100D, 13, 0, 0, 0, 0); fp_data(&f, 0x100D, 13, body, 3, 512); }
    {   u16 bad[] = { 'x', 0xD83C, '.', 'z', 'i', 'p' };   /* half a surrogate pair */
        il = obj_info(info, 2, 0x3000, 3, bad, 6);
        fp_cmd(&f, 0x100C, 14, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 14, info, il, 512); }
    fp_data(&f, 0x100C, 15, info, 20, 512);        /* too short to be object info: needs a command first */
    fp_cmd(&f, 0x100C, 16, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 16, info, 20, 512);
    fp_cmd(&f, 0x1007, 17, 3, 0x00010001, 0, 2);
    CHECK(mtp_serve(&io) == 0);
    na = fp_answers(&f, PK, a, 64);
    if (getenv("MTP_DEBUG")) for (int i = 0; i < na; i++) printf("ans3 %d code %x tid %u data %d dlen %zu np %d p0 %u\n", i, a[i].code, a[i].tid, a[i].has_data, a[i].dlen, a[i].np, a[i].p[0]);
    CHECK(na == 16);                               /* the stray data phase gets no answer */
    if (na == 16) {
        CHECK(a[1].code == 0x2001 && a[1].np == 3 && a[1].p[1] == 2);
        CHECK(a[2].code == 0x2001);
        CHECK(a[3].code == 0x2001 && a[4].code == 0x2001);
        CHECK(a[5].code == 0x200F && a[6].code == 0x200F && a[7].code == 0x200F && a[8].code == 0x200F);
        CHECK(a[9].code == 0xA809);
        CHECK(a[10].code == 0x2015);
        CHECK(a[11].code == 0x2001 && a[12].code == 0x2001);
        CHECK(a[13].code == 0x200F);
        CHECK(a[14].code == 0x201D && a[14].tid == 16);
        CHECK(a[15].has_data && a[15].dlen == 16 && r32(a[15].data) == 3);
    }
    CHECK(xf_same(XF_IN, "up.zip", sizeof(body), 5));
    {   char p[PATH_LEN]; CHECK(xf_path(XF_IN, "up (2).zip", p, sizeof(p)) && fsize(p) == 4); }
    {   char p[PATH_LEN]; CHECK(xf_path(XF_IN, "Pok\xc3\xa9mon\xf0\x9f\x8e\xae.zip", p, sizeof(p)) && fsize(p) == 3); }
    CHECK(xf_count_dir(XF_IN) == 3 && f.events[XE_RECEIVED] == 3 && f.events[XE_REFUSED] >= 5);
    ans_free(a, na);

    /* 4: the cable is pulled in the middle of a file: nothing half-done stays, and it carries on after */
    fp_free(&f);
    fp_cmd(&f, 0x1002, 1, 1, 1, 0, 0);
    nl = a16("cut.zip", nm); il = obj_info(info, 2, 0x3000, sizeof(body), nm, nl);
    fp_cmd(&f, 0x100C, 2, 2, 0x00010001, 2, 0); fp_data(&f, 0x100C, 2, info, il, 512);
    fp_cmd(&f, 0x100D, 3, 0, 0, 0, 0); fp_data(&f, 0x100D, 3, body, sizeof(body), 16384);   /* 5 pieces */
    f.reset_at = 6;                                /* reads 0-3 are commands and info; 4,5 data; 6 pulled */
    fp_cmd(&f, 0x1004, 4, 0, 0, 0, 0);             /* after a reset the session is gone */
    fp_cmd(&f, 0x1002, 5, 1, 2, 0, 0);
    fp_cmd(&f, 0x100B, 6, 1, 3, 0, 0);             /* delete a.zip */
    fp_cmd(&f, 0x100B, 7, 1, 1, 0, 0);             /* a folder: no */
    fp_cmd(&f, 0x100B, 8, 1, 999, 0, 0);
    fp_cmd(&f, 0x1003, 9, 0, 0, 0, 0);
    fp_cmd(&f, 0x1004, 10, 0, 0, 0, 0);
    CHECK(mtp_serve(&io) == 0);
    na = fp_answers(&f, PK, a, 64);
    CHECK(na >= 9);
    if (na >= 9) {
        int k = na - 7;                            /* the answers after the cut */
        CHECK(a[k].code == 0x2003 && a[k + 1].code == 0x2001 && a[k + 2].code == 0x2001 && a[k + 3].code == 0x200D &&
              a[k + 4].code == 0x2009 && a[k + 5].code == 0x2001 && a[k + 6].code == 0x2003);
    }
    {   char p[PATH_LEN]; CHECK(!xf_path(XF_IN, "cut.zip", p, sizeof(p)) || access(p, F_OK) != 0); }
    CHECK(xf_count_dir(XF_IN) == 3);               /* no .part left */
    {   char p[PATH_LEN]; CHECK(xf_path(XF_OUT, "a.zip", p, sizeof(p)) && access(p, F_OK) != 0); }
    ans_free(a, na);

    /* 5: random packets never crash it */
    fp_free(&f);
    {
        u32 seed = 12345;
        u8 rb[600];
        for (int t = 0; t < 2000; t++) {
            fp_free(&f);
            fp_cmd(&f, 0x1002, 1, 1, 1, 0, 0);
            for (int k = 0; k < 6; k++) {
                size_t n = 0;
                seed = seed * 1103515245u + 12345u;
                n = (seed >> 16) % sizeof(rb);
                for (size_t i = 0; i < n; i++) { seed = seed * 1103515245u + 12345u; rb[i] = (u8)(seed >> 16); }
                if (n >= 12) { w16(rb + 4, (u16)(1 + (seed >> 8) % 2)); w16(rb + 6, (u16)(0x1001 + (seed >> 4) % 0x1C)); }
                if (n >= 12 && (seed & 1)) w32(rb, (u32)(12 + 4 * ((seed >> 3) % 6)));
                fp_push(&f, rb, n);
            }
            mtp_serve(&io);
        }
        fp_free(&f);
    }
    xf_wipe();
}

/* ---------- Wi-Fi ---------- */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

typedef struct { int counts[16]; SDL_mutex *mx; } WebSeen;
static void web_seen(void *ud, int ev, const char *text, u64 done, u64 total)
{
    (void)text; (void)done; (void)total;
    WebSeen *s = ud;
    SDL_LockMutex(s->mx);
    if (ev >= 0 && ev < 16) s->counts[ev]++;
    SDL_UnlockMutex(s->mx);
}

/* Sends a whole request to 127.0.0.1:port and returns the whole answer (malloc'd), or NULL if refused. */
static char *http(int port, const char *req, size_t reqlen, size_t *outlen)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { 0 };
    a.sin_family = AF_INET;
    a.sin_port = htons((u16)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    struct timeval tv = { 15, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) { close(fd); return NULL; }
    size_t sent = 0;
    while (sent < reqlen) {
        ssize_t k = send(fd, req + sent, reqlen - sent, MSG_NOSIGNAL);
        if (k <= 0) break;
        sent += (size_t)k;
    }
    size_t cap = 1 << 16, n = 0;
    char *out = malloc(cap + 1);
    while (true) {
        if (n == cap) { cap *= 2; out = realloc(out, cap + 1); }
        ssize_t k = recv(fd, out + n, cap - n, 0);
        if (k <= 0) break;
        n += (size_t)k;
    }
    close(fd);
    out[n] = 0;
    if (outlen) *outlen = n;
    return out;
}

static char *hreq(int port, const char *fmt, const char *a, const char *b)
{
    char req[4096];
    snprintf(req, sizeof(req), fmt, a, b);
    return http(port, req, strlen(req), NULL);
}

static int status_of(const char *r) { return r && !strncmp(r, "HTTP/1.1 ", 9) ? atoi(r + 9) : -1; }

static void test_web(void)
{
    xf_wipe();
    xf_put(XF_OUT, "Tom's & Jerry.zip", 200000, 3);
    WebSeen seen = { { 0 }, SDL_CreateMutex() };
    char why[200], host[64], cookie[128] = "", *r;
    WebServer *w = web_start("127.0.0.1", web_seen, &seen, why, sizeof(why));
    CHECK(w != NULL);
    if (!w) return;
    int port = web_port(w);
    snprintf(host, sizeof(host), "127.0.0.1:%d", port);
    CHECK(strlen(web_code(w)) == 6 && strspn(web_code(w), "0123456789") == 6);

    r = hreq(port, "GET / HTTP/1.1\r\nHost: %s\r\n\r\n", host, "");
    CHECK(status_of(r) == 200 && strstr(r, "Type the code") && strstr(r, "Content-Security-Policy") && !strstr(r, "Jerry"));
    free(r);
    r = hreq(port, "GET / HTTP/1.1\r\nHost: evil.example:%s%s\r\n\r\n", "80", "");
    CHECK(status_of(r) == 421);
    free(r);
    r = hreq(port, "GET / HTTP/1.1\r\n%s%s\r\n", "", "");                       /* no Host */
    CHECK(status_of(r) == 421);
    free(r);
    r = hreq(port, "GET /get/0/x.zip HTTP/1.1\r\nHost: %s\r\n\r\n", host, "");
    CHECK(status_of(r) == 403);
    free(r);
    r = hreq(port, "GET /app.js HTTP/1.1\r\nHost: %s\r\n\r\n", host, "");
    CHECK(status_of(r) == 200 && strstr(r, "X-Savequill"));
    free(r);

    char wrong[8];
    snprintf(wrong, sizeof(wrong), "%06d", (atoi(web_code(w)) + 1) % 1000000);
    for (int i = 0; i < 4; i++) {
        char body[32], req[512];
        snprintf(body, sizeof(body), "code=%s", wrong);
        snprintf(req, sizeof(req), "POST /login HTTP/1.1\r\nHost: %s\r\nContent-Length: %zu\r\n\r\n%s", host, strlen(body), body);
        r = http(port, req, strlen(req), NULL);
        CHECK(status_of(r) == 403 && strstr(r, i == 3 ? "1 try left" : "tries left") && !strstr(r, "Set-Cookie"));
        free(r);
    }
    {
        char body[32], req[512];
        snprintf(body, sizeof(body), "code=%s", web_code(w));
        snprintf(req, sizeof(req), "POST /login HTTP/1.1\r\nHost: %s\r\nContent-Length: %zu\r\n\r\n%s", host, strlen(body), body);
        r = http(port, req, strlen(req), NULL);
        CHECK(status_of(r) == 303 && strstr(r, "HttpOnly") && strstr(r, "SameSite=Strict"));
        const char *c = r ? strstr(r, "sq=") : NULL;
        if (c) { size_t n = strcspn(c, ";"); if (n < sizeof(cookie)) { memcpy(cookie, c, n); cookie[n] = 0; } }
        CHECK(strlen(cookie) == 3 + 32);
        free(r);
    }
    r = hreq(port, "GET / HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 200 && strstr(r, "Tom&#39;s &amp; Jerry.zip") && strstr(r, "/get/0/Tom%27s%20%26%20Jerry.zip"));
    free(r);
    r = hreq(port, "GET / HTTP/1.1\r\nHost: %s\r\nCookie: sq=0123456789abcdef0123456789abcdef%s\r\n\r\n", host, "");
    CHECK(status_of(r) == 200 && strstr(r, "Type the code"));
    free(r);
    size_t len = 0;
    {
        char req[512];
        snprintf(req, sizeof(req), "GET /get/0/Tom%%27s%%20%%26%%20Jerry.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
        r = http(port, req, strlen(req), &len);
        CHECK(status_of(r) == 200 && strstr(r, "Content-Disposition: attachment") && strstr(r, "Content-Length: 200000"));
        const char *b = r ? strstr(r, "\r\n\r\n") : NULL;
        bool same = b && len - (size_t)(b + 4 - r) == 200000;
        for (size_t i = 0; same && i < 200000; i++) if ((u8)b[4 + i] != (u8)((i * 31 + 3) & 0xFF)) same = false;
        CHECK(same);
        free(r);
    }
    r = hreq(port, "GET /get/0/other.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 404);
    free(r);
    r = hreq(port, "GET /get/5/x.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 404);
    free(r);
    r = hreq(port, "GET /../../etc/passwd HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 404);
    free(r);

    /* uploads */
    {
        static char req[100000];
        int hl = snprintf(req, sizeof(req), "PUT /put/up%%20one.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\n"
                          "Content-Length: 50000\r\n\r\n", host, cookie);
        for (int i = 0; i < 50000; i++) req[hl + i] = (char)((i * 31 + 4) & 0xFF);
        r = http(port, req, (size_t)hl + 50000, NULL);
        if (getenv("MTP_DEBUG")) printf("PUT: %.300s\n", r ? r : "(null)");
        CHECK(status_of(r) == 201 && strstr(r, "up one.zip"));
        free(r);
        CHECK(xf_same(XF_IN, "up one.zip", 50000, 4));
        r = http(port, req, (size_t)hl + 100, NULL);      /* cut off after 100 bytes */
        CHECK(r != NULL);
        free(r);
    }
    r = hreq(port, "PUT /put/a.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nContent-Length: 3\r\n\r\nabc", host, cookie);
    CHECK(status_of(r) == 403);   /* no X-Savequill header */
    free(r);
    r = hreq(port, "PUT /put/a.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 411);
    free(r);
    r = hreq(port, "PUT /put/a.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 411);
    free(r);
    r = hreq(port, "PUT /put/..%%2Fevil.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 3\r\n\r\nabc", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    r = hreq(port, "PUT /put/a%%00.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 3\r\n\r\nabc", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    r = hreq(port, "PUT /put/a%%zz.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 3\r\n\r\nabc", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    r = hreq(port, "PUT /put/note.txt HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 3\r\n\r\nabc", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    r = hreq(port, "PUT /put/big.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 3000000000\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 413);
    free(r);
    r = hreq(port, "PUT /put/neg.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: -5\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    r = hreq(port, "PUT /put/neg.zip HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\nX-Savequill: 1\r\nContent-Length: 99999999999999999999\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 400);
    free(r);
    {
        static char req[12000];
        memset(req, 'a', sizeof(req));
        memcpy(req, "GET / HTTP/1.1\r\nX: ", 19);
        req[sizeof(req) - 1] = 0;
        r = http(port, req, sizeof(req) - 1, NULL);
        CHECK(status_of(r) == 431);
        free(r);
    }
    r = hreq(port, "BREW / HTTP/1.1\r\nHost: %s\r\nCookie: %s\r\n\r\n", host, cookie);
    CHECK(status_of(r) == 404);
    free(r);
    r = hreq(port, "garbage%s%s\r\n\r\n", "", "");
    CHECK(status_of(r) == 400);
    free(r);
    CHECK(xf_count_dir(XF_IN) == 1);               /* only "up one.zip": nothing half-done */
    CHECK(!web_ended(w));
    web_stop(w);
    r = hreq(port, "GET / HTTP/1.1\r\nHost: %s\r\n\r\n", host, "");
    CHECK(r == NULL);                              /* stopped means stopped */
    free(r);
    SDL_LockMutex(seen.mx);
    CHECK(seen.counts[XE_RECEIVED] == 1 && seen.counts[XE_SENT] == 1 && seen.counts[XE_CONNECTED] == 1 && seen.counts[XE_STOPPED] == 1);
    SDL_UnlockMutex(seen.mx);

    /* 5 wrong codes stop it by itself */
    w = web_start("127.0.0.1", web_seen, &seen, why, sizeof(why));
    CHECK(w != NULL);
    if (w) {
        port = web_port(w);
        snprintf(host, sizeof(host), "127.0.0.1:%d", port);
        snprintf(wrong, sizeof(wrong), "%06d", (atoi(web_code(w)) + 1) % 1000000);
        for (int i = 0; i < 5; i++) {
            char body[32], req[512];
            snprintf(body, sizeof(body), "code=%s", wrong);
            snprintf(req, sizeof(req), "POST /login HTTP/1.1\r\nHost: %s\r\nContent-Length: %zu\r\n\r\n%s", host, strlen(body), body);
            r = http(port, req, strlen(req), NULL);
            CHECK(status_of(r) == 403);
            free(r);
        }
        SDL_Delay(600);
        CHECK(web_ended(w));
        {
            char body[32], req[512];
            snprintf(body, sizeof(body), "code=%s", web_code(w));
            snprintf(req, sizeof(req), "POST /login HTTP/1.1\r\nHost: %s\r\nContent-Length: %zu\r\n\r\n%s", host, strlen(body), body);
            r = http(port, req, strlen(req), NULL);
            CHECK(r == NULL || status_of(r) != 303);   /* the right code no longer helps */
            free(r);
        }
        web_stop(w);
    }
    web_stop(NULL);
    SDL_DestroyMutex(seen.mx);
    xf_wipe();
}

/* ---------- 1.1.0: edit history, favourites, health, languages, updater ---------- */

/* The %-codes of a format string, in order ("%s%d%.40s" -> "s d .40s"). */
static void fmt_codes(const char *f, char *out, size_t outsz)
{
    size_t k = 0;
    out[0] = '\0';
    for (const char *p = f; *p; p++) {
        if (*p != '%') continue;
        p++;
        if (*p == '%') continue;
        while (*p && !strchr("diouxXcspfgeEaAn", *p) && k + 2 < outsz) out[k++] = *p++;
        if (*p && k + 2 < outsz) { out[k++] = *p; out[k++] = ' '; }
        if (!*p) break;
    }
    out[k] = '\0';
}


/* The game file mounts: one shared mount per game, opens and closes pair up. */
static void test_game_mounts(const char *root)
{
    char r1[PATH_LEN], r2[PATH_LEN], r3[PATH_LEN], f[PATH_LEN];
    const u64 a = 0x0100AAAA00000000ull, b = 0x0100BBBB00000000ull;
    snprintf(f, sizeof(f), "%s/romfs/%016llX", root, (unsigned long long)a);
    CHECK(fs_mkdirs(f) == 0);
    snprintf(f, sizeof(f), "%s/romfs/%016llX", root, (unsigned long long)b);
    CHECK(fs_mkdirs(f) == 0);
    int base = host_game_opens;
    CHECK(plat_game_data_open(a, r1, sizeof(r1)) && plat_game_data_open(a, r2, sizeof(r2)) && !strcmp(r1, r2));
    CHECK(host_game_opens == base + 2);
    plat_game_data_close();
    CHECK(host_game_opens == base + 1);   /* still open for the other user */
    CHECK(plat_game_data_open(b, r3, sizeof(r3)));   /* another game replaces it */
    CHECK(host_game_opens == base + 1);
    plat_game_data_close();
    CHECK(host_game_opens == base);
    plat_game_data_close();   /* one close too many does nothing */
    CHECK(host_game_opens == base);
    CHECK(!plat_game_data_open(0x0100CCCC00000000ull, r1, sizeof(r1)) && host_game_opens == base);
    printf("game mounts ok\n");
}

static void test_new(const char *root)
{
    char p[PATH_LEN];
    test_game_mounts(root);
    /* edit history */
    SaveEntry e;
    memset(&e, 0, sizeof(e));
    e.app_id = 0x0100000000020000ull;
    e.uid[0] = 3;
    snprintf(e.game, sizeof(e.game), "History game");
    char keep_root[BACKUP_ROOT_MAX];
    snprintf(keep_root, sizeof(keep_root), "%s", g_set.backup_root);
    snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s/hbk", root);
    sh("rm -rf '%s/hbk'%s", root, "");
    HistEntry he[HIST_KEEP + 5];
    CHECK(history_list(&e, he, HIST_KEEP) == 0);
    CHECK(history_add(&e, "Edited file0", "/x/y/20261219-010203") == 0);
    CHECK(history_add(&e, "Tab\there\nand line", NULL) == 0);
    CHECK(history_add(&e, "", "../evil") == 0);
    int n = history_list(&e, he, HIST_KEEP);
    CHECK(n == 3 && !strcmp(he[2].what, "Edited file0") && !strcmp(he[2].backup, "20261219-010203"));
    CHECK(!strcmp(he[1].what, "Tab here and line") && he[1].backup[0] == 0);
    CHECK(!strcmp(he[0].what, "Changed the save") && !strcmp(he[0].backup, "evil"));   /* only the last part of a path */
    CHECK(he[0].when >= he[2].when && he[0].when > 1700000000);
    for (int i = 0; i < HIST_KEEP + 20; i++) {
        char w[32];
        snprintf(w, sizeof(w), "Change %d", i);
        CHECK(history_add(&e, w, NULL) == 0);
    }
    n = history_list(&e, he, HIST_KEEP + 5);
    CHECK(n == HIST_KEEP && !strcmp(he[0].what, "Change 119") && !strcmp(he[HIST_KEEP - 1].what, "Change 20"));
    CHECK(history_list(&e, he, 2) == 2);
    {   /* a damaged file: bad lines are skipped, never trusted */
        char dir[PATH_LEN];
        CHECK(backup_dir_for(&e, dir, sizeof(dir)) && path_join(p, sizeof(p), dir, HIST_FILE));
        FILE *f = fopen(p, "wb");
        if (f) {
            fputs("123\t20261219-010203\tGood\n", f);
            fputs("x\t-\tbad time\n", f);
            fputs("124\t..\tdots\n", f);
            fputs("125\ta/b\tslash\n", f);
            fputs("126\t-\n", f);
            fputs("-5\t-\tnegative\n", f);
            for (int i = 0; i < 600; i++) fputc('a', f);
            fputs("\n127\t-\tAfter a long line\n", f);
            fputs("128\t-\tno newline at the end", f);
            fclose(f);
        }
        n = history_list(&e, he, HIST_KEEP);
        CHECK(n == 3 && !strcmp(he[0].what, "no newline at the end") && !strcmp(he[1].what, "After a long line") &&
              !strcmp(he[2].what, "Good"));
    }
    {   /* cleaning keeps whole letters */
        char out[8];
        history_clean("ab\xc3\xa9\xc3\xa9\xc3\xa9", out, sizeof(out));   /* a b é é then half of é */
        CHECK(!strcmp(out, "ab\xc3\xa9\xc3\xa9"));
        history_clean("abcdef\xe2\x82\xac", out, sizeof(out));             /* € doesn't fit */
        CHECK(!strcmp(out, "abcdef"));
        history_clean("\x01\x7f" "ok", out, sizeof(out));
        CHECK(!strcmp(out, "  ok"));
    }
    snprintf(g_set.backup_root, sizeof(g_set.backup_root), "%s", keep_root);

    /* favourites */
    CHECK(path_join(p, sizeof(p), plat_app_dir(), FAV_FILE));
    remove(p);
    favs_load();
    CHECK(!favs_has(1) && favs_toggle(0x0100000000000010ull) == 0 && favs_has(0x0100000000000010ull));
    CHECK(favs_toggle(0x0100000000000020ull) == 0);
    favs_load();
    CHECK(favs_has(0x0100000000000010ull) && favs_has(0x0100000000000020ull));
    CHECK(favs_toggle(0x0100000000000010ull) == 0 && !favs_has(0x0100000000000010ull));
    favs_load();
    CHECK(!favs_has(0x0100000000000010ull) && favs_has(0x0100000000000020ull));
    {
        SaveEntry s[5];
        memset(s, 0, sizeof(s));
        for (int i = 0; i < 5; i++) s[i].app_id = 0x0100000000000000ull + (u64)i * 0x10;
        int idx[5] = { 0, 1, 2, 3, 4 };
        CHECK(favs_toggle(0x0100000000000040ull) == 0);
        favs_order(s, idx, 5);   /* 2 (0x20) and 4 (0x40) first, then the rest in order */
        CHECK(idx[0] == 2 && idx[1] == 4 && idx[2] == 0 && idx[3] == 1 && idx[4] == 3);
        FILE *f = fopen(p, "ab");   /* junk lines are ignored */
        if (f) { fputs("xyz\n0000000000000000\n01000000000000300\n0100000000000020\n", f); fclose(f); }
        favs_load();
        CHECK(favs_has(0x0100000000000020ull) && favs_has(0x0100000000000040ull) && !favs_has(0));
        for (int i = 0; i < FAV_MAX + 5; i++) if (!favs_has(0x0200000000000000ull + (u64)i)) favs_toggle(0x0200000000000000ull + (u64)i);
        favs_load();
        int cnt = 0;
        for (int i = 0; i < FAV_MAX + 5; i++) cnt += favs_has(0x0200000000000000ull + (u64)i);
        CHECK(cnt == FAV_MAX - 2);   /* never more than FAV_MAX in all */
    }
    remove(p);
    favs_load();

    /* health: reading every file, and the sizes for the free space check */
    {
        char d[PATH_LEN];
        snprintf(d, sizeof(d), "%s/health", root);
        sh("rm -rf '%s' && mkdir -p '%s/a/b'", d, d);
        sh("head -c 70000 /dev/urandom > '%s/a/b/big' && echo hi > '%s/top'", d, d);
        HealthRead hr;
        CHECK(health_read_all(d, &hr) && hr.files == 2 && hr.bad == 0 && hr.bytes == 70003);
        CHECK(health_tree_size(d) == 70003);
        sh("chmod 000 '%s/top'%s", d, "");
        if (getuid() != 0) {   /* root can read it anyway */
            CHECK(health_read_all(d, &hr) && hr.files == 1 && hr.bad == 1 && !strcmp(hr.first_bad, "top"));
        }
        sh("chmod 644 '%s/top'%s", d, "");
        CHECK(!health_read_all("/nonexistent-savequill", &hr) && health_tree_size("/nonexistent-savequill") == -1);
        sh("rm -rf '%s'%s", d, "");
    }

    /* languages: every row, every language, the same %-codes, nothing empty, no English word twice */
    for (int i = 0; i < LANG_NROWS; i++) {
        char a[64], b[64];
        fmt_codes(LANG_ROWS[i].en, a, sizeof(a));
        CHECK(LANG_ROWS[i].en[0]);
        for (int l = 0; l < LANG_COUNT - 1; l++) {
            const char *t = LANG_ROWS[i].t[l];
            CHECK(t && t[0]);
            if (!t) continue;
            fmt_codes(t, b, sizeof(b));
            if (strcmp(a, b)) printf("  language %d row \"%s\": %%-codes differ\n", l + 1, LANG_ROWS[i].en);
            CHECK(!strcmp(a, b));
            CHECK(!strchr(t, '\n') || strchr(LANG_ROWS[i].en, '\n'));
        }
        for (int j = i + 1; j < LANG_NROWS; j++) CHECK(strcmp(LANG_ROWS[i].en, LANG_ROWS[j].en) != 0);
    }
    CHECK(!strcmp(tr_in(LANG_DE, "Settings"), "Einstellungen") && !strcmp(tr_in(LANG_ES, "Off"), "Desactivado"));
    CHECK(!strcmp(tr_in(LANG_FR, "Not in the table"), "Not in the table") && !strcmp(tr_in(LANG_EN, "Settings"), "Settings"));
    CHECK(tr_in(LANG_IT, NULL) == NULL && !strcmp(tr_in(99, "Settings"), "Settings"));
    CHECK(lang_code_ok("auto") && lang_code_ok("pt") && !lang_code_ok("xx") && !lang_code_ok(""));
    lang_set("fr");
    CHECK(lang_current() == LANG_FR && !strcmp(tr("Tools"), "Outils"));
    setenv("HOST_LANG", "de", 1);
    lang_set("auto");
    CHECK(lang_current() == LANG_DE);
    setenv("HOST_LANG", "ja", 1);
    lang_set("auto");
    CHECK(lang_current() == LANG_EN);
    unsetenv("HOST_LANG");
    lang_set("en");

    /* the updater's reading of GitHub's answer */
    {
        const char *sha = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
        char j[4000];
        CatApp a;
        char why[300];
#define REL(tag, extra, assets) snprintf(j, sizeof(j), "{\"tag_name\":\"%s\",%s\"assets\":[%s],\"body\":\"Notes \\u00e9\"}", tag, extra, assets)
#define ASSET(name, url, size, dig) "{\"name\":\"" name "\",\"size\":" size ",\"browser_download_url\":\"" url "\"" dig "}"
#define URL120 "https://github.com/tester/Savequill/releases/download/v1.2.0/savequill.nro"
        char good[600];
        snprintf(good, sizeof(good), ASSET("savequill.nro", URL120, "12345", ",\"digest\":\"sha256:%s\""), sha);
        REL("v1.2.0", "\"draft\":false,\"prerelease\":false,", good);
        CHECK(catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        CHECK(!strcmp(a.version, "1.2.0") && !strcmp(a.id, "savequill") && a.size == 12345 && a.sha256[0] == 0x00 &&
              a.sha256[1] == 0x11 && a.sha256[31] == 0xff && !strcmp(a.url, URL120));
        char two[1300];
        snprintf(two, sizeof(two), ASSET("notes.txt", "https://github.com/tester/Savequill/releases/download/v1.2.0/notes.txt", "3", "") ",%s", good);
        REL("v1.2.0", "", two);
        CHECK(catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)) && a.size == 12345);
        snprintf(two, sizeof(two), "%s,%s", good, good);
        REL("v1.2.0", "", two);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)) && strstr(why, "more than one"));
        REL("v1.2.0", "", ASSET("savequill.nro", URL120, "12345", ""));
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)) && strstr(why, "no SHA-256"));
        REL("v1.2.0", "", ASSET("savequill.nro", URL120, "12345", ",\"digest\":\"md5:abc\""));
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)) && strstr(why, "no SHA-256"));
        REL("v1.2.0", "", ASSET("savequill.nro", URL120, "12345", ",\"digest\":\"sha256:0011\""));
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        const char *bad_urls[] = {
            "https://github.com/someone/savequill/releases/download/v1.2.0/savequill.nro",
            "https://github.com/tester/other/releases/download/v1.2.0/savequill.nro",
            "https://github.com/tester/Savequill/releases/download/v1.1.0/savequill.nro",
            "http://github.com/tester/Savequill/releases/download/v1.2.0/savequill.nro",
            "https://evil.example/tester/savequill/releases/download/v1.2.0/savequill.nro",
            "https://github.com/tester/Savequill/releases/download/v1.2.0/savequill.nro?x=1",
        };
        for (size_t i = 0; i < sizeof(bad_urls) / sizeof(*bad_urls); i++) {
            char as[700];
            snprintf(as, sizeof(as), "{\"name\":\"savequill.nro\",\"size\":5,\"browser_download_url\":\"%s\",\"digest\":\"sha256:%s\"}", bad_urls[i], sha);
            REL("v1.2.0", "", as);
            CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        }
        REL("v1.2.0", "\"draft\":true,", good);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        REL("v1.2.0", "\"prerelease\":true,", good);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        REL("latest", "", good);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        REL("v1.2.0/../x", "", good);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        REL("v1.2.0", "", "");
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)) && strstr(why, "no savequill.nro"));
        char big[700];
        snprintf(big, sizeof(big), ASSET("savequill.nro", URL120, "999999999999", ",\"digest\":\"sha256:%s\""), sha);
        REL("v1.2.0", "", big);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        snprintf(big, sizeof(big), ASSET("savequill.nro", URL120, "0", ",\"digest\":\"sha256:%s\""), sha);
        REL("v1.2.0", "", big);
        CHECK(!catalog_parse_release((u8 *)j, strlen(j), &a, why, sizeof(why)));
        const char *junk[] = { "", "[]", "{", "{\"tag_name\":\"v1.2.0\"}", "{\"tag_name\":\"v1.2.0\",\"assets\":{}}",
                               "{\"tag_name\":5,\"assets\":[]}", "{\"tag_name\":\"v1.2.0\",\"assets\":[1,2" };
        for (size_t i = 0; i < sizeof(junk) / sizeof(*junk); i++)
            CHECK(!catalog_parse_release((const u8 *)junk[i], strlen(junk[i]), &a, why, sizeof(why)));
        /* random damage never crashes it, and never gives a file from another place */
        REL("v1.2.0", "", good);
        size_t jl = strlen(j);
        u8 *m = malloc(jl);
        u32 seed = 77;
        for (int round = 0; m && round < 5000; round++) {
            memcpy(m, j, jl);
            for (int k = 0; k < 1 + round % 4; k++) {
                seed = seed * 1103515245u + 12345u;
                m[(seed >> 8) % jl] = (u8)(seed >> 16);
            }
            if (catalog_parse_release(m, jl, &a, why, sizeof(why)))
                CHECK(!strncmp(a.url, RELEASE_DL_PREFIX, strlen(RELEASE_DL_PREFIX)) && catalog_app_ok(&a));
        }
        free(m);
#undef REL
#undef ASSET
#undef URL120
    }
}


/* ---------- the built-in game reader (gameread.c, es_tickets.c, fat_ro.c, nxdt_save.c) ---------- */
#include "../source/gameread.h"
#include "../source/fat_ro.h"
#include "../source/es_tickets.h"
#include "../source/nxdt_shim.h"

static bool gr_file_read(void *ctx, u64 off, void *buf, size_t n)
{
    FILE *f = ctx;
    return fseek(f, (long)off, SEEK_SET) == 0 && fread(buf, 1, n, f) == n;
}

static const char *gr_py(void)
{
    const char *py = getenv("UNIT_PY");
    return py && *py ? py : "python3";
}

static const char *gr_dir(void)
{
    const char *t = getenv("UNIT_TESTS");
    return t && *t ? t : ".";
}

/* Writes the made-up game files for mode, then reads main; NULL if it failed (why says why). */
static u8 *gr_run(const char *root, const char *mode, size_t max, size_t *n, char *why, size_t whysz)
{
    char cmd[2048];
    snprintf(cmd, sizeof(cmd), "PYTHONPATH='%s' %s -I '%s/gameread_fixture.py' '%s' %s", gr_dir(), gr_py(), gr_dir(), root, mode);
    if (system(cmd) != 0) { snprintf(why, whysz, "fixture failed"); return NULL; }
    u8 *m = NULL;
    *n = 0;
    return gameread_exefs_file(0x0100C2500FC20000ull, "main", max, &m, n, why, whysz) ? m : NULL;
}

static bool gr_same_as_expected(const char *root, const u8 *m, size_t n)
{
    char p[PATH_LEN];
    size_t en = 0;
    snprintf(p, sizeof(p), "%s/expected_main.bin", root);
    u8 *e = load_file(p, &en);
    bool same = e && en == n && !memcmp(e, m, n);
    free(e);
    return same;
}

static void test_gameread(const char *root)
{
    /* HMAC-SHA256 used by the save reader on PC (RFC 4231 test case 2) */
    u8 mac[32];
    hmacSha256CalculateMac(mac, "Jefe", 4, "what do ya want for nothing?", 28);
    static const u8 want[32] = { 0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75, 0xc7,
                                 0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43 };
    CHECK(!memcmp(mac, want, 32));

    /* prod.keys lines */
    const char *kt = "; comment\r\nHEADER_KEY = 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\r\n"
                     "titlekek_0f=AABBCCDDEEFF00112233445566778899\n  titlekek_10 = 00\nbad_key = zz00112233445566778899aabbccddee\n"
                     "titlekek_0e = 00112233445566778899aabbccddeeff00\n";
    u8 k[32];
    CHECK(gameread_key(kt, strlen(kt), "header_key", k, 32) && k[0] == 0 && k[31] == 0x1f);
    CHECK(gameread_key(kt, strlen(kt), "titlekek_0f", k, 16) && k[0] == 0xAA && k[15] == 0x99);
    CHECK(!gameread_key(kt, strlen(kt), "titlekek_10", k, 16));   /* too short */
    CHECK(!gameread_key(kt, strlen(kt), "titlekek_0e", k, 16));   /* too long */
    CHECK(!gameread_key(kt, strlen(kt), "bad_key", k, 16));       /* not hex */
    CHECK(!gameread_key(kt, strlen(kt), "titlekek", k, 16));      /* only a prefix */
    CHECK(!gameread_key(kt, strlen(kt), "master_key_00", k, 16));

    /* Reading main through each kind of ticket, and each failure with its reason */
    size_t n;
    char why[600];
    u8 *m;
    static const char *good[] = { "plain", "v21", "v9", "keyarea" };
    for (size_t i = 0; i < sizeof(good) / sizeof(*good); i++) {
        m = gr_run(root, good[i], (size_t)256 << 20, &n, why, sizeof(why));
        CHECK(m && gr_same_as_expected(root, m, n));
        if (!m) printf("gameread %s: %s\n", good[i], why);
        free(m);
    }
    setenv("HOST_SYSVER", "100000", 1);   /* 16.0.0: the 21.0.0 layout is still tried second */
    m = gr_run(root, "v21", (size_t)256 << 20, &n, why, sizeof(why));
    CHECK(m && gr_same_as_expected(root, m, n));
    free(m);
    m = gr_run(root, "v9", (size_t)256 << 20, &n, why, sizeof(why));
    CHECK(m && gr_same_as_expected(root, m, n));
    free(m);
    unsetenv("HOST_SYSVER");
    static const struct { const char *mode, *says; } bad[] = {
        { "nokeys", "prod.keys wasn't found in /switch" },
        { "oldkeys", "prod.keys has no titlekek_0f" },
        { "wrongkeys", "header_key in prod.keys doesn't decrypt" },
        { "wrongtk", "doesn't decrypt its ExeFS" },
        { "personal", "personalized" },
        { "noticket", "wasn't found in the system's ticket save" },
        { "nomem", "couldn't be read from the ticket service. Reading the ticket service failed: 2001-0123" },
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        m = gr_run(root, bad[i].mode, (size_t)256 << 20, &n, why, sizeof(why));
        CHECK(!m && strstr(why, bad[i].says) && strstr(why, "(update v"));
        if (m || !strstr(why, bad[i].says)) printf("gameread %s: %s\n", bad[i].mode, why);
        free(m);
    }
    m = gr_run(root, "plain", 1000, &n, why, sizeof(why));   /* bigger than allowed */
    CHECK(!m && strstr(why, "bigger than"));
    free(m);
    char p[PATH_LEN];
    snprintf(p, sizeof(p), "%s/contents/0100C2500FC20800.nca", root);
    remove(p);
    m = NULL;
    CHECK(!gameread_exefs_file(0x0100C2500FC20000ull, "main", 1 << 20, &m, &n, why, sizeof(why)) && !m &&
          strstr(why, "Game files: Splatoon 3's program isn't installed"));
    /* A cut short program file */
    free(gr_run(root, "plain", 1 << 20, &n, why, sizeof(why)));
    {
        size_t fn;
        u8 *f = load_file(p, &fn);
        CHECK(f && fn > 0x1000);
        if (f && fn > 0x1000) put_file(p, f, fn - 0x400);   /* past rtld and main.npdm, into main */
        free(f);
        m = NULL;
        CHECK(!gameread_exefs_file(0x0100C2500FC20000ull, "main", (size_t)256 << 20, &m, &n, why, sizeof(why)) && !m &&
              strstr(why, "Reading the game's program file failed (main)"));
        free(m);
    }

    /* The FAT reader, FAT32 and FAT16, and the ticket save reader on a file that isn't a save */
    for (int fat32 = 1; fat32 >= 0; fat32--) {
        char img[PATH_LEN], cmd[2048], exp[PATH_LEN + 16], err[200];
        snprintf(img, sizeof(img), "%s/fat%d.img", root, fat32 ? 32 : 16);
        snprintf(cmd, sizeof(cmd), "%s -I '%s/gameread_fixture.py' %s '%s'", gr_py(), gr_dir(), fat32 ? "fat" : "fat16", img);
        CHECK(system(cmd) == 0);
        snprintf(exp, sizeof(exp), "%s.expected", img);
        size_t en = 0;
        u8 *e = load_file(exp, &en);
        FILE *f = fopen(img, "rb");
        CHECK(e && f);
        if (!e || !f) { free(e); if (f) fclose(f); continue; }
        FatVol v;
        FatFile ff;
        CHECK(fat_mount(&v, gr_file_read, f, err, sizeof(err)) && v.fat32 == (fat32 != 0));
        CHECK(fat_open(&v, "/save/80000000000000e1", &ff, err, sizeof(err)) && ff.size == en);
        u8 *b = malloc(en + 1);
        CHECK(b && fat_read(&v, &ff, 0, b, en) && !memcmp(b, e, en));
        CHECK(fat_read(&v, &ff, 4095, b, 3000) && !memcmp(b, e + 4095, 3000));   /* across a cluster gap */
        CHECK(!fat_read(&v, &ff, en - 10, b, 11));   /* past the end */
        fat_close(&ff);
        CHECK(fat_open(&v, "SAVE/80000000000000E1", &ff, err, sizeof(err)));   /* case and slashes */
        fat_close(&ff);
        CHECK(fat_open(&v, "/save/8000000000000120", &ff, err, sizeof(err)) && ff.size == 12 &&
              fat_read(&v, &ff, 0, b, 12) && !memcmp(b, "not this one", 12));
        fat_close(&ff);
        CHECK(!fat_open(&v, "/save/80000000000000e2", &ff, err, sizeof(err)) && strstr(err, "isn't on the partition"));
        CHECK(!fat_open(&v, "/save", &ff, err, sizeof(err)) && strstr(err, "is a folder"));
        CHECK(!fat_open(&v, "/save/80000000000000e1/x", &ff, err, sizeof(err)));
        fat_unmount(&v);
        EsTicketFiles tf;
        CHECK(!es_tickets_load(gr_file_read, f, false, &tf, err, sizeof(err)) && strstr(err, "couldn't be read") && !tf.list);
        CHECK(!es_tickets_load(gr_file_read, f, true, &tf, err, sizeof(err)) && strstr(err, "isn't on the partition"));
        free(b);
        free(e);
        fclose(f);
    }
    /* not a FAT volume at all */
    {
        char img[PATH_LEN], err[200];
        snprintf(img, sizeof(img), "%s/notfat.img", root);
        u8 junk[4096];
        for (size_t i = 0; i < sizeof(junk); i++) junk[i] = (u8)(i * 13);
        put_file(img, junk, sizeof(junk));
        FILE *f = fopen(img, "rb");
        FatVol v;
        CHECK(f && !fat_mount(&v, gr_file_read, f, err, sizeof(err)) && strstr(err, "FAT"));
        if (f) fclose(f);
    }
    printf("gameread ok\n");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!plat_init()) return 2;
    const char *root = getenv("HOST_ROOT");
    const char *only = getenv("UNIT_ONLY");   /* e.g. UNIT_ONLY=appdir, for checking one part quickly */
    if (only && (!strcmp(only, "appdir") || !strcmp(only, "home") || !strcmp(only, "xfer") || !strcmp(only, "new") ||
                 !strcmp(only, "gameread"))) {
        if (!strcmp(only, "appdir")) test_appdir(root);
        else if (!strcmp(only, "gameread")) test_gameread(root);
        else if (!strcmp(only, "new")) test_new(root);
        else if (!strcmp(only, "xfer")) { test_transfer(); test_mtp(); test_web(); }
        else { test_zipw(root); test_catalog(root); test_home(); test_mask(); test_sound(); }
        plat_exit();
        printf(fails ? "%d UNIT TEST(S) FAILED\n" : "ALL UNIT TESTS PASSED%.0d\n", fails);
        return fails ? 1 : 0;
    }
    test_gameread(root);
    test_parsers();
    test_names();
    test_settings(root);
    test_splat2();
    test_files(root);
    test_backups(root);
    test_slots(root);
    test_search();
    test_transfer();
    test_mtp();
    test_web();
    test_new(root);
    test_fields();
    test_smo(root);
    test_mk8();
    test_aes();
    test_splat2_codec(root);
    test_aes256_murmur();
    test_splat3(root);
    test_splat3_unlock(root);
    test_games(root);
    test_btd5(root);
    test_jpeg_size();
    test_pictures();
    test_art(root);
    test_skin();
    test_new16();
    test_named();
    test_more();
    test_more2();
    test_more3();
    test_appdir(root);
    test_zipw(root);
    test_catalog(root);
    test_home();
    test_mask();
    test_sound();
    plat_exit();
    if (fails) { printf("%d UNIT TEST(S) FAILED\n", fails); return 1; }
    printf("ALL UNIT TESTS PASSED\n");
    return 0;
}
