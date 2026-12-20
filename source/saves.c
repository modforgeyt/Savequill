#include "saves.h"
#include "fsutil.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_ICONS 256
#define MAX_ICON_BYTES 0x20000

static u8 *s_icon[MAX_ICONS];
static size_t s_icon_size[MAX_ICONS];
static int s_icon_count;

const u8 *saves_icon(int icon, size_t *size)
{
    if (icon < 0 || icon >= s_icon_count || !s_icon[icon]) { *size = 0; return NULL; }
    *size = s_icon_size[icon];
    return s_icon[icon];
}

void saves_free_icons(void)
{
    for (int i = 0; i < s_icon_count; i++) free(s_icon[i]);
    memset(s_icon, 0, sizeof(s_icon));
    s_icon_count = 0;
}

/* Keeps a copy of icon bytes. Returns its index, or -1. */
static int add_icon(const u8 *data, size_t size)
{
    if (!data || size == 0 || size > MAX_ICON_BYTES || s_icon_count >= MAX_ICONS) return -1;
    u8 *copy = malloc(size);
    if (!copy) return -1;
    memcpy(copy, data, size);
    s_icon[s_icon_count] = copy;
    s_icon_size[s_icon_count] = size;
    return s_icon_count++;
}

/* Copies a name, keeping only valid UTF-8 and no control characters, so it is
 * safe to draw and to write into text files. */
static void copy_name(char *out, size_t outsz, const char *in, size_t inmax)
{
    size_t o = 0, i = 0;
    while (i < inmax && in[i] && o + 1 < outsz) {
        unsigned char c = (unsigned char)in[i];
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        bool ok = len > 0 && i + len <= inmax && o + len < outsz;
        for (size_t k = 1; ok && k < len; k++)
            if (((unsigned char)in[i + k] & 0xC0) != 0x80) ok = false;
        if (ok && len == 1 && (c < 0x20 || c == 0x7F)) ok = false;
        if (ok && len == 2 && c < 0xC2) ok = false; /* overlong */
        if (!ok) { i++; continue; }
        memcpy(out + o, in + i, len);
        o += len;
        i += len;
    }
    out[o] = '\0';
    if (o == 0) snprintf(out, outsz, "?");
}

/* A game icon is a JPEG: it starts with FF D8 and ends with FF D9 (padding after it is allowed). */
size_t saves_jpeg_size(const u8 *b, size_t n)
{
    if (n < 4 || b[0] != 0xFF || b[1] != 0xD8) return 0;
    for (size_t i = n - 1; i >= 3; i--)
        if (b[i - 1] == 0xFF && b[i] == 0xD9) return i + 1;
    return 0;
}

#ifdef __SWITCH__

const char *rc_str(u32 rc)
{
    static char buf[48];
    snprintf(buf, sizeof(buf), "0x%X (%04u-%04u)", rc, 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
    return buf;
}

/* Name and icon from the game's control data. Tries the newer call on 19.0.0+, then the classic one, then
 * the cache alone (for archived games). Any failure leaves the title ID as the name and no icon (a letter
 * tile is drawn instead). cd is a scratch buffer, overwritten by every try. */
static void game_info(u64 app_id, char *out, size_t outsz, int *icon, NsApplicationControlData *cd)
{
    *icon = -1;
    snprintf(out, outsz, "%016" PRIX64, app_id);
    if (!cd) return;
    bool named = false;
    for (int t = 0; t < 3 && *icon < 0; t++) {
        u64 actual = 0;
        Result rc;
        memset(cd, 0, sizeof(*cd));
        if (t == 0) {
            if (!hosversionAtLeast(19, 0, 0)) continue;
            u32 unk = 0;
            rc = nsGetApplicationControlData2(NsApplicationControlSource_Storage, app_id, cd, sizeof(*cd), 0, 0, &actual, &unk);
        } else {
            rc = nsGetApplicationControlData(t == 1 ? NsApplicationControlSource_Storage : NsApplicationControlSource_CacheOnly,
                                             app_id, cd, sizeof(*cd), &actual);
        }
        if (R_FAILED(rc) || actual < sizeof(cd->nacp) || actual > sizeof(*cd)) continue;
        NacpLanguageEntry *le = NULL;
        if (!named && R_SUCCEEDED(nacpGetLanguageEntry(&cd->nacp, &le)) && le && le->name[0]) {
            copy_name(out, outsz, le->name, sizeof(le->name));
            named = true;
        }
        size_t jsz = saves_jpeg_size(cd->icon, (size_t)(actual - sizeof(cd->nacp)));
        if (jsz) *icon = add_icon(cd->icon, jsz);
    }
}

static void user_name(AccountUid uid, char *out, size_t outsz)
{
    AccountProfile prof;
    AccountProfileBase base;
    snprintf(out, outsz, "Unknown user");
    if (R_FAILED(accountGetProfile(&prof, uid))) return;
    memset(&base, 0, sizeof(base));
    if (R_SUCCEEDED(accountProfileGet(&prof, NULL, &base)))
        copy_name(out, outsz, base.nickname, sizeof(base.nickname));
    accountProfileClose(&prof);
}

static int cmp_entry(const void *a, const void *b)
{
    const SaveEntry *x = a, *y = b;
    int c = strcasecmp(x->game, y->game);
    return c ? c : strcasecmp(x->user, y->user);
}

int saves_list(SaveEntry **out, bool use_ns)
{
    *out = NULL;
    saves_free_icons();
    FsSaveDataInfoReader reader;
    Result rc = fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User);
    if (R_FAILED(rc)) {
        fs_set_error("Can't list saves: %s", rc_str(rc));
        return -1;
    }

    /* ~130 KB, keep off the stack. Without ns, names fall back to the title ID. */
    NsApplicationControlData *cd = use_ns ? malloc(sizeof(*cd)) : NULL;
    SaveEntry *list = NULL;
    int count = 0, cap = 0;
    FsSaveDataInfo info[32];

    for (;;) {
        s64 n = 0;
        rc = fsSaveDataInfoReaderRead(&reader, info, 32, &n);
        if (R_FAILED(rc) || n <= 0) break;
        for (s64 i = 0; i < n && i < 32; i++) {
            bool dev = info[i].save_data_type == FsSaveDataType_Device;
            if (info[i].save_data_type != FsSaveDataType_Account && !dev) continue;
            if (count == cap) {
                int ncap = cap ? cap * 2 : 64;
                SaveEntry *tmp = realloc(list, (size_t)ncap * sizeof(*tmp));
                if (!tmp) goto done;
                list = tmp;
                cap = ncap;
            }
            SaveEntry *e = &list[count];
            memset(e, 0, sizeof(*e));
            e->save_data_id = info[i].save_data_id;
            e->app_id = info[i].application_id;
            _Static_assert(sizeof(e->uid) == sizeof(info[i].uid), "uid layout");
            memcpy(e->uid, &info[i].uid, sizeof(e->uid));

            /* Reuse the name and icon if this game was already seen (one save per user). */
            int j;
            for (j = 0; j < count; j++)
                if (list[j].app_id == e->app_id) break;
            if (j < count) {
                memcpy(e->game, list[j].game, sizeof(e->game));
                e->icon = list[j].icon;
            } else {
                game_info(e->app_id, e->game, sizeof(e->game), &e->icon, cd);
            }
            e->device = dev;
            if (dev) snprintf(e->user, sizeof(e->user), "Console (every user)");
            else user_name(info[i].uid, e->user, sizeof(e->user));
            count++;
        }
    }

done:
    fsSaveDataInfoReaderClose(&reader);
    free(cd);
    if (count > 1) qsort(list, (size_t)count, sizeof(*list), cmp_entry);
    *out = list;
    return count;
}

size_t saves_commit_chunk(const SaveEntry *e)
{
    FsSaveDataExtraData extra;
    memset(&extra, 0, sizeof(extra));
    Result rc = fsReadSaveDataFileSystemExtraDataBySaveDataSpaceId(&extra, sizeof(extra),
                                                                  FsSaveDataSpaceId_User, e->save_data_id);
    if (R_FAILED(rc) || extra.journal_size <= 0)
        return 512 * 1024; /* unknown journal: stay small */

    /* Use half the journal per commit to leave room for file system metadata. */
    s64 chunk = extra.journal_size / 2;
    if (chunk < 16 * 1024) chunk = 16 * 1024;
    if (chunk > 32 * 1024 * 1024) chunk = 32 * 1024 * 1024;
    return (size_t)chunk;
}

#else /* PC test build: saves come from folders, see plat_host.c */

const char *rc_str(u32 rc)
{
    static char buf[24];
    snprintf(buf, sizeof(buf), "0x%X", rc);
    return buf;
}

int host_saves_list(SaveEntry **out, int (*add_icon_fn)(const u8 *, size_t));
int saves_list(SaveEntry **out, bool use_ns)
{
    (void)use_ns;
    saves_free_icons();
    return host_saves_list(out, add_icon);
}

size_t saves_commit_chunk(const SaveEntry *e)
{
    (void)e;
    return 16 * 1024; /* small, so tests exercise chunked commits */
}

#endif

/* Exposed for the PC build's name tests. */
void saves_copy_name(char *out, size_t outsz, const char *in, size_t inmax) { copy_name(out, outsz, in, inmax); }
