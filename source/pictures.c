#include "pictures.h"
#include "fsutil.h"
#include "plat.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PIC_SLOTS     512
#define PIC_TOTAL_MAX (32u * 1024u * 1024u)
#define KEY_MAX       80

typedef struct { char key[KEY_MAX + 1]; u8 *data; size_t size; } Pic;  /* data NULL: looked, none */

static Pic s_pic[PIC_SLOTS];
static int s_n;
static size_t s_total;
static char s_dir[PATH_LEN];
static bool s_has_dir;

void pics_close(void)
{
    for (int i = 0; i < s_n; i++) free(s_pic[i].data);
    memset(s_pic, 0, sizeof(s_pic));
    s_n = 0;
    s_total = 0;
    s_dir[0] = '\0';
    s_has_dir = false;
}

void pics_open(u64 app_id)
{
    pics_close();
    int n = snprintf(s_dir, sizeof(s_dir), "%s/pictures/%016" PRIX64, plat_app_dir(), app_id);
    struct stat st;
    s_has_dir = n > 0 && (size_t)n < sizeof(s_dir) && stat(s_dir, &st) == 0 && S_ISDIR(st.st_mode);
}

bool pics_any(void) { return s_has_dir; }

void pics_key(const char *in, char *out, size_t outsz)
{
    size_t o = 0;
    bool gap = false;
    if (outsz == 0) return;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 1 < outsz && o < KEY_MAX; p++) {
        int c = *p;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        if (!keep) { gap = o > 0; continue; }
        if (gap && o + 2 < outsz && o + 1 < KEY_MAX) out[o++] = '_';
        gap = false;
        out[o++] = (char)c;
    }
    out[o] = '\0';
}

static u32 be16(const u8 *b) { return (u32)b[0] << 8 | b[1]; }
static u32 be32(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }

bool pics_dims_ok(const u8 *b, size_t n, int max)
{
    static const u8 PNG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    u32 w = 0, h = 0;
    if (!b || max <= 0) return false;
    if (n >= 24 && !memcmp(b, PNG, 8) && !memcmp(b + 12, "IHDR", 4)) {
        w = be32(b + 16);
        h = be32(b + 20);
    } else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {
        size_t i = 2;
        for (;;) {
            while (i < n && b[i] == 0xFF) i++;          /* marker, after any fill bytes */
            if (i >= n || i < 3 || b[i - 1] != 0xFF) return false;
            u8 m = b[i++];
            if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) continue;   /* no length */
            if (m == 0xD9 || m == 0xDA || i + 2 > n) return false; /* no frame header before the data */
            u32 len = be16(b + i);
            if (len < 2 || i + len > n) return false;
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
                if (len < 7) return false;
                h = be16(b + i + 3);
                w = be16(b + i + 5);
                break;
            }
            i += len;
        }
    } else {
        return false;
    }
    return w >= 1 && h >= 1 && w <= (u32)max && h <= (u32)max;
}

static u8 *load(const char *path, size_t *size)
{
    struct stat st;
    *size = 0;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (u64)st.st_size > PIC_FILE_MAX) return NULL;
    if (s_total + (size_t)st.st_size > PIC_TOTAL_MAX) return NULL;
    u8 *b = malloc((size_t)st.st_size);
    FILE *f = b ? fopen(path, "rb") : NULL;
    size_t got = f ? fread(b, 1, (size_t)st.st_size, f) : 0;
    if (f) fclose(f);
    if (got != (size_t)st.st_size || !pics_dims_ok(b, got, PIC_DIM_MAX)) { free(b); return NULL; }
    *size = got;
    return b;
}

static int find_key(const char *key)
{
    for (int i = 0; i < s_n; i++)
        if (!strcmp(s_pic[i].key, key)) return i;
    if (s_n >= PIC_SLOTS) return -1;
    Pic *p = &s_pic[s_n];
    snprintf(p->key, sizeof(p->key), "%s", key);
    static const char *const EXT[] = { "png", "jpg", "jpeg" };
    for (size_t e = 0; e < sizeof(EXT) / sizeof(*EXT) && !p->data; e++) {
        char path[PATH_LEN + KEY_MAX + 8];
        int n = snprintf(path, sizeof(path), "%s/%s.%s", s_dir, key, EXT[e]);
        if (n > 0 && (size_t)n < sizeof(path)) p->data = load(path, &p->size);
    }
    s_total += p->size;
    return s_n++;
}

int pics_find(const char *id, const char *label)
{
    if (!s_has_dir) return -1;
    /* "a:Item_Fruit_A" and "3:Item_Fruit_A" name the same item: look up the part after the ':' */
    const char *colon = id ? strrchr(id, ':') : NULL;
    const char *names[2] = { colon ? colon + 1 : id, label };
    for (int k = 0; k < 2; k++) {
        char key[KEY_MAX + 1];
        if (!names[k] || !names[k][0]) continue;
        pics_key(names[k], key, sizeof(key));
        if (!key[0]) continue;
        int i = find_key(key);
        if (i >= 0 && s_pic[i].data) return PIC_ID_BASE + i;
    }
    return -1;
}

const u8 *pics_bytes(int icon, size_t *size)
{
    int i = icon - PIC_ID_BASE;
    *size = 0;
    if (i < 0 || i >= s_n || !s_pic[i].data) return NULL;
    *size = s_pic[i].size;
    return s_pic[i].data;
}
