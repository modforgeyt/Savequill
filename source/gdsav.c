#include "gdsav.h"
#include <string.h>

u32 gd_u32(const u8 *b, size_t off) { return (u32)b[off] | (u32)b[off + 1] << 8 | (u32)b[off + 2] << 16 | (u32)b[off + 3] << 24; }
void gd_set_u32(u8 *b, size_t off, u32 v) { b[off] = (u8)v; b[off + 1] = (u8)(v >> 8); b[off + 2] = (u8)(v >> 16); b[off + 3] = (u8)(v >> 24); }

static size_t table_end(const u8 *b, size_t size)
{
    if (!b || size < 0x20 || b[0] != 4 || b[1] != 3 || b[2] != 2 || b[3] != 1) return 0;
    size_t end = gd_u32(b, 8);
    if (end < 0x20 || end > size || (end - 0x20) % 8) return 0;
    return end;
}

bool gd_check(const u8 *b, size_t size) { return table_end(b, size) != 0; }

static u32 rotl(u32 x, int r) { return (x << r) | (x >> (32 - r)); }

u32 murmur3_32(const void *data, size_t n, u32 seed)
{
    const u8 *d = data;
    size_t i;
    u32 h = seed, k;
    const u32 c1 = 0xcc9e2d51u, c2 = 0x1b873593u;
    for (i = 0; i + 4 <= n; i += 4) {
        k = (u32)d[i] | (u32)d[i + 1] << 8 | (u32)d[i + 2] << 16 | (u32)d[i + 3] << 24;
        k *= c1; k = rotl(k, 15); k *= c2;
        h ^= k; h = rotl(h, 13); h = h * 5 + 0xe6546b64u;
    }
    k = 0;
    switch (n & 3) {
        case 3: k ^= (u32)d[i + 2] << 16; /* fall through */
        case 2: k ^= (u32)d[i + 1] << 8; /* fall through */
        case 1: k ^= d[i]; k *= c1; k = rotl(k, 15); k *= c2; h ^= k;
    }
    h ^= (u32)n;
    h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
    return h;
}

u32 gd_hash(const char *path) { return murmur3_32(path, strlen(path), 0); }

bool gd_find(const u8 *b, size_t size, u32 hash, GdEntry *out)
{
    size_t end = table_end(b, size);
    int type = GD_BOOL;
    if (!end || hash == 0) return false;
    for (size_t p = 0x20; p + 8 <= end; p += 8) {
        u32 h = gd_u32(b, p), s = gd_u32(b, p + 4);
        if (h == 0) { type = s < GD_TYPES ? (int)s : -1; continue; }
        if (h == hash) {
            if (type < 0) return false;
            out->type = type;
            out->slot = p + 4;
            return true;
        }
    }
    return false;
}

bool gd_array(const u8 *b, size_t size, const GdEntry *e, size_t elem_size, size_t *first, u32 *count)
{
    u32 off = gd_u32(b, e->slot);
    if (off < 0x20 || (size_t)off + 4 > size) return false;
    u32 n = gd_u32(b, off);
    if (elem_size && (u64)n * elem_size > size - off - 4) return false;
    *first = (size_t)off + 4;
    *count = n;
    return true;
}
